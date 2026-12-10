#include "buttons.h"
#include "stm32f1xx.h"

static volatile TaskHandle_t s_listener = NULL;

void buttons_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;

    // PB8, PB14 y PB15 como entrada con pull-up. Igual que el encoder: la placa
    // trae 10 k a +3V3 (R24/R28/R30) + 1 k en serie + 100 nF, y el pull-up
    // interno queda en paralelo como respaldo.
    GPIOB->CRH &= ~(GPIO_CRH_MODE8  | GPIO_CRH_CNF8  |
                    GPIO_CRH_MODE14 | GPIO_CRH_CNF14 |
                    GPIO_CRH_MODE15 | GPIO_CRH_CNF15);
    GPIOB->CRH |= GPIO_CRH_CNF8_1 | GPIO_CRH_CNF14_1 | GPIO_CRH_CNF15_1;
    GPIOB->ODR |= GPIO_ODR_ODR8 | GPIO_ODR_ODR14 | GPIO_ODR_ODR15;

    // EXTI8 -> PB (EXTICR3), EXTI14/15 -> PB (EXTICR4)
    AFIO->EXTICR[2] &= ~AFIO_EXTICR3_EXTI8;
    AFIO->EXTICR[2] |=  AFIO_EXTICR3_EXTI8_PB;
    AFIO->EXTICR[3] &= ~(AFIO_EXTICR4_EXTI14 | AFIO_EXTICR4_EXTI15);
    AFIO->EXTICR[3] |=  (AFIO_EXTICR4_EXTI14_PB | AFIO_EXTICR4_EXTI15_PB);

    // Flanco descendente (el botón cierra a GND)
    EXTI->IMR  |=  EXTI_IMR_MR8  | EXTI_IMR_MR14  | EXTI_IMR_MR15;
    EXTI->FTSR |=  EXTI_FTSR_TR8 | EXTI_FTSR_TR14 | EXTI_FTSR_TR15;
    EXTI->RTSR &= ~(EXTI_RTSR_TR8 | EXTI_RTSR_TR14 | EXTI_RTSR_TR15);
    EXTI->PR    =  EXTI_PR_PR8 | EXTI_PR_PR14 | EXTI_PR_PR15;

    // Prioridad 5: la más alta que puede llamar a la API FromISR
    NVIC_SetPriority(EXTI9_5_IRQn, 5);   NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_SetPriority(EXTI15_10_IRQn, 5); NVIC_EnableIRQ(EXTI15_10_IRQn);
}

void buttons_attach(TaskHandle_t task) {
    s_listener = task;
}

uint32_t buttons_read(void) {
    uint32_t idr = GPIOB->IDR;
    uint32_t b = 0;
    if (!(idr & GPIO_IDR_IDR8))  b |= BTN_PUSH;
    if (!(idr & GPIO_IDR_IDR14)) b |= BTN_OPTION;
    if (!(idr & GPIO_IDR_IDR15)) b |= BTN_ONOFF;
    return b;
}

static void notify_from_isr(uint32_t ev) {
    BaseType_t woken = pdFALSE;
    TaskHandle_t t = s_listener;
    if (ev && t != NULL) {
        xTaskNotifyFromISR(t, ev, eSetBits, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

void EXTI9_5_IRQHandler(void) {
    uint32_t ev = 0;
    if (EXTI->PR & EXTI_PR_PR8) {
        EXTI->PR = EXTI_PR_PR8;
        ev |= BTN_PUSH;
    }
    notify_from_isr(ev);
}

void EXTI15_10_IRQHandler(void) {
    uint32_t ev = 0;
    if (EXTI->PR & EXTI_PR_PR14) {
        EXTI->PR = EXTI_PR_PR14;
        ev |= BTN_OPTION;
    }
    if (EXTI->PR & EXTI_PR_PR15) {
        EXTI->PR = EXTI_PR_PR15;
        ev |= BTN_ONOFF;
    }
    notify_from_isr(ev);
}
