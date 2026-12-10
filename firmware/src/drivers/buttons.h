#ifndef DRIVERS_BUTTONS_H
#define DRIVERS_BUTTONS_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/* Bits de los botones: los mismos para los eventos (notificación de tarea)
 * y para buttons_read(). */
#define BTN_PUSH    (1u << 0)   // PB8, pulsador del encoder (serigrafía PUSH)
#define BTN_ONOFF   (1u << 1)   // PB15
#define BTN_OPTION  (1u << 2)   // PB14 (serigrafía OPTION)

/* Entradas con pull-up y EXTI por flanco descendente. */
void     buttons_init(void);

/* Tarea a la que las ISR le mandan los eventos (xTaskNotify con eSetBits).
 * Hasta que no se llama, los flancos se descartan. */
void     buttons_attach(TaskHandle_t task);

/* Botones apretados ahora mismo (nivel, no flanco). */
uint32_t buttons_read(void);

#endif /* DRIVERS_BUTTONS_H */
