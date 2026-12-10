#ifndef DRIVERS_FAN_H
#define DRIVERS_FAN_H

#include <stdint.h>

/* Ventilador de 4 hilos (AMD Wraith Stealth).
 *   PWM:  PA8 / TIM1_CH1, open-drain, 25 kHz (el fan tiene pull-up propio a 5 V
 *         y PA8 es tolerante a 5 V).
 *   Tach: PA2 / TIM2_CH3, captura a 100 kHz, 2 pulsos por vuelta. */
#define FAN_PWM_FREQ_HZ     25000
#define FAN_TIMER_ARR       2879        // 72 MHz / 25 kHz - 1

void     fan_init(uint8_t duty_pct);
void     fan_set_duty(uint8_t duty_pct);    // 0 a 100 %
uint8_t  fan_get_duty(void);
uint16_t fan_get_rpm(void);                 // 0 si no hubo pulsos en 600 ms

#endif /* DRIVERS_FAN_H */
