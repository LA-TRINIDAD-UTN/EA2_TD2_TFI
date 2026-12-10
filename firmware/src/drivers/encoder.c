#include "encoder.h"
#include "stm32f1xx.h"

void encoder_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;

    // PB6/PB7 como entrada con pull-up. El interno es redundante: la placa trae
    // 10 k a +3V3 (R22/R23), 1 k en serie (R25/R26) y 100 nF al pin (C17/C18).
    // Queda en paralelo como respaldo por si un 10 k no se pobló.
    // Subida 9 k x 100 nF = 0,9 ms, bajada 100 us: a 20 muescas/s hay 12,5 ms
    // por flanco de cuadratura, ~5x de margen.
    GPIOB->CRL &= ~(GPIO_CRL_MODE6 | GPIO_CRL_CNF6 | GPIO_CRL_MODE7 | GPIO_CRL_CNF7);
    GPIOB->CRL |= GPIO_CRL_CNF6_1 | GPIO_CRL_CNF7_1;
    GPIOB->ODR |= GPIO_ODR_ODR6 | GPIO_ODR_ODR7;

    // Modo encoder x4 (SMS = 011): cuenta en los flancos de TI1 y TI2
    TIM4->SMCR &= ~TIM_SMCR_SMS;
    TIM4->SMCR |= TIM_SMCR_SMS_1 | TIM_SMCR_SMS_0;

    // CH1/CH2 como entrada sobre TI1/TI2, con filtro digital contra rebotes
    TIM4->CCMR1 |= TIM_CCMR1_CC1S_0 | TIM_CCMR1_CC2S_0;
    TIM4->CCMR1 |= (0x3 << TIM_CCMR1_IC1F_Pos) | (0x3 << TIM_CCMR1_IC2F_Pos);

    // TI1 invertido: en la placa CH_A = PB7 y CH_B = PB6, al revés del
    // prototipo. Sin esto cuenta para el lado contrario (bring-up 2026-10-01).
    TIM4->CCER &= ~(TIM_CCER_CC1P | TIM_CCER_CC2P);
    TIM4->CCER |= TIM_CCER_CC1P;

    TIM4->ARR = 0xFFFF;
    TIM4->CNT = 0;
    TIM4->CR1 |= TIM_CR1_CEN;
}

int16_t encoder_get_detents(void) {
    static int16_t anterior = 0;
    static int16_t acumulado = 0;

    int16_t actual = (int16_t)TIM4->CNT;
    acumulado += (int16_t)(actual - anterior);
    anterior = actual;

    int16_t muescas = acumulado / ENCODER_COUNTS_PER_DETENT;
    acumulado = acumulado % ENCODER_COUNTS_PER_DETENT;
    return muescas;
}

int16_t encoder_get_raw(void) {
    return (int16_t)TIM4->CNT;
}
