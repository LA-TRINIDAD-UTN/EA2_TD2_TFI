#include "uart.h"
#include "stm32f1xx.h"
#include "task.h"

#define UART_BAUD       115200
#define TX_QUEUE_LEN    128

static QueueHandle_t s_rx_queue = NULL;
static QueueHandle_t s_tx_queue = NULL;
static StaticQueue_t s_tx_queue_buf;
static uint8_t       s_tx_storage[TX_QUEUE_LEN];

void uart_init(QueueHandle_t rx_queue) {
    s_rx_queue = rx_queue;
    if (s_tx_queue == NULL) {
        s_tx_queue = xQueueCreateStatic(TX_QUEUE_LEN, sizeof(char), s_tx_storage, &s_tx_queue_buf);
    }

    RCC->APB2ENR |= RCC_APB2ENR_USART1EN | RCC_APB2ENR_IOPAEN;

    // PA9 (TX): función alternativa push-pull, 50 MHz
    GPIOA->CRH &= ~(GPIO_CRH_MODE9 | GPIO_CRH_CNF9);
    GPIOA->CRH |= GPIO_CRH_MODE9 | GPIO_CRH_CNF9_1;

    // PA10 (RX): entrada con pull-up
    GPIOA->CRH &= ~(GPIO_CRH_MODE10 | GPIO_CRH_CNF10);
    GPIOA->CRH |= GPIO_CRH_CNF10_1;
    GPIOA->ODR |= GPIO_ODR_ODR10;

    USART1->BRR = SystemCoreClock / UART_BAUD;      // APB2 = 72 MHz
    USART1->CR1 |= USART_CR1_TE | USART_CR1_RE | USART_CR1_UE | USART_CR1_RXNEIE;

    NVIC_SetPriority(USART1_IRQn, 5);
    NVIC_EnableIRQ(USART1_IRQn);
}

void uart_write(const char *data, size_t len) {
    if (s_tx_queue == NULL || data == NULL) {
        return;
    }
    for (size_t i = 0; i < len; i++) {
        xQueueSend(s_tx_queue, &data[i], portMAX_DELAY);
        // Una vez por byte: si la cola se llenó, la ISR pudo apagar TXEIE
        // mientras esta tarea esperaba lugar.
        taskENTER_CRITICAL();
        USART1->CR1 |= USART_CR1_TXEIE;
        taskEXIT_CRITICAL();
    }
}

static volatile TickType_t s_last_rx = 0;

TickType_t uart_last_rx_tick(void) { return s_last_rx; }

void USART1_IRQHandler(void) {
    BaseType_t woken = pdFALSE;

    if (USART1->SR & USART_SR_RXNE) {
        char c = (char)(USART1->DR & 0xFF);
        s_last_rx = xTaskGetTickCountFromISR();
        if (s_rx_queue != NULL) {
            xQueueSendFromISR(s_rx_queue, &c, &woken);
        }
    }

    if ((USART1->SR & USART_SR_TXE) && (USART1->CR1 & USART_CR1_TXEIE)) {
        char c;
        if (xQueueReceiveFromISR(s_tx_queue, &c, &woken) == pdPASS) {
            USART1->DR = (uint8_t)c;
        } else {
            USART1->CR1 &= ~USART_CR1_TXEIE;
        }
    }

    portYIELD_FROM_ISR(woken);
}
