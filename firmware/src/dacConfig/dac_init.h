#ifndef DAC_INIT_H
#define DAC_INIT_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

/* Dirección I2C del MCP4725 (7-bit 0x60 -> 8-bit de escritura 0xC0) */
#define MCP4725_ADDR_DEFAULT    0xC0
#define MCP4725_ADDR_ALT        0xC2

/* Constantes eléctricas de diseño (§2 y §4.2 de la documentación) */
#define DAC_VREF_VOLTS          3.3f    // Tensión de referencia (VDD = 3.3V)
#define R_SHUNT_OHMS            0.094f  // 5x 0.47 ohm en paralelo (R35-R39)
#define AMP_DIFF_GAIN           5.5f    // Ganancia del restador OPA2170 (110k/20k)
#define V_PER_AMP               (R_SHUNT_OHMS * AMP_DIFF_GAIN) // 0.517 V/A
#define I_MAX_AMPERES           5.0f    // Límite de corriente del instrumento
#define P_MAX_WATTS             60.0f   // Límite de potencia del instrumento (§8.3)
#define DAC_MAX_CODE            4095    // 12 bits (2^12 - 1)

/* Calibración de la consigna (§12.2 punto 5): corrige el camino DAC -> lazo.
 * Se ajusta en la etapa 4, comparando la corriente pedida contra la medida con
 * pinza/shunt patrón. Con GAIN = 1 y OFFSET = 0 queda el cálculo teórico. */
#define DAC_CAL_GAIN            1.001645f   // 2026-10-02: ajuste global, 8 escalones 0,5-3 A
#define DAC_CAL_OFFSET          0.005491f   // A

/* ---- Corte por sobretemperatura (§8.2) -----------------------------------*/
#define OTP_TRIP_C              80.0f

/* ---- OVP / OCP / OPP (§8.2) -----------------------------------------------
 * Se comparan contra la MEDICIÓN, no contra la consigna: el recorte a 5 A / 60 W
 * de §8.3 sólo limita lo que se le pide al lazo, y no ve un MOSFET en corto, un
 * lazo roto ni un DUT por encima de 30 V. El único actuador que sirve en esos
 * casos es el relé.
 *
 * Sin antirrebote propio: cada medición ya es el promedio de una ventana de
 * 100 ms (adc_init.h), así que el sobrepico de µs del lazo no la mueve. Contar
 * ciclos de esta tarea no serviría: corre cada 20 ms y lee cinco veces la
 * misma muestra.
 *
 * Los umbrales absolutos quedan apenas arriba de la spec para no disparar por
 * la exactitud de la medición (±0,25 % en V, ±0,6 % en I). Fondos de escala
 * del ADC: ~33 V y ~6,4 A, así que los dos umbrales son medibles. */
#define OVP_TRIP_V              31.0f   // spec 30 V
#define OCP_TRIP_A              5.3f    // spec 5 A
#define OPP_TRIP_W              65.0f   // spec 60 W

/* OCP relativa: la corriente medida no sigue a la consigna (lazo roto, MOSFET
 * en corto con la consigna baja). Se compara contra el MÁXIMO de lo mandado al
 * DAC en los últimos OCP_HIST_CICLOS ciclos, porque la medición llega con hasta
 * ~200 ms de atraso (ventana de 100 ms + edad de la muestra): contra la
 * consigna instantánea, una rampa hacia abajo dispararía en falso. El piso
 * absoluto evita que salte por ruido con consignas chicas (15 % de 0,1 A son
 * 15 mA, menos de 10 cuentas del ADC). */
#define OCP_REL_MARGIN          0.15f   // +15 % sobre la consigna
#define OCP_REL_FLOOR_A         0.05f   // + 50 mA fijos
#define OCP_HIST_CICLOS         15      // 15 x 20 ms = 300 ms

/* Prototipos de funciones de bajo nivel */
void dac_init(void);
int dac_set_raw(uint16_t code);
int dac_set_voltage(float volts);
int dac_set_current(float amperes);

/* Protecciones de hardware y temperatura (§8.2) */
typedef enum {
    PROT_NONE = 0,
    PROT_OTP,
    PROT_OCP,
    PROT_OPP,
    PROT_OVP,
    PROT_SENSOR_FAULT,
    PROT_FAN_STALL,     // ventilador trabado con la carga disipando (§8.2)
    PROT_WDG_RESET      // el arranque viene de un reset del watchdog
} ProtectionTrip_t;

extern volatile ProtectionTrip_t g_protection_tripped;
void dac_protection_clear(void);

/* Tarea y ciclo de vida de FreeRTOS */
void dac_task_init(void);
void vTaskDAC(void *pvParameters);

#endif /* DAC_INIT_H */
