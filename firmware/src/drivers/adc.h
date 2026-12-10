#ifndef DRIVERS_ADC_H
#define DRIVERS_ADC_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/* =========================================================================
 * ADC1 DISPARADO POR TIMER, CON DMA
 *
 * TIM3 dispara (por su ISR, ver adc.c) una secuencia de 3 canales (scan)
 * cada ADC_SAMPLE_US. EOC queda trabado en 1 en este clon, pero no importa:
 * el pedido de DMA no depende de él. El DMA
 * deja las muestras en un buffer circular de dos mitades, cada una de
 * ADC_BLOCK_SETS juegos: cuando se llena una mitad, la ISR del DMA avisa a la
 * tarea con una notificación (ADC_EVT_HALF0 / ADC_EVT_HALF1) mientras el DMA
 * sigue llenando la otra. El muestreo no depende de la tarea: no hay jitter
 * de scheduler ni espera activa.
 *
 * Orden dentro de cada juego: I (canal 4), T (canal 5), V (canal 6).
 * ========================================================================= */
#define ADC_CHANNELS        3
#define ADC_IDX_CURRENT     0
#define ADC_IDX_TEMP        1
#define ADC_IDX_VOLTAGE     2

/* 2 kHz y no 1 kHz: 1 kHz divide exacto a los 25 kHz del PWM del fan, y los
 * dos timers salen del mismo reloj, así que un acople del PWM aliasearía a
 * continua y ningún promedio lo saca. A 2 kHz se pliega a 1 kHz, que es
 * múltiplo de 10 Hz, y la ventana de 100 ms lo anula igual que a la red. */
#define ADC_SAMPLE_US       500         // 2 kHz por juego
#define ADC_BLOCK_SETS      200         // 200 juegos = 100 ms por mitad

#define ADC_EVT_HALF0       (1u << 0)
#define ADC_EVT_HALF1       (1u << 1)

typedef uint16_t adc_block_t[ADC_BLOCK_SETS][ADC_CHANNELS];

void adc_init(void);

/* Arranca la adquisición continua. Las notificaciones van a `task`. */
void adc_start(TaskHandle_t task);

/* Mitad 0 o 1 del buffer. Leerla apenas llega su evento: 100 ms después el
 * DMA la vuelve a escribir. */
const adc_block_t *adc_block(int half);

/* ---- Watchdog analógico (OCP rápida) --------------------------------------
 * Comparador por hardware sobre el canal de corriente: en la conversión que
 * pasa high_counts llama a cb desde la ISR (prioridad 5) y se desarma, para
 * no repetir la interrupción cada 0,5 ms mientras dure. Se vuelve a armar con
 * adc_awd_arm(). */
void adc_awd_init(uint16_t high_counts, void (*cb)(void));
void adc_awd_arm(void);

/* Juegos de muestras perdidos porque la tarea no leyó a tiempo (las dos
 * mitades llegaron juntas). */
uint32_t adc_overruns(void);

/* Diagnóstico: TIM3->CNT, DMA CNDTR, ADC SR, ADC CR2, interrupciones del DMA.
 * CNDTR que no baja o SR en 0 = el ADC no está disparando. */
void adc_debug(uint32_t out[5]);

#endif /* DRIVERS_ADC_H */
