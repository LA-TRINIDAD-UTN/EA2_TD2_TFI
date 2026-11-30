#ifndef FAN_INIT_H
#define FAN_INIT_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/* =========================================================================
 * PARÁMETROS DEL VENTILADOR AMD WRAITH STEALTH (4 PINES PWM)
 * ========================================================================= */
#define FAN_PWM_FREQ_HZ         25000   // Frecuencia estándar PWM (25 kHz)
#define FAN_TIMER_ARR           2879    // 72 MHz / 25 kHz - 1 = 2879

#define FAN_DUTY_MIN            30      // Duty mínimo 30% para no clavar el motor
#define FAN_DUTY_MAX            100     // Duty máximo 100%

#define FAN_TEMP_MIN            40.0f   // Por debajo de 40 °C -> duty mínimo (30%)
#define FAN_TEMP_MAX            70.0f   // Por encima de 70 °C -> duty máximo (100%)
#define FAN_TEMP_HYST           2.0f    // Histéresis térmica (2 °C)
#define FAN_TRIP_TEMP           80.0f   // Umbral de corte térmico por software (§4.5)

/* Prototipos de funciones de bajo nivel */
void fan_init(void);
void fan_set_duty(uint8_t duty_pct);
uint8_t fan_get_duty(void);
uint16_t fan_get_rpm(void);
uint8_t fan_is_stalled(void);

/* Tarea y ciclo de vida de FreeRTOS */
void fan_task_init(void);
void vTaskFan(void *pvParameters);

#endif /* FAN_INIT_H */
