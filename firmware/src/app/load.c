#include "load.h"
#include "calib.h"
#include "board.h"
#include "tasks.h"
#include "meas.h"
#include "fan_ctrl.h"
#include "wdg.h"
#include "drivers/i2c.h"
#include "drivers/mcp4725.h"
#include "drivers/adc.h"

const load_limits_t load_limits[LOAD_MODE_COUNT] = {
    [LOAD_MODE_CC] = { 0.0f, LOAD_I_MAX_A, 0.0f  },
    [LOAD_MODE_CR] = { 1.0f, 1000.0f,      1000.0f },  // por defecto la R más alta
    [LOAD_MODE_CP] = { 0.0f, LOAD_P_MAX_W, 0.0f  },
};

/* Estado compartido. Se lee y escribe siempre dentro de una sección crítica:
 * son unos pocos bytes y nadie lo retiene más que una copia. */
static load_status_t s_shared = {
    .cfg = {
        .mode = LOAD_MODE_CC,
        .setpoint = { 0.0f, 1000.0f, 0.0f },
    },
    .output_on = false,
    .prot = PROT_NONE,
};

typedef enum { OUT_OFF, OUT_ARMING, OUT_ON, OUT_STOPPING } out_state_t;
static volatile out_state_t s_out_state = OUT_OFF;

static volatile load_lim_mode_t s_lim_mode = LOAD_LIM_TRACK;
void            load_set_lim_mode(load_lim_mode_t m) { s_lim_mode = m; }
load_lim_mode_t load_lim_mode(void)                  { return s_lim_mode; }

static volatile float s_vcut = 0.0f;
void load_set_vcut(float v) {
    if (v < 0.0f) v = 0.0f;
    if (v > LOAD_OVP_TRIP_V) v = LOAD_OVP_TRIP_V;
    s_vcut = v;
}
float load_vcut(void) { return s_vcut; }

/* Telemetría de LOAD para la pantalla: se escriben sólo desde load_task */
static volatile float s_i_cmd = 0.0f;
static volatile bool  s_limited = false;
static volatile float s_aw_techo = LOAD_I_MAX_A;

float load_current_command(void) { return s_i_cmd; }
bool  load_is_limited(void)      { return s_limited; }
float load_aw_ceiling(void)      { return s_aw_techo; }

#define LOCK()      taskENTER_CRITICAL()
#define UNLOCK()    taskEXIT_CRITICAL()

/* =========================================================================
 * CONSULTAS Y PEDIDOS
 * ========================================================================= */
void load_get_config(load_config_t *cfg) {
    LOCK();
    *cfg = s_shared.cfg;
    UNLOCK();
}

void load_get_status(load_status_t *st) {
    LOCK();
    *st = s_shared;
    UNLOCK();
}

bool load_output_requested(void) {
    LOCK();
    bool on = s_shared.output_on;
    UNLOCK();
    return on;
}

prot_t load_protection(void) {
    LOCK();
    prot_t p = s_shared.prot;
    UNLOCK();
    return p;
}

float load_clamp(load_mode_t mode, float value) {
    if (mode >= LOAD_MODE_COUNT) {
        return 0.0f;
    }
    if (value < load_limits[mode].min) value = load_limits[mode].min;
    if (value > load_limits[mode].max) value = load_limits[mode].max;
    return value;
}

void load_set_config(const load_config_t *cfg) {
    load_config_t c = *cfg;
    if (c.mode >= LOAD_MODE_COUNT) {
        c.mode = LOAD_MODE_CC;
    }
    for (int m = 0; m < LOAD_MODE_COUNT; m++) {
        c.setpoint[m] = load_clamp((load_mode_t)m, c.setpoint[m]);
    }
    LOCK();
    s_shared.cfg = c;
    UNLOCK();
}

/* Redondeo a la resolución con que la consigna se muestra y se edita */
static float round_to(float x, float paso) {
    return (float)(int32_t)(x / paso + 0.5f) * paso;
}

float load_matched_setpoint(load_mode_t mode) {
    meas_t m;
    bool encendida = (s_out_state == OUT_ON) && meas_get(&m, 0) &&
                     m.current > 0.01f && m.voltage > 0.3f;
    float v = load_limits[mode].def;
    if (encendida) {
        switch (mode) {
        case LOAD_MODE_CC: v = round_to(m.current, 0.01f);             break;
        case LOAD_MODE_CR: v = round_to(m.voltage / m.current, 0.1f);  break;
        case LOAD_MODE_CP: v = round_to(m.voltage * m.current, 0.1f);  break;
        default: break;
        }
    }
    return load_clamp(mode, v);
}

void load_set_mode(load_mode_t mode) {
    if (mode >= LOAD_MODE_COUNT) {
        return;
    }
    float sp = load_matched_setpoint(mode);
    LOCK();
    if (s_shared.cfg.mode != mode) {
        s_shared.cfg.mode = mode;
        s_shared.cfg.setpoint[mode] = sp;
    }
    UNLOCK();
}

float load_set_setpoint(load_mode_t mode, float value) {
    if (mode >= LOAD_MODE_COUNT) {
        return 0.0f;
    }
    value = load_clamp(mode, value);
    LOCK();
    s_shared.cfg.setpoint[mode] = value;
    UNLOCK();
    return value;
}

bool load_set_output(bool on) {
    bool ok = true;
    // Sin una medición publicada no hay protecciones: no se enciende
    meas_t m;
    bool hay_medicion = meas_get(&m, 0);
    LOCK();
    if (on && (s_shared.prot != PROT_NONE || !hay_medicion)) {
        ok = false;
    } else {
        s_shared.output_on = on;
    }
    UNLOCK();
    return ok;
}

void load_reset(void) {
    LOCK();
    s_shared.output_on = false;
    s_shared.cfg.mode = LOAD_MODE_CC;
    for (int m = 0; m < LOAD_MODE_COUNT; m++) {
        s_shared.cfg.setpoint[m] = load_limits[m].def;
    }
    UNLOCK();
    s_vcut = 0.0f;
}

void load_protection_trip(prot_t p) {
    if (p == PROT_NONE) {
        return;
    }
    LOCK();
    if (s_shared.prot == PROT_NONE) {   // queda la primera causa
        s_shared.prot = p;
    }
    s_shared.output_on = false;
    UNLOCK();
}

void load_protection_clear(void) {
    LOCK();
    s_shared.prot = PROT_NONE;
    UNLOCK();
    adc_awd_arm();
}

/* ISR del watchdog analógico (prioridad 5): corte en caliente en el acto. La
 * tarea LOAD lleva el DAC a 0 en su próximo ciclo al ver la protección. */
static void ocp_fast_isr(void) {
    board_relay_force_open();
    UBaseType_t s = taskENTER_CRITICAL_FROM_ISR();
    if (s_shared.prot == PROT_NONE) {
        s_shared.prot = PROT_OCP_FAST;
    }
    s_shared.output_on = false;
    taskEXIT_CRITICAL_FROM_ISR(s);
}

const char *load_mode_name(load_mode_t mode) {
    static const char *const nombres[LOAD_MODE_COUNT] = { "CC", "CR", "CP" };
    return (mode < LOAD_MODE_COUNT) ? nombres[mode] : "??";
}

const char *prot_name(prot_t p) {
    switch (p) {
    case PROT_NONE:         return "NONE";
    case PROT_OTP:          return "OTP";
    case PROT_OCP:          return "OCP";
    case PROT_OCP_FAST:     return "OCP_FAST";
    case PROT_OPP:          return "OPP";
    case PROT_OVP:          return "OVP";
    case PROT_SENSOR_FAULT: return "SENSOR_FAULT";
    case PROT_FAN_STALL:    return "FAN_STALL";
    case PROT_WDG_RESET:    return "WDG_RESET";
    case PROT_LIMIT:        return "LIMIT";
    case PROT_VCUT:         return "VCUT";
    }
    return "UNKNOWN";
}

const char *prot_tag(prot_t p) {
    switch (p) {
    case PROT_NONE:         return "---";
    case PROT_OTP:          return "OTP";
    case PROT_OCP:          return "OCP";
    case PROT_OCP_FAST:     return "OCP";
    case PROT_OPP:          return "OPP";
    case PROT_OVP:          return "OVP";
    case PROT_SENSOR_FAULT: return "FLT";
    case PROT_FAN_STALL:    return "FAN";
    case PROT_WDG_RESET:    return "WDG";
    case PROT_LIMIT:        return "LIM";
    case PROT_VCUT:         return "CUT";
    }
    return "TRP";
}

/* =========================================================================
 * DAC
 * ========================================================================= */

/* 0 A es código 0 exacto, SIN el offset de calibración. Con el offset el DAC
 * quedaba en 3,22 mV (código 4), por encima de los ~2,4 mV de offset del
 * restador con corriente nula: con el relé abierto el integrador veía un error
 * positivo que nunca se cerraba y llevaba el gate al riel de 12 V, y al cerrar
 * el relé el MOSFET arrancaba saturado (windup, §4.3). Con código 0 la
 * referencia queda debajo de CURR_FB y el integrador se va al riel bajo. */
static uint16_t current_to_code(float amperes, const calib_t *cal) {
    if (amperes <= 0.0f) {
        return 0;
    }
    if (amperes > LOAD_I_MAX_A) {
        amperes = LOAD_I_MAX_A;
    }
    float v = (amperes * cal->dac_gain + cal->dac_offset) * CURR_V_PER_A;
    if (v < 0.0f) v = 0.0f;
    if (v > MCP4725_VREF_VOLTS) v = MCP4725_VREF_VOLTS;
    return (uint16_t)((v / MCP4725_VREF_VOLTS) * (float)MCP4725_MAX_CODE + 0.5f);
}

void load_init(void) {
    board_relay_init();
    i2c_init();
    mcp4725_write(0);

    // OCP rápida, en cuentas crudas del canal de corriente (sin calibración:
    // corrige menos de 1 %, irrelevante para este umbral). Requiere adc_init.
    uint16_t cuentas = (uint16_t)(LOAD_OCP_FAST_A * CURR_V_PER_A / ADC_VREF_VOLTS * ADC_MAX_COUNT);
    adc_awd_init(cuentas, ocp_fast_isr);
}

/* =========================================================================
 * TAREA
 * ========================================================================= */

bool load_is_idle(void) {
    return !load_output_requested() && s_out_state == OUT_OFF;
}

/* Sensor suelto, ver LOAD_SENS_* en load.h */
static bool sensor_sin_contacto(float t, float p, TickType_t ahora) {
    static float t_amb = 1000.0f;
    static float p_validada = 0.0f;     // potencia a la que el sensor ya respondió
    static bool  ventana = false;
    static TickType_t t_inicio;
    static float t_min;

    if (t < t_amb) t_amb = t;
    if (p < LOAD_SENS_P_RESET_W) {
        p_validada = 0.0f;
        ventana = false;
        return false;
    }
    if (!ventana) {
        if (p > LOAD_SENS_P_W && p > p_validada + LOAD_SENS_P_W) {
            if (t < t_amb + p * LOAD_SENS_R_MIN) {
                ventana = true;
                t_inicio = ahora;
                t_min = t;
            } else {
                p_validada = p;     // ya está caliente: no hay nada que probar
            }
        }
        return false;
    }
    if (p < LOAD_SENS_P_W) {            // no fue sostenida
        ventana = false;
        return false;
    }
    if (t < t_min) t_min = t;
    if (t >= t_min + LOAD_SENS_RISE_C) {
        ventana = false;
        p_validada = p;
        return false;
    }
    if ((ahora - t_inicio) >= pdMS_TO_TICKS(LOAD_SENS_WIN_MS)) {
        ventana = false;
        p_validada = 0.0f;
        return true;
    }
    return false;
}

static prot_t check_protections(const meas_t *m, const float *hist, TickType_t ahora) {
    float p = m->voltage * m->current;

    if (m->temperature < LOAD_TEMP_FAULT_MIN_C || m->temperature > LOAD_TEMP_FAULT_MAX_C) {
        return PROT_SENSOR_FAULT;
    }
    if (m->temperature > LOAD_OTP_TRIP_C) {
        return PROT_OTP;
    }
    if (sensor_sin_contacto(m->temperature, p, ahora)) {
        return PROT_SENSOR_FAULT;
    }
    if (fan_ctrl_is_stalled() && (p > LOAD_FAN_STALL_MIN_W || m->temperature > LOAD_FAN_STALL_MIN_C)) {
        return PROT_FAN_STALL;
    }
    // OVP también con la salida apagada: un DUT de más de 30 V no se puede armar
    if (m->voltage > LOAD_OVP_TRIP_V) {
        return PROT_OVP;
    }
    if (m->current > LOAD_OCP_TRIP_A) {
        return PROT_OCP;
    }
    if (p > LOAD_OPP_TRIP_W) {
        return PROT_OPP;
    }

    float consigna_max = 0.0f;
    for (int i = 0; i < LOAD_OCP_HIST_CICLOS; i++) {
        if (hist[i] > consigna_max) consigna_max = hist[i];
    }
    if (m->current > consigna_max * (1.0f + LOAD_OCP_REL_MARGIN) + LOAD_OCP_REL_FLOOR_A) {
        return PROT_OCP;
    }
    return PROT_NONE;
}

/* Corriente a pedir según el modo, con los topes de §8.3 */
static float target_current(const load_config_t *cfg, const meas_t *m) {
    float v = m->voltage;
    float i = 0.0f;

    switch (cfg->mode) {
    case LOAD_MODE_CC:
        i = cfg->setpoint[LOAD_MODE_CC];
        break;
    case LOAD_MODE_CR:
        if (v > 0.3f && cfg->setpoint[LOAD_MODE_CR] > 0.1f) {
            i = v / cfg->setpoint[LOAD_MODE_CR];
        }
        break;
    case LOAD_MODE_CP:
        if (v > 0.5f) {
            i = cfg->setpoint[LOAD_MODE_CP] / v;
        }
        break;
    default:
        break;
    }

    if (v > 0.1f && v * i > LOAD_P_MAX_W) {
        i = LOAD_P_MAX_W / v;
    }
    if (i > LOAD_I_MAX_A) i = LOAD_I_MAX_A;
    if (i < 0.0f)         i = 0.0f;
    return i;
}

static float ramp_towards(float actual, float objetivo) {
    if (actual < objetivo) {
        actual += LOAD_RAMP_STEP_A;
        if (actual > objetivo) actual = objetivo;
    } else if (actual > objetivo) {
        actual -= LOAD_RAMP_STEP_A;
        if (actual < objetivo) actual = objetivo;
    }
    return actual;
}

/* Techo de la referencia apenas se detecta el límite: por debajo de lo que
 * el DUT está dando, para que el lazo salga de saturación. */
static float aw_backoff(float i_medida) {
    float t = i_medida * (1.0f - LOAD_AW_BACKOFF_REL) - LOAD_AW_BACKOFF_A;
    return t < 0.0f ? 0.0f : t;
}

void load_task(void *arg) {
    (void)arg;

    meas_t m = {0};
    out_state_t estado = OUT_OFF;
    TickType_t t_stop = 0;
    float rampa = 0.0f;
    TickType_t t_ok_corriente = 0;     // última vez que la medición alcanzó lo pedido
    TickType_t t_vcut_ok = 0;          // última vez que V estuvo sobre el corte
    bool  aw = false;                  // anti-windup activo
    float techo = LOAD_I_MAX_A;
    float aw_ilim = 0.0f;              // corriente máxima que dio el DUT en el último límite
    TickType_t aw_t_limite = 0;        // cuándo se detectó
    uint32_t aw_hold_ms = LOAD_AW_HOLD_MS;
    TickType_t aw_t_lento = 0;         // desde cuándo se sondea despacio
    bool aw_cerca_prev = false;

    // Historia de lo mandado al DAC, para la OCP relativa
    float hist[LOAD_OCP_HIST_CICLOS] = {0};
    uint8_t hist_idx = 0;

    while (1) {
        wdg_kick(TASK_LOAD);
        TickType_t ahora = xTaskGetTickCount();

        // 1. Protecciones
        if (meas_get(&m, 0) && load_protection() == PROT_NONE) {
            load_protection_trip(check_protections(&m, hist, ahora));
        }

        load_status_t st;
        load_get_status(&st);

        // 2. Salida
        float i_cmd = 0.0f;

        if ((st.prot == PROT_LIMIT || st.prot == PROT_VCUT) && estado != OUT_OFF) {
            // No es una falla de la carga: corte en frío, como un OFF
            rampa = 0.0f;
            if (estado != OUT_STOPPING) {
                estado = OUT_STOPPING;
                t_stop = ahora;
            } else if ((ahora - t_stop) >= pdMS_TO_TICKS(LOAD_COLD_CUT_MS)) {
                board_relay_set(0);
                estado = OUT_OFF;
            }
        } else if (st.prot != PROT_NONE) {
            // Emergencia: corte en caliente, en el acto
            board_relay_set(0);
            estado = OUT_OFF;
            rampa = 0.0f;
        } else {
            switch (estado) {
            case OUT_OFF:
                rampa = 0.0f;
                if (st.output_on) {
                    board_relay_set(1);
                    estado = OUT_ARMING;
                }
                break;

            case OUT_ARMING:
                // Un ciclo con el relé cerrado y el DAC en 0
                estado = st.output_on ? OUT_ON : OUT_STOPPING;
                t_stop = ahora;
                break;

            case OUT_ON:
                if (!st.output_on) {
                    rampa = 0.0f;
                    t_stop = ahora;
                    estado = OUT_STOPPING;
                    break;
                }
            {
                float objetivo = target_current(&st.cfg, &m);
                if (aw) {
                    // Cerca del límite conocido se sondea despacio y con una
                    // detección fina: pasarse poco y por poco tiempo no llega a
                    // saturar el integrador. Lejos de él, rápido.
                    bool cerca = techo > aw_ilim - LOAD_AW_NEAR_BELOW_A &&
                                 techo < aw_ilim + LOAD_AW_NEAR_ABOVE_A;
                    if (cerca && !aw_cerca_prev) {
                        aw_t_lento = ahora;
                    }
                    aw_cerca_prev = cerca;
                    // La detección fina recién cuando la medición alcanzó al
                    // techo: viene con 100-200 ms de atraso, y al entrar a la
                    // zona desde el sondeo rápido ese atraso parecía un límite.
                    bool fina = cerca && (ahora - aw_t_lento) >= pdMS_TO_TICKS(LOAD_AW_FINE_DELAY_MS);
                    float gap = fina ? LOAD_AW_GAP_FINE_A : LOAD_AW_GAP_A;
                    float vel = cerca ? LOAD_AW_PROBE_SLOW_A_S : LOAD_AW_PROBE_A_S;

                    if (m.current > techo + LOAD_AW_SETTLE_A) {
                        // El lazo todavía no volvió a regular: el integrador se
                        // está descargando desde el riel. Esperar sin sondear.
                    } else if (techo - m.current > gap) {
                        // Se despegó: el DUT llegó a su límite otra vez
                        aw_ilim = m.current;
                        aw_t_limite = ahora;
                        aw_hold_ms *= 2;
                        if (aw_hold_ms > LOAD_AW_HOLD_MAX_MS) aw_hold_ms = LOAD_AW_HOLD_MAX_MS;
                        techo = aw_backoff(m.current);
                    } else if ((ahora - aw_t_limite) >= pdMS_TO_TICKS(aw_hold_ms)) {
                        techo += vel * LOAD_PERIOD_MS / 1000.0f;
                    }
                    if (techo >= objetivo) {
                        aw = false;                     // el DUT ya da lo pedido
                    }
                }
                if (aw && objetivo > techo) {
                    objetivo = techo;
                }
                rampa = ramp_towards(rampa, objetivo);
                i_cmd = rampa;
                break;
            }

            case OUT_STOPPING:
                rampa = 0.0f;
                if ((ahora - t_stop) >= pdMS_TO_TICKS(LOAD_COLD_CUT_MS)) {
                    board_relay_set(0);
                    estado = OUT_OFF;
                }
                break;
            }
        }

        s_out_state = estado;

        // Corte por tensión mínima
        if (estado != OUT_ON || s_vcut <= 0.0f || m.voltage >= s_vcut) {
            t_vcut_ok = ahora;
        } else if ((ahora - t_vcut_ok) >= pdMS_TO_TICKS(LOAD_VCUT_MS)) {
            load_protection_trip(PROT_VCUT);
            t_vcut_ok = ahora;
        }

        // Medido vs pedido. Con el techo activo no se mira: la referencia ya
        // está por debajo de la medición a propósito.
        if (estado != OUT_ON) {
            aw = false;
            t_ok_corriente = ahora;
        } else if (aw || m.current >= i_cmd * 0.98f - 0.02f) {
            t_ok_corriente = ahora;
        } else if ((ahora - t_ok_corriente) >= pdMS_TO_TICKS(LOAD_LIMITED_MS)) {
            if (s_lim_mode == LOAD_LIM_TRIP) {
                // Cortar: consigna segura y protección latcheada (corte en frío)
                LOCK();
                s_shared.cfg.setpoint[st.cfg.mode] = load_limits[st.cfg.mode].def;
                UNLOCK();
                load_protection_trip(PROT_LIMIT);
                t_ok_corriente = ahora;
            } else {
                aw = true;
                aw_ilim = m.current;
                aw_t_limite = ahora;
                aw_hold_ms = LOAD_AW_HOLD_MS;
                techo = aw_backoff(m.current);
            }
        }
        s_limited = aw;
        s_aw_techo = aw ? techo : LOAD_I_MAX_A;
        s_i_cmd = i_cmd;

        // 3. DAC
        calib_t cal;
        calib_get(&cal);
        int res = mcp4725_write(current_to_code(i_cmd, &cal));

        hist[hist_idx] = i_cmd;
        hist_idx = (uint8_t)((hist_idx + 1) % LOAD_OCP_HIST_CICLOS);

        vTaskDelay(pdMS_TO_TICKS(res < 0 ? LOAD_PERIOD_DAC_ERR_MS : LOAD_PERIOD_MS));
    }
}
