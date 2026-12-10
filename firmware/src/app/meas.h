#ifndef APP_MEAS_H
#define APP_MEAS_H

#include <stdint.h>
#include <stdbool.h>
#include "FreeRTOS.h"

/* =========================================================================
 * MEDICIONES (tarea MEAS)
 *
 * Cada 100 ms publica la última medición: tensión en bornes, corriente y
 * temperatura del disipador, más las cuentas crudas para calibrar.
 *
 * ---- Sobremuestreo -------------------------------------------------------
 * No se toma una muestra cada 100 ms: se toman ADC_BLOCK_SETS (200) repartidas
 * uniformemente en esos 100 ms y se promedian. Dos razones:
 *
 * 1. Anti-aliasing. Con una muestra cada 100 ms, fN = 5 Hz, y los filtros
 *    analógicos están en 1,6 kHz (I) y 160 Hz (V): todo lo que haya entre 5 Hz
 *    y esas frecuencias se pliega sobre la lectura. El caso típico es el
 *    ripple de 100/120 Hz de un DUT rectificado, que aliasea a casi continua.
 * 2. Un promedio rectangular de EXACTAMENTE 100 ms tiene ceros en todos los
 *    múltiplos de 10 Hz (50, 60, 100, 120 Hz): la red y sus armónicas se
 *    cancelan, como el NPLC de un multímetro de banco. Por eso la ventana
 *    tiene que ser 100 ms y el muestreo uniforme: 100 muestras en ráfaga no
 *    sirven para esto.
 *
 * fs = 2 kHz > 2 x 120 Hz, así que el ripple de red entra sin aliasear y el
 * promedio lo anula. El muestreo lo hace el hardware (TIM3 -> ADC -> DMA, ver
 * drivers/adc.h), así que es uniforme de verdad y la tarea sólo suma 600
 * valores cada 100 ms.
 *
 * fs no es 1 kHz a propósito: ver ADC_SAMPLE_US en drivers/adc.h (§4.5).
 *
 * ---- Filtro de temperatura -----------------------------------------------
 * IIR y[n] = y[n-1](1 - a) + x[n] a sobre la muestra ya promediada, Ts = 100 ms.
 * a = 0,50 -> tau ~ 145 ms (95 % en ~0,45 s). Con 0,20 tardaba 1,3 s, lento
 * para seguir al disipador (bring-up 2026-10-01).
 * ========================================================================= */
#define MEAS_TEMP_IIR_ALPHA     0.50f

typedef struct {
    float    voltage;       // V en bornes (sensado Kelvin)
    float    current;       // A
    float    temperature;   // °C del disipador, filtrada
    uint16_t raw_voltage;   // cuentas promediadas, canal 6
    uint16_t raw_current;   // canal 4
    uint16_t raw_temp;      // canal 5
} meas_t;

void meas_init(void);
void meas_task(void *arg);

/* Copia la última medición. Espera hasta `wait` ticks si todavía no hay
 * ninguna; devuelve false si no llegó (deja *m sin tocar). */
bool meas_get(meas_t *m, TickType_t wait);

#endif /* APP_MEAS_H */
