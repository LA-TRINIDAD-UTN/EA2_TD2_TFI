#include <string.h>
#include <stddef.h>
#include "scpi_cmds.h"
#include "load.h"
#include "meas.h"
#include "ui.h"
#include "wdg.h"
#include "tasks.h"
#include "fmt.h"
#include "sysmem.h"
#include "calib.h"
#include "drivers/encoder.h"
#include "drivers/adc.h"

/* Decimales de cada magnitud en las respuestas */
#define DEC_V   3
#define DEC_A   4
#define DEC_W   3
#define DEC_C   1
#define DEC_R   3

/* Espera máxima por una medición (sólo pesa en los primeros 100 ms) */
#define MEAS_WAIT   pdMS_TO_TICKS(50)

static const scpi_choice_def_t s_mode_choices[] = {
    {"CC", LOAD_MODE_CC},
    {"CR", LOAD_MODE_CR},
    {"CP", LOAD_MODE_CP},
    SCPI_CHOICE_LIST_END
};

/* Número en punto fijo como elemento de la respuesta */
static void result_fixed(scpi_t *context, float v, uint8_t decimals) {
    char buf[16];
    size_t n = fmt_fixed(buf, sizeof(buf), v, decimals);
    SCPI_ResultCharacters(context, buf, n);
}

static void result_str(scpi_t *context, const char *s) {
    SCPI_ResultCharacters(context, s, strlen(s));
}

/* =========================================================================
 * OUTPut
 * ========================================================================= */
static scpi_result_t output_state(scpi_t *context) {
    scpi_bool_t on;
    if (!SCPI_ParamBool(context, &on, TRUE)) {
        return SCPI_RES_ERR;
    }
    if (!load_set_output(on)) {
        // ON con una protección disparada o todavía sin mediciones
        SCPI_ErrorPush(context, SCPI_ERROR_EXECUTION_ERROR);
        return SCPI_RES_ERR;
    }
    return SCPI_RES_OK;
}

static scpi_result_t output_state_q(scpi_t *context) {
    SCPI_ResultBool(context, load_output_requested() ? TRUE : FALSE);
    return SCPI_RES_OK;
}

static scpi_result_t output_prot_tripped_q(scpi_t *context) {
    SCPI_ResultMnemonic(context, prot_name(load_protection()));
    return SCPI_RES_OK;
}

static scpi_result_t output_prot_clear(scpi_t *context) {
    (void)context;
    load_protection_clear();
    return SCPI_RES_OK;
}

/* =========================================================================
 * SOURce
 * ========================================================================= */
static scpi_result_t source_function(scpi_t *context) {
    int32_t mode;
    if (!SCPI_ParamChoice(context, s_mode_choices, &mode, TRUE)) {
        return SCPI_RES_ERR;
    }
    load_set_mode((load_mode_t)mode);
    return SCPI_RES_OK;
}

static scpi_result_t source_function_q(scpi_t *context) {
    load_config_t c;
    load_get_config(&c);
    SCPI_ResultMnemonic(context, load_mode_name(c.mode));
    return SCPI_RES_OK;
}

static scpi_result_t set_level(scpi_t *context, load_mode_t mode) {
    float v;
    if (!SCPI_ParamFloat(context, &v, TRUE)) {
        return SCPI_RES_ERR;
    }
    load_set_setpoint(mode, v);     // fuera de rango se recorta, como antes
    return SCPI_RES_OK;
}

static scpi_result_t get_level(scpi_t *context, load_mode_t mode, uint8_t decimals) {
    load_config_t c;
    load_get_config(&c);
    result_fixed(context, c.setpoint[mode], decimals);
    return SCPI_RES_OK;
}

static scpi_result_t source_curr(scpi_t *c)   { return set_level(c, LOAD_MODE_CC); }
static scpi_result_t source_curr_q(scpi_t *c) { return get_level(c, LOAD_MODE_CC, DEC_A); }
static scpi_result_t source_res(scpi_t *c)    { return set_level(c, LOAD_MODE_CR); }
static scpi_result_t source_res_q(scpi_t *c)  { return get_level(c, LOAD_MODE_CR, DEC_R); }
static scpi_result_t source_pow(scpi_t *c)    { return set_level(c, LOAD_MODE_CP); }
static scpi_result_t source_pow_q(scpi_t *c)  { return get_level(c, LOAD_MODE_CP, DEC_W); }

/* =========================================================================
 * MEASure
 * ========================================================================= */
static meas_t measure(void) {
    meas_t m = {0};
    meas_get(&m, MEAS_WAIT);
    return m;
}

static scpi_result_t measure_volt_q(scpi_t *context) {
    result_fixed(context, measure().voltage, DEC_V);
    return SCPI_RES_OK;
}

static scpi_result_t measure_curr_q(scpi_t *context) {
    result_fixed(context, measure().current, DEC_A);
    return SCPI_RES_OK;
}

static scpi_result_t measure_pow_q(scpi_t *context) {
    meas_t m = measure();
    result_fixed(context, m.voltage * m.current, DEC_W);
    return SCPI_RES_OK;
}

static scpi_result_t measure_temp_q(scpi_t *context) {
    result_fixed(context, measure().temperature, DEC_C);
    return SCPI_RES_OK;
}

/* "V, I, P, T" en una sola respuesta, todo de la misma ventana de 100 ms */
static scpi_result_t measure_all_q(scpi_t *context) {
    meas_t m;
    if (meas_get(&m, MEAS_WAIT)) {
        result_fixed(context, m.voltage, DEC_V);
        result_fixed(context, m.current, DEC_A);
        result_fixed(context, m.voltage * m.current, DEC_W);
        result_fixed(context, m.temperature, DEC_C);
    }
    return SCPI_RES_OK;
}

/* =========================================================================
 * SYSTem
 * ========================================================================= */
static scpi_result_t system_local(scpi_t *context) {
    (void)context;
    ui_set_remote(false);
    return SCPI_RES_OK;
}

static scpi_result_t system_remote(scpi_t *context) {
    (void)context;
    ui_set_remote(true);
    return SCPI_RES_OK;
}

/* =========================================================================
 * DIAGnostic
 * ========================================================================= */

/* DIAGnostic:RAW? -> cuentas crudas promediadas del ADC: I, V, T. Para
 * calibrar: sin escalar, se ve el ruido real y no hay doble redondeo. */
static scpi_result_t diag_raw_q(scpi_t *context) {
    meas_t m;
    if (meas_get(&m, MEAS_WAIT)) {
        SCPI_ResultUInt32(context, m.raw_current);
        SCPI_ResultUInt32(context, m.raw_voltage);
        SCPI_ResultUInt32(context, m.raw_temp);
    }
    return SCPI_RES_OK;
}

/* DIAGnostic:ENCoder? -> cuenta cruda de TIM4. Se lee, se giran 10 muescas,
 * se vuelve a leer y la diferencia / 10 va en ENCODER_COUNTS_PER_DETENT. */
static scpi_result_t diag_encoder_q(scpi_t *context) {
    SCPI_ResultInt32(context, encoder_get_raw());
    return SCPI_RES_OK;
}

/* DIAGnostic:CRASh? -> causa del último reset del watchdog (ver wdg.h)
 *   NONE
 *   STALL,<tareas atrasadas>,<corriendo>,PC,LR,uptime_ms
 *   HARDFAULT,<tarea>,PC,LR,CFSR,HFSR,BFAR,uptime_ms
 *   STACK_OVF,<tarea>,uptime_ms
 * El PC se traduce con arm-none-eabi-addr2line -f -e build/app.elf <PC>,
 * con el .elf que estaba grabado cuando se colgó. */
static void cat_hex(char *buf, size_t size, uint32_t v) {
    char h[12];
    fmt_hex32(h, sizeof(h), v);
    fmt_cat(buf, size, ",");
    fmt_cat(buf, size, h);
}

static void cat_uint(char *buf, size_t size, uint32_t v) {
    char d[12];
    fmt_uint(d, sizeof(d), v);
    fmt_cat(buf, size, ",");
    fmt_cat(buf, size, d);
}

static scpi_result_t diag_crash_q(scpi_t *context) {
    const wdg_crash_log_t *c = wdg_last_crash();
    char buf[112] = "";

    if (c == NULL) {
        result_str(context, "NONE");
        return SCPI_RES_OK;
    }

    switch (c->cause) {
    case WDG_CRASH_STALL: {
        fmt_cat(buf, sizeof(buf), "STALL,");
        int primera = 1;
        for (int i = 0; i < TASK_COUNT; i++) {
            if (c->stale_mask & (1UL << i)) {
                if (!primera) fmt_cat(buf, sizeof(buf), "|");
                fmt_cat(buf, sizeof(buf), task_name((task_id_t)i));
                primera = 0;
            }
        }
        fmt_cat(buf, sizeof(buf), ",");
        fmt_cat(buf, sizeof(buf), c->task);
        cat_hex(buf, sizeof(buf), c->pc);
        cat_hex(buf, sizeof(buf), c->lr);
        cat_uint(buf, sizeof(buf), c->uptime_ms);
        break;
    }
    case WDG_CRASH_HARDFAULT:
        fmt_cat(buf, sizeof(buf), "HARDFAULT,");
        fmt_cat(buf, sizeof(buf), c->task);
        cat_hex(buf, sizeof(buf), c->pc);
        cat_hex(buf, sizeof(buf), c->lr);
        cat_hex(buf, sizeof(buf), c->cfsr);
        cat_hex(buf, sizeof(buf), c->hfsr);
        cat_hex(buf, sizeof(buf), c->bfar);
        cat_uint(buf, sizeof(buf), c->uptime_ms);
        break;
    case WDG_CRASH_STACK_OVF:
        fmt_cat(buf, sizeof(buf), "STACK_OVF,");
        fmt_cat(buf, sizeof(buf), c->task);
        cat_uint(buf, sizeof(buf), c->uptime_ms);
        break;
    default:
        fmt_cat(buf, sizeof(buf), "UNKNOWN");
        cat_uint(buf, sizeof(buf), c->cause);
        break;
    }

    result_str(context, buf);
    return SCPI_RES_OK;
}

/* DIAGnostic:MEMory? -> RAM que le sobra a cada cosa, en bytes:
 *   LOAD:<libre>/<total>,MEAS:...,WDG:...,HEAP:<usado>/<total>,ADC_OVR:<n>
 * ADC_OVR cuenta ventanas de 100 ms que MEAS no llegó a leer (debería ser 0).
 * Lo libre de cada stack es el MÍNIMO desde el arranque (marca de agua), así
 * que conviene leerlo después de usar todo: SCPI, edición, protecciones. HEAP
 * es el de newlib (malloc de strtod al parsear números de SCPI); con
 * asignación estática, FreeRTOS no tiene heap. */
static scpi_result_t diag_memory_q(scpi_t *context) {
    char buf[176] = "";
    char num[12];

    for (int i = 0; i < TASK_COUNT; i++) {
        if (i > 0) fmt_cat(buf, sizeof(buf), ",");
        fmt_cat(buf, sizeof(buf), task_name((task_id_t)i));
        fmt_cat(buf, sizeof(buf), ":");
        fmt_uint(num, sizeof(num), task_stack_free_bytes((task_id_t)i));
        fmt_cat(buf, sizeof(buf), num);
        fmt_cat(buf, sizeof(buf), "/");
        fmt_uint(num, sizeof(num), task_stack_size_bytes((task_id_t)i));
        fmt_cat(buf, sizeof(buf), num);
    }
    fmt_cat(buf, sizeof(buf), ",HEAP:");
    fmt_uint(num, sizeof(num), sysmem_heap_peak());
    fmt_cat(buf, sizeof(buf), num);
    fmt_cat(buf, sizeof(buf), "/");
    fmt_uint(num, sizeof(num), sysmem_heap_size());
    fmt_cat(buf, sizeof(buf), num);
    fmt_cat(buf, sizeof(buf), ",ADC_OVR:");
    fmt_uint(num, sizeof(num), adc_overruns());
    fmt_cat(buf, sizeof(buf), num);

    result_str(context, buf);
    return SCPI_RES_OK;
}

/* DIAG:ADC? -> TIM3_CNT,DMA_CNDTR,ADC_SR,ADC_CR2,DMA_IRQS */
static scpi_result_t diag_adc_q(scpi_t *context) {
    uint32_t d[5];
    adc_debug(d);
    for (int k = 0; k < 5; k++) {
        SCPI_ResultUInt32(context, d[k]);
    }
    return SCPI_RES_OK;
}

static const scpi_choice_def_t s_lim_choices[] = {
    {"TRACK", LOAD_LIM_TRACK},
    {"TRIP",  LOAD_LIM_TRIP},
    SCPI_CHOICE_LIST_END
};

/* OUTPut:LIMited:MODE TRACK|TRIP (ver load.h). No se guarda: arranca en TRACK. */
static scpi_result_t output_lim_mode(scpi_t *context) {
    int32_t m;
    if (!SCPI_ParamChoice(context, s_lim_choices, &m, TRUE)) {
        return SCPI_RES_ERR;
    }
    load_set_lim_mode((load_lim_mode_t)m);
    return SCPI_RES_OK;
}

static scpi_result_t output_lim_mode_q(scpi_t *context) {
    result_str(context, load_lim_mode() == LOAD_LIM_TRIP ? "TRIP" : "TRACK");
    return SCPI_RES_OK;
}

/* OUTPut:LIMited? -> 0 | 1,<techo A>: el DUT no entrega lo pedido y la
 * referencia está acotada (anti-windup, ver load.h) */
static scpi_result_t output_limited_q(scpi_t *context) {
    if (load_is_limited()) {
        SCPI_ResultInt32(context, 1);
        result_fixed(context, load_aw_ceiling(), 4);
    } else {
        SCPI_ResultInt32(context, 0);
    }
    return SCPI_RES_OK;
}

/* SOURce:VOLTage:CUToff <V> (0 apaga). Fin de descarga sin depender de la PC:
 * con V < corte 0,5 s, corte en frío y protección VCUT (ver load.h). */
static scpi_result_t source_vcut(scpi_t *context) {
    float v;
    if (!SCPI_ParamFloat(context, &v, TRUE)) {
        return SCPI_RES_ERR;
    }
    load_set_vcut(v);
    return SCPI_RES_OK;
}

static scpi_result_t source_vcut_q(scpi_t *context) {
    result_fixed(context, load_vcut(), DEC_V);
    return SCPI_RES_OK;
}

/* =========================================================================
 * CALibration (ver calib.h)
 *
 * Los coeficientes valen en el acto pero se pierden al reiniciar si no se
 * manda CAL:SAVE. Un valor fuera de rango da -224 y no cambia nada.
 * ========================================================================= */
#define DEC_CAL 6

/* Carga uno o dos floats del comando en los campos de calib_t indicados por
 * su offset dentro de la estructura. */
static scpi_result_t cal_set_fields(scpi_t *context, size_t off_a, int con_b, size_t off_b) {
    calib_t c;
    calib_get(&c);
    float *a = (float *)((uint8_t *)&c + off_a);
    float *b = (float *)((uint8_t *)&c + off_b);
    if (!SCPI_ParamFloat(context, a, TRUE) ||
        (con_b && !SCPI_ParamFloat(context, b, TRUE))) {
        return SCPI_RES_ERR;
    }
    if (!calib_set(&c)) {
        SCPI_ErrorPush(context, SCPI_ERROR_ILLEGAL_PARAMETER_VALUE);
        return SCPI_RES_ERR;
    }
    return SCPI_RES_OK;
}

static scpi_result_t cal_get_fields(scpi_t *context, size_t off_a, int con_b, size_t off_b) {
    calib_t c;
    calib_get(&c);
    result_fixed(context, *(float *)((uint8_t *)&c + off_a), DEC_CAL);
    if (con_b) {
        result_fixed(context, *(float *)((uint8_t *)&c + off_b), DEC_CAL);
    }
    return SCPI_RES_OK;
}

#define CAL_PAIR(nombre, g, o) \
    static scpi_result_t cal_##nombre(scpi_t *ctx) { \
        return cal_set_fields(ctx, offsetof(calib_t, g), 1, offsetof(calib_t, o)); } \
    static scpi_result_t cal_##nombre##_q(scpi_t *ctx) { \
        return cal_get_fields(ctx, offsetof(calib_t, g), 1, offsetof(calib_t, o)); }

CAL_PAIR(volt, volt_gain, volt_offset)
CAL_PAIR(curr, curr_gain, curr_offset)
CAL_PAIR(dac,  dac_gain,  dac_offset)

static scpi_result_t cal_temp(scpi_t *ctx) {
    return cal_set_fields(ctx, offsetof(calib_t, temp_offset), 0, 0);
}
static scpi_result_t cal_temp_q(scpi_t *ctx) {
    return cal_get_fields(ctx, offsetof(calib_t, temp_offset), 0, 0);
}

static scpi_result_t cal_save(scpi_t *context) {
    if (calib_save() != 0) {
        // Con la salida encendida no se graba (la CPU se frena ~30 ms), o
        // falló el borrado o el programado de la flash
        SCPI_ErrorPush(context, SCPI_ERROR_EXECUTION_ERROR);
        return SCPI_RES_ERR;
    }
    return SCPI_RES_OK;
}

static scpi_result_t cal_default(scpi_t *context) {
    (void)context;
    calib_t c;
    calib_defaults(&c);
    calib_set(&c);
    return SCPI_RES_OK;
}

static scpi_result_t cal_state_q(scpi_t *context) {
    result_str(context, calib_from_flash() ? "FLASH" : "DEFAULT");
    SCPI_ResultInt32(context, calib_dirty() ? 1 : 0);
    return SCPI_RES_OK;
}

/* =========================================================================
 * TABLA
 * ========================================================================= */
const scpi_command_t scpi_commands[] = {
    /* §7.1 IEEE 488.2 */
    { .pattern = "*IDN?",                       .callback = SCPI_CoreIdnQ },
    { .pattern = "*RST",                        .callback = SCPI_CoreRst },
    { .pattern = "*CLS",                        .callback = SCPI_CoreCls },

    /* §7.2 OUTPut */
    { .pattern = "OUTPut:STATe",                .callback = output_state },
    { .pattern = "OUTPut:STATe?",               .callback = output_state_q },
    { .pattern = "OUTPut:PROTection:TRIPped?",  .callback = output_prot_tripped_q },
    { .pattern = "OUTPut:PROTection:CLEar",     .callback = output_prot_clear },
    { .pattern = "OUTPut:LIMited?",             .callback = output_limited_q },
    { .pattern = "OUTPut:LIMited:MODE",         .callback = output_lim_mode },
    { .pattern = "OUTPut:LIMited:MODE?",        .callback = output_lim_mode_q },

    /* §7.3 SOURce */
    { .pattern = "SOURce:FUNCtion",             .callback = source_function },
    { .pattern = "SOURce:FUNCtion?",            .callback = source_function_q },
    { .pattern = "SOURce:CURRent:LEVel",        .callback = source_curr },
    { .pattern = "SOURce:CURRent:LEVel?",       .callback = source_curr_q },
    { .pattern = "SOURce:RESistance:LEVel",     .callback = source_res },
    { .pattern = "SOURce:RESistance:LEVel?",    .callback = source_res_q },
    { .pattern = "SOURce:POWer:LEVel",          .callback = source_pow },
    { .pattern = "SOURce:POWer:LEVel?",         .callback = source_pow_q },
    { .pattern = "SOURce:VOLTage:CUToff",       .callback = source_vcut },
    { .pattern = "SOURce:VOLTage:CUToff?",      .callback = source_vcut_q },

    /* §7.4 MEASure */
    { .pattern = "MEASure:VOLTage?",            .callback = measure_volt_q },
    { .pattern = "MEASure:CURRent?",            .callback = measure_curr_q },
    { .pattern = "MEASure:POWer?",              .callback = measure_pow_q },
    { .pattern = "MEASure:TEMPerature?",        .callback = measure_temp_q },
    { .pattern = "MEASure:ALL?",                .callback = measure_all_q },

    /* §7.5 SYSTem */
    { .pattern = "SYSTem:ERRor?",               .callback = SCPI_SystemErrorNextQ },
    { .pattern = "SYSTem:LOCal",                .callback = system_local },
    { .pattern = "SYSTem:REMote",               .callback = system_remote },

    /* Diagnóstico */
    { .pattern = "DIAGnostic:RAW?",             .callback = diag_raw_q },
    { .pattern = "DIAGnostic:ENCoder?",         .callback = diag_encoder_q },
    { .pattern = "DIAGnostic:CRASh?",           .callback = diag_crash_q },
    { .pattern = "DIAGnostic:MEMory?",          .callback = diag_memory_q },

    { .pattern = "DIAGnostic:ADC?",             .callback = diag_adc_q },

    /* Calibración (calib.h) */
    { .pattern = "CALibration:VOLTage",         .callback = cal_volt },
    { .pattern = "CALibration:VOLTage?",        .callback = cal_volt_q },
    { .pattern = "CALibration:CURRent",         .callback = cal_curr },
    { .pattern = "CALibration:CURRent?",        .callback = cal_curr_q },
    { .pattern = "CALibration:DAC",             .callback = cal_dac },
    { .pattern = "CALibration:DAC?",            .callback = cal_dac_q },
    { .pattern = "CALibration:TEMPerature",     .callback = cal_temp },
    { .pattern = "CALibration:TEMPerature?",    .callback = cal_temp_q },
    { .pattern = "CALibration:SAVE",            .callback = cal_save },
    { .pattern = "CALibration:DEFault",         .callback = cal_default },
    { .pattern = "CALibration:STATe?",          .callback = cal_state_q },

    SCPI_CMD_LIST_END
};
