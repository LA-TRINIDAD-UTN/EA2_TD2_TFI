#ifndef DRIVERS_UART_H
#define DRIVERS_UART_H

#include <stddef.h>
#include "FreeRTOS.h"
#include "queue.h"

/* USART1 en PA9 (TX) / PA10 (RX), 115200 8N1, por interrupción.
 * Cada byte recibido se manda a rx_queue (cola de char) desde la ISR. */
void uart_init(QueueHandle_t rx_queue);

/* Encola los bytes para transmitir. Bloquea si la cola de TX está llena. */
void uart_write(const char *data, size_t len);

/* Tick del último byte recibido (para responder por el canal que habló) */
TickType_t uart_last_rx_tick(void);

#endif /* DRIVERS_UART_H */
