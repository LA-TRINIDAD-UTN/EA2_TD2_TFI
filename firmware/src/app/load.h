#ifndef APP_LOAD_H
#define APP_LOAD_H

#include <stdint.h>
#include <stdbool.h>

/* =========================================================================
 * CONTROL DE LA CARGA (tarea LOAD)
 *
 * Es el dueño del estado de la carga: modo, consignas, salida pedida y
 * protección disparada. La UI y SCPI no tocan el hardware: piden cosas por
 * estas funciones, y la tarea LOAD es la única que escribe el DAC y el relé.
 * Así el corte en frío (DAC a 0, esperar, recién ahí abrir el relé) está en un
 * solo lugar y no depende de que cada pedido lo haga bien.
 *
 * Ciclo de 20 ms:
 *   1. Toma la última medición y evalúa las protecciones (§8.2).
 *   2. Avanza la máquina de estados de la salida:
 *        OFF      relé abierto, DAC en 0.
 *        ARMING   se pidió ON: relé cerrado, DAC todavía en 0 un ciclo, para
 *                 que el contacto termine de cerrar sin corriente.
 *        ON       consigna según el modo, con los topes de §8.3 y la rampa.
 *        STOPPING se pidió OFF: DAC en 0 y LOAD_COLD_CUT_MS después se abre
 *                 el relé (corte en frío, §8.1).
 *      Una protección corta en el acto, en caliente: DAC a 0 y relé abierto.
 *   3. Escribe el DAC.
 * ========================================================================= */

typedef enum {
    LOAD_MODE_CC = 0,
    LOAD_MODE_CR,
    LOAD_MODE_CP,
    LOAD_MODE_COUNT
} load_mode_t;

typedef enum {
    PROT_NONE = 0,
    PROT_OTP,
    PROT_OCP,
    PROT_OCP_FAST,      // watchdog analógico del ADC: una sola muestra arriba de LOAD_OCP_FAST_A
    PROT_OPP,
    PROT_OVP,
    PROT_SENSOR_FAULT,
    PROT_FAN_STALL,     // ventilador trabado con la carga disipando
    PROT_WDG_RESET,     // el arranque viene de un reset del watchdog
    PROT_LIMIT,         // DUT que no entrega lo pedido, con OUTP:LIM:MODE TRIP
    PROT_VCUT           // tensión del DUT bajo el corte de SOUR:VOLT:CUT (fin de descarga)
} prot_t;

typedef struct {
    load_mode_t mode;
    float       setpoint[LOAD_MODE_COUNT];  // A en CC, ohm en CR, W en CP
} load_config_t;

typedef struct {
    load_config_t cfg;
    bool          output_on;    // salida pedida (lo que devuelve OUTP:STAT?)
    prot_t        prot;
} load_status_t;

/* Rango y valor de arranque de cada consigna */
typedef struct {
    float min, max, def;
} load_limits_t;
extern const load_limits_t load_limits[LOAD_MODE_COUNT];

/* ---- Límites del instrumento (§8.3) -------------------------------------
 * Recortan lo que se le pide al lazo. */
#define LOAD_I_MAX_A            5.0f
#define LOAD_P_MAX_W            60.0f

/* ---- Protecciones (§8.2) -------------------------------------------------
 * Se comparan contra la MEDICIÓN, no contra la consigna: el recorte de §8.3
 * no ve un MOSFET en corto, un lazo roto ni un DUT de más de 30 V. Para eso
 * el único actuador que sirve es el relé.
 *
 * Sin antirrebote propio: cada medición ya es el promedio de 100 ms (meas.h),
 * así que el sobrepico de us del lazo no la mueve.
 *
 * Los umbrales quedan apenas arriba de la spec para no disparar por la
 * exactitud de la medición (±0,25 % en V, ±0,6 % en I). Fondos de escala del
 * ADC: ~33 V y ~6,4 A, los dos umbrales son medibles. */
#define LOAD_OTP_TRIP_C         70.0f   // LM35 sobre el encapsulado (~Tc); fan al 100 % desde 60 °C
#define LOAD_OVP_TRIP_V         31.0f   // spec 30 V
#define LOAD_OCP_TRIP_A         5.3f    // spec 5 A

/* OCP rápida: comparador del ADC sobre cada muestra de corriente (2 kHz), sin
 * esperar la ventana de 100 ms. Abre el relé desde la ISR en < 1 ms. Es para
 * un MOSFET en corto o un lazo roto, no para excesos chicos (esos los ve la
 * OCP por promedio), así que el umbral va lejos del 5 A nominal. Fondo de
 * escala del canal: 3,3 V / 0,517 V/A = 6,38 A. */
#define LOAD_OCP_FAST_A         6.0f
#define LOAD_OPP_TRIP_W         65.0f   // spec 60 W
#define LOAD_TEMP_FAULT_MIN_C   5.0f    // LM35 abierto o en corto
#define LOAD_TEMP_FAULT_MAX_C   130.0f

/* Sensor suelto (§8.2.1): un LM35 que lee aire da una temperatura plausible y
 * deja ciega a la OTP. Al subir la potencia por encima de LOAD_SENS_P_W (o
 * LOAD_SENS_P_W más que en el último control), con el sensor por debajo del
 * equilibrio esperado (T_amb + P * LOAD_SENS_R_MIN), la temperatura tiene que
 * subir LOAD_SENS_RISE_C sobre el mínimo de la ventana en LOAD_SENS_WIN_MS. Si
 * no sube -> PROT_SENSOR_FAULT. Una vez que subió queda validado: en régimen
 * (temperatura plana) o enfriando con menos potencia no se controla, que es
 * cuando una regla de "no sube" dispararía en falso. T_amb es la mínima vista
 * desde el arranque. R_MIN es la mitad de los ~0,6 °C/W medidos. */
#define LOAD_SENS_P_W           20.0f
#define LOAD_SENS_P_RESET_W     10.0f   // debajo de esto se olvida la validación
#define LOAD_SENS_R_MIN         0.30f   // °C/W
#define LOAD_SENS_RISE_C        2.0f
#define LOAD_SENS_WIN_MS        60000

/* Corte por tensión mínima (SOUR:VOLT:CUT, 0 = apagado): con la salida
 * encendida y V < corte durante LOAD_VCUT_MS -> PROT_VCUT con corte en frío.
 * Es el fin de una descarga de batería, sin depender de la PC. No se guarda:
 * arranca apagado y *RST lo apaga. */
#define LOAD_VCUT_MS            500

/* FAN_STALL corta sólo si hay algo que disipar: un tacómetro sin pulsos con
 * la carga en reposo no es una emergencia. */
#define LOAD_FAN_STALL_MIN_W    5.0f
#define LOAD_FAN_STALL_MIN_C    45.0f

/* OCP relativa: la corriente medida no sigue a la consigna (lazo roto, MOSFET
 * en corto con consigna baja). Se compara contra el MÁXIMO de lo mandado al
 * DAC en los últimos LOAD_OCP_HIST_CICLOS ciclos, porque la medición llega con
 * hasta ~200 ms de atraso (ventana de 100 ms + edad de la muestra): contra la
 * consigna instantánea, una rampa hacia abajo dispararía en falso. El piso
 * absoluto evita que salte por ruido con consignas chicas. */
#define LOAD_OCP_REL_MARGIN     0.15f   // +15 % sobre la consigna
#define LOAD_OCP_REL_FLOOR_A    0.05f   // + 50 mA fijos
#define LOAD_OCP_HIST_CICLOS    15      // 15 x 20 ms = 300 ms

/* ---- Dinámica ------------------------------------------------------------ */
#define LOAD_PERIOD_MS          20
#define LOAD_PERIOD_DAC_ERR_MS  200     // si el DAC no responde, no saturar el bus
/* Rampa de consigna (§4.3.1): 0,5 A por ciclo = 25 A/s. El RC de referencia se
 * validó con escalones de 0,5 A (0 % de sobrepico); con 1 A se salía de lo
 * medido. */
#define LOAD_RAMP_STEP_A        0.5f
/* Corte en frío: tiempo con el DAC en 0 antes de abrir el relé. El lazo baja
 * la corriente en mucho menos; esto es margen. */
#define LOAD_COLD_CUT_MS        50

void load_init(void);
void load_task(void *arg);

/* Consultas (seguras desde cualquier tarea) */
void load_get_config(load_config_t *cfg);
void load_get_status(load_status_t *st);
bool load_output_requested(void);
prot_t load_protection(void);
bool load_is_idle(void);            // salida apagada y relé abierto

/* Pedidos */
void  load_set_config(const load_config_t *cfg);    // recorta cada consigna a su rango
/* Cambia de modo sin salto: con la salida encendida y corriente medible, la
 * consigna del modo nuevo arranca en lo que estaba pasando (R = V/I, P = V*I,
 * I medida). Si no, en el valor seguro: 0 A, R máxima, 0 W. */
void  load_set_mode(load_mode_t mode);
float load_matched_setpoint(load_mode_t mode);   // el valor que usaría load_set_mode
float load_set_setpoint(load_mode_t mode, float value); // devuelve el valor recortado
float load_clamp(load_mode_t mode, float value);
bool  load_set_output(bool on);     // false si se pidió ON con una protección disparada o sin mediciones
void  load_reset(void);             // *RST: salida OFF, modo CC, consignas de arranque

/* Protecciones latcheadas: una vez disparada, la salida no se puede encender
 * hasta que alguien la reconozca. Si la causa sigue, vuelve a disparar. */
void load_protection_trip(prot_t p);
/* Corriente que LOAD le pide al lazo ahora (A, después de rampa y recortes).
 * En CR y CP es la que resulta de la ley del modo. 0 con la salida apagada. */
float load_current_command(void);

/* ---- Anti-windup: DUT que no entrega lo pedido ----------------------------
 * Si la corriente medida queda por debajo de lo pedido (i < 0,98 i_cmd -
 * 20 mA) durante LOAD_LIMITED_MS, el DUT no puede darla: fuente en
 * limitación, batería que cae. El integrador del lazo analógico se va al
 * riel, el MOSFET satura y el DUT colapsa (una fuente en CC cae a ~0 V).
 * Cuando el DUT se recupera, la corriente salta por encima de la consigna
 * hasta que el integrador se descarga, y puede disparar la OCP relativa.
 *
 * Entonces la referencia pasa a tener un techo LOAD_AW_BACKOFF por debajo de
 * la corriente medida: el lazo vuelve a regular, el DUT sale de su límite y
 * entrega su máximo sin colapsar. Se guarda esa corriente como límite
 * conocido y, LOAD_AW_HOLD_MS después y con la corriente ya siguiendo al
 * techo, se sondea hacia arriba: rápido hasta cerca del límite, despacio y con
 * detección fina al cruzarlo, y rápido de nuevo si lo pasó (el DUT se
 * recuperó) hasta llegar a la consigna, donde se termina. Si se despega, se
 * vuelve a bajar. La recuperación es una rampa, no un salto.
 *
 * load_is_limited() es true mientras el techo está activo (OLED: LIMITADO,
 * SCPI: OUTPut:LIMited?). */
bool  load_is_limited(void);
float load_aw_ceiling(void);            // techo actual en A (sin sentido si no está limitado)
#define LOAD_LIMITED_MS         500
#define LOAD_AW_BACKOFF_A       0.03f   // techo = i_medida * 0,95 - 30 mA
#define LOAD_AW_BACKOFF_REL     0.05f
/* Mientras la medición siga más de LOAD_AW_SETTLE_A por encima del techo, el
 * lazo no volvió a regular (el integrador se descarga con un error chico, en
 * cientos de ms) y no se sondea. Sondear sin esperar dejaba el lazo saturado
 * para siempre: probado con una fuente limitada a 0,5 A. */
#define LOAD_AW_SETTLE_A        0.01f
/* Espera en el techo después de cada límite: arranca en LOAD_AW_HOLD_MS y se
 * duplica cada vez que se vuelve a encontrar el límite, hasta
 * LOAD_AW_HOLD_MAX_MS. Así el DUT pasa casi todo el tiempo estable y el pulso
 * de cada sondeo queda cada vez más espaciado. */
#define LOAD_AW_HOLD_MS         5000
#define LOAD_AW_HOLD_MAX_MS     60000

/* Qué hacer con un DUT que no entrega lo pedido (OUTPut:LIMited:MODE):
 *   TRACK  anti-windup (por defecto): seguir dándole su máximo
 *   TRIP   cortar: PROT_LIMIT latcheada, corte en frío y consigna segura */
typedef enum { LOAD_LIM_TRACK = 0, LOAD_LIM_TRIP } load_lim_mode_t;
void            load_set_lim_mode(load_lim_mode_t m);
load_lim_mode_t load_lim_mode(void);

void  load_set_vcut(float v);   // 0 apaga; se recorta a 0..LOAD_OVP_TRIP_V
float load_vcut(void);
#define LOAD_AW_PROBE_A_S       0.25f   // sondeo lejos del límite conocido
#define LOAD_AW_GAP_A           0.10f   //   y techo - i_medida que indica límite
#define LOAD_AW_PROBE_SLOW_A_S  0.02f   // sondeo cerca del límite conocido
#define LOAD_AW_GAP_FINE_A      0.02f   //   y su detección, que vale recién
#define LOAD_AW_FINE_DELAY_MS   300     //   después de este tiempo de sondeo lento
#define LOAD_AW_NEAR_BELOW_A    0.02f   // "cerca": de 20 mA abajo
#define LOAD_AW_NEAR_ABOVE_A    0.05f   //   a 50 mA arriba del límite conocido

void load_protection_clear(void);     // también rearma la OCP rápida

const char *load_mode_name(load_mode_t mode);   // "CC", "CR", "CP"
const char *prot_name(prot_t p);                // para SCPI: "SENSOR_FAULT"
const char *prot_tag(prot_t p);                 // para el OLED, 3 letras: "FLT"

#endif /* APP_LOAD_H */
