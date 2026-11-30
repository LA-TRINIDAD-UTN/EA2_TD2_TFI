#ifndef INIT_UART_H
#define INIT_UART_H

#include "FreeRTOS.h"
#include "queue.h"

extern QueueHandle_t xTxQueue;

void usart1_init(void);
void initUart(void);
void UART_TxInit(void);
void usart1_send_char(char c);
void usart1_send_string(const char *str);

#endif /* INIT_UART_H */


