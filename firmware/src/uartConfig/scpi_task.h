#ifndef SCPI_TASK_H
#define SCPI_TASK_H

#include "FreeRTOS.h"
#include "queue.h"

#define RX_QUEUE_SIZE 128

/* Cola compartida con el ISR de USART1 */
extern QueueHandle_t xRxQueue;

/* Inicializa la cola y crea la tarea de FreeRTOS */
void scpi_task_init(void);

#endif /* SCPI_TASK_H */

