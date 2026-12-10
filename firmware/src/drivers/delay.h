#ifndef DRIVERS_DELAY_H
#define DRIVERS_DELAY_H

#include <stdint.h>
#include "stm32f1xx.h"

/* Espera activa, sólo para la inicialización antes del scheduler (el driver
 * del OLED la usa al arrancar). Con FreeRTOS corriendo, usar vTaskDelay.
 * No está calibrada: da al menos el tiempo pedido a 72 MHz, no exacto. */
static inline void delay_ms(uint32_t ms) {
    for (volatile uint32_t i = 0; i < ms * 7200; i++) {
        __NOP();
    }
}

#endif /* DRIVERS_DELAY_H */
