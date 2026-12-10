#ifndef APP_CALIB_H
#define APP_CALIB_H

#include <stdbool.h>

/* =========================================================================
 * ESCALAS DEL HARDWARE Y CALIBRACIÓN
 *
 * Las escalas son fijas (salen del circuito). La calibración se guarda en la
 * última página de la flash (1 KB en 0x0800FC00, reservada en el linker
 * script) con un CRC: al arrancar se carga de ahí, y si la página está vacía
 * o el CRC no cierra se usan los valores por defecto de este archivo.
 *
 * valor_corregido = valor_teorico * gain + offset. Con gain = 1 y offset = 0
 * queda la conversión teórica. El gain absorbe también el error de VREF: el
 * VDDA real no es exactamente 3,3 V y ese error es común a todos los canales.
 *
 * Por SCPI (ver scpi_cmds.c):
 *   CALibration:VOLTage <gain>,<offset>     y CALibration:VOLTage?
 *   CALibration:CURRent <gain>,<offset>     y CALibration:CURRent?
 *   CALibration:DAC     <gain>,<offset>     y CALibration:DAC?
 *   CALibration:TEMPerature <offset>        y CALibration:TEMPerature?
 *   CALibration:SAVE        guarda en flash (sólo con la salida apagada)
 *   CALibration:DEFault     vuelve a los valores por defecto (sin guardar)
 *   CALibration:STATe?      FLASH|DEFAULT,<0|1 cambios sin guardar>
 * Los cambios valen en el acto, pero se pierden al reiniciar si no se guardan.
 * ========================================================================= */

/* ---- Escalas del circuito ----------------------------------------------- */
#define ADC_VREF_VOLTS      3.3f
#define ADC_MAX_COUNT       4095.0f

/* LM35 (10 mV/°C) x U5A (ganancia 3, 100k + 200k) = 30 mV/°C */
#define TEMP_V_PER_C        0.030f
/* Divisor Kelvin + U5B: 10k / 100k = 0,1 (30 V -> 3 V) */
#define VOLT_DIV_GAIN       0.1f
/* Shunt 0,094 ohm (5 x 0,47 ohm, R35-R39) x restador 5,5 (110k/20k) = 0,517 V/A */
#define R_SHUNT_OHMS        0.094f
#define AMP_DIFF_GAIN       5.5f
#define CURR_V_PER_A        (R_SHUNT_OHMS * AMP_DIFF_GAIN)

/* ---- Calibración por defecto (la de la placa del grupo, §12.4) ------------ */
#define VOLT_CAL_GAIN       1.019618f   // 2026-12-10: 6 puntos 3-28 V contra UT61E+ (v0.5)
#define VOLT_CAL_OFFSET     0.039199f   // V (octubre: 1.019576 / 0.012643)
#define CURR_CAL_GAIN       0.999297f   // 2026-10-02: recta por 5 escalones
#define CURR_CAL_OFFSET     -0.003771f  // A (offset del restador)
#define TEMP_CAL_OFFSET     0.0f        // °C
/* Camino DAC -> lazo: corriente pedida contra la medida con shunt patrón */
#define DAC_CAL_GAIN        1.001645f   // 2026-10-02: 8 escalones 0,5-3 A
#define DAC_CAL_OFFSET      0.005491f   // A

/* ---- Rangos aceptados -----------------------------------------------------
 * Para que un parámetro mal tipeado no quede guardado: una calibración que
 * corrige más que esto es un error de medición, no de la placa. */
#define CAL_GAIN_MIN        0.90f
#define CAL_GAIN_MAX        1.10f
#define CAL_VOLT_OFFSET_MAX 0.5f        // ± V
#define CAL_CURR_OFFSET_MAX 0.1f        // ± A
#define CAL_TEMP_OFFSET_MAX 10.0f       // ± °C

typedef struct {
    float volt_gain, volt_offset;
    float curr_gain, curr_offset;
    float temp_offset;
    float dac_gain, dac_offset;
} calib_t;

void calib_init(void);                  // carga de flash o valores por defecto
void calib_get(calib_t *c);
bool calib_set(const calib_t *c);       // false si algo está fuera de rango
void calib_defaults(calib_t *c);
bool calib_from_flash(void);            // la que está en uso vino de la flash
bool calib_dirty(void);                 // hay cambios sin guardar

/* Graba en flash. Devuelve 0 si salió bien, -1 si la salida no está apagada,
 * < -1 si falló el borrado o el programado. */
int  calib_save(void);

#endif /* APP_CALIB_H */
