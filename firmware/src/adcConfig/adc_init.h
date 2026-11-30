#ifndef ADC_INIT_H
#define ADC_INIT_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"

extern QueueHandle_t xQueueMediciones;

/* Constantes de conversión analógica (§4 y §5 del integrador) */
#define ADC_VREF_VOLTS          3.3f
#define ADC_MAX_COUNT           4095.0f

// LM35: 10 mV/°C, OpAmp U5A ganancia = 3 (100k + 200k) -> 30 mV/°C
#define TEMP_V_PER_C            0.030f

// Divisor Kelvin de tensión: U5B atenúa 10k / 100k -> ganancia 0.1 (30V -> 3V)
#define VOLT_DIV_GAIN           0.1f

// Sensado de corriente: shunt 0.094 ohm * ganancia restador 5.5 -> 0.517 V/A
#define CURR_V_PER_A            0.517f

/* ---- Sobremuestreo y promediado (§12.5) ----------------------------------
 * La tarea reporta cada 100 ms, pero no toma una muestra instantánea: toma
 * ADC_OVERSAMPLE muestras repartidas uniformemente a lo largo de esos 100 ms
 * y promedia. Dos razones:
 *
 * 1. Anti-aliasing. Con una sola muestra cada 100 ms, fN = 5 Hz y los filtros
 *    analógicos están en 1,6 kHz (I) y 160 Hz (V), así que todo lo que pase
 *    entre 5 Hz y esas frecuencias se pliega sobre la lectura. El caso típico
 *    es el ripple de 100/120 Hz de un DUT rectificado, que aliasea a casi
 *    continua y hace vagar el número.
 * 2. El promedio de ventana rectangular de EXACTAMENTE 100 ms tiene ceros en
 *    todos los múltiplos de 10 Hz, o sea en 50, 60, 100 y 120 Hz: la red y sus
 *    armónicas se cancelan. Es el mismo truco que el NPLC de un multímetro de
 *    banco. Por eso la ventana tiene que ser 100 ms y el muestreo uniforme:
 *    100 muestras en ráfaga no sirven para esto.
 *
 * fs = 1 kHz > 2 x 120 Hz, así que el ripple de red entra sin aliasear y el
 * promedio lo anula. Cuesta 63 us de los 1000 us de cada tick (~6 % de CPU);
 * la evolución limpia es disparar el ADC por timer con DMA.
 *
 * El tiempo de muestreo se queda en 239,5 ciclos porque sobra tiempo. Los tres
 * canales vienen de fuentes de baja impedancia (R7 = 1 k en corriente, salidas
 * de U5 en tensión y temperatura), así que también andarían con 71,5 ciclos.
 *
 * Ojo: 1 kHz es submúltiplo exacto de los 25 kHz del PWM del fan y los dos salen
 * del mismo reloj. Un acople del PWM al cable del LM35 aliasearía a continua
 * coherente, que el promedio no cancela (nota §4.5). */
#define ADC_OVERSAMPLE          100     // muestras por ventana de 100 ms
#define ADC_SAMPLE_PERIOD_MS    1       // 1 kHz

/* ---- Filtro IIR de temperatura -------------------------------------------
 * y[n] = y[n-1]*(1-alpha) + x[n]*alpha, con Ts = 100 ms.
 * Va encadenado DESPUES del promediado, sobre la muestra ya promediada.
 * alpha = 0,50 -> tau ~ 145 ms (95 % en ~0,45 s).
 * Estaba en 0,20: tau ~ 450 ms y 1,3 s de respuesta, demasiado lento para
 * seguir al disipador (bring-up del 2026-10-01). Sigue promediando lo
 * suficiente para que el corte por temperatura de §8.2 no reaccione a ruido. */
#define TEMP_IIR_ALPHA          0.50f

/* ---- Calibración a 2 puntos (§12.2 punto 5, valores en §12.4) -------------
 * valor_corregido = valor_teorico * GAIN + OFFSET.
 * Con GAIN = 1 y OFFSET = 0 queda la conversión teórica.
 * El GAIN absorbe también el error de ADC_VREF_VOLTS: el VDDA real del módulo
 * no es exactamente 3,3 V, y ese error es común a los tres canales. */
#define VOLT_CAL_GAIN           1.019576f   // medido 2026-10-01: 3,00 y 28,00 V
#define VOLT_CAL_OFFSET         0.012643f   // V
#define CURR_CAL_GAIN           0.999297f   // 2026-10-02: recta por 5 escalones
#define CURR_CAL_OFFSET         -0.003771f  // A (offset del restador)
#define TEMP_CAL_OFFSET         0.0f    // °C

void adc_init(void);
void adc_task_init(void);

typedef struct 
{
    float voltaje;             // Tensión en bornes (V)
    float corriente;           // Corriente medida (A)
    float temperatura;         // Temperatura disipador (°C)
    uint16_t raw_voltaje;      // Valor crudo ADC (PA6, canal 6)
    uint16_t raw_corriente;    // Valor crudo ADC (PA4, canal 4)
    uint16_t raw_temperatura;  // Valor crudo ADC (PA5, canal 5)
} sensores;

#endif /* ADC_INIT_H */

