#ifndef DRIVERS_USB_CDC_H
#define DRIVERS_USB_CDC_H

#include <stddef.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* =========================================================================
 * SCPI POR EL MICRO-USB DE LA BLUE PILL (TinyUSB, clase CDC-ACM)
 *
 * Lo que llega por USB va a la misma cola que la UART, así que el parser SCPI
 * no se entera de por dónde vino. Las respuestas salen sólo por el canal del
 * que llegó el último byte (ver scpi_write en app/scpi_server.c): el
 * conversor USB-TTL sigue andando como respaldo. Usar los dos a la vez no
 * está soportado: los bytes de dos comandos simultáneos se mezclarían.
 *
 * Sin DTR (nadie con el puerto abierto) no se escribe nada, y al abrirse se
 * descarta lo que hubiera quedado en la FIFO de salida. Si no, al abrir el
 * puerto la PC recibía respuestas viejas y, con el eco que trae la tty de
 * Linux por defecto, se las devolvía como comandos: un bucle de -101 que
 * llenaba la cola de errores.
 *
 * Hardware: PA11 = D-, PA12 = D+. Pull-up de D+ de 1,5 kΩ (R10 con 1,8 kΩ en
 * paralelo). El LDO de la Blue Pill va sacado: el 3V3 lo da la placa.
 *
 * En Linux aparece como /dev/ttyACMx, en Windows 10+ como COMx sin driver.
 * ========================================================================= */

#define USB_TASK_TIMEOUT_MS  20     // espera máxima de tud_task_ext sin eventos
#define USB_TX_TIMEOUT_MS    50     // cuánto espera usb_cdc_write si la PC no lee

/* Antes del scheduler: sólo guarda la cola. El hardware lo arranca la tarea. */
void usb_cdc_init(QueueHandle_t rx_queue);
void usb_task(void *arg);

/* Llamadas desde la tarea SCPI. No bloquean más de USB_TX_TIMEOUT_MS: si la
 * PC tiene el puerto abierto pero no lee, la respuesta se descarta. */
void usb_cdc_write(const char *data, size_t len);
void usb_cdc_flush(void);

TickType_t usb_cdc_last_rx_tick(void);

#endif /* DRIVERS_USB_CDC_H */
