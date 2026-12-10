#include "fan.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"

static volatile uint16_t   s_last_capture = 0;
static volatile uint16_t   s_rpm = 0;
static volatile TickType_t s_last_pulse_tick = 0;
static uint8_t             s_duty = 0;

void fan_init(uint8_t duty_pct) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_TIM1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;

    // PA8: función alternativa open-drain, 50 MHz (MODE = 11, CNF = 11)
    GPIOA->CRH &= ~(GPIO_CRH_MODE8 | GPIO_CRH_CNF8);
    GPIOA->CRH |=  (GPIO_CRH_MODE8 | GPIO_CRH_CNF8);

    // TIM1: PWM modo 1 con preload, 72 MHz / 2880 = 25 kHz
    TIM1->PSC = 0;
    TIM1->ARR = FAN_TIMER_ARR;
    TIM1->CCMR1 &= ~TIM_CCMR1_OC1M;
    TIM1->CCMR1 |= TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1PE;
    TIM1->CCER |= TIM_CCER_CC1E;
    fan_set_duty(duty_pct);
    TIM1->BDTR |= TIM_BDTR_MOE;     // timer avanzado: sin MOE no sale nada
    TIM1->CR1 |= TIM_CR1_ARPE | TIM_CR1_CEN;

    // PA2: entrada con pull-up (salida colector abierto del tacómetro)
    GPIOA->CRL &= ~(GPIO_CRL_MODE2 | GPIO_CRL_CNF2);
    GPIOA->CRL |= GPIO_CRL_CNF2_1;
    GPIOA->ODR |= GPIO_ODR_ODR2;

    // TIM2_CH3 en captura por flanco ascendente, 100 kHz (10 us), filtro de 8 ciclos
    TIM2->PSC = 719;
    TIM2->ARR = 0xFFFF;
    TIM2->CCMR2 &= ~(TIM_CCMR2_CC3S | TIM_CCMR2_IC3F);
    TIM2->CCMR2 |= TIM_CCMR2_CC3S_0 | TIM_CCMR2_IC3F_0 | TIM_CCMR2_IC3F_1;
    TIM2->CCER &= ~TIM_CCER_CC3P;
    TIM2->CCER |= TIM_CCER_CC3E;
    TIM2->DIER |= TIM_DIER_CC3IE;

    NVIC_SetPriority(TIM2_IRQn, 6);
    NVIC_EnableIRQ(TIM2_IRQn);
    TIM2->CR1 |= TIM_CR1_CEN;
}

void TIM2_IRQHandler(void) {
    if (TIM2->SR & TIM_SR_CC3IF) {
        TIM2->SR &= ~TIM_SR_CC3IF;

        uint16_t captura = (uint16_t)TIM2->CCR3;
        uint16_t delta = (uint16_t)(captura - s_last_capture);
        s_last_capture = captura;

        // Menos de 150 cuentas (1,5 ms, > 20 000 RPM) es rebote o ruido.
        // RPM = 60 x 100 kHz / (delta x 2 pulsos) = 3 000 000 / delta
        if (delta > 150) {
            s_rpm = (uint16_t)(3000000UL / delta);
            s_last_pulse_tick = xTaskGetTickCountFromISR();
        }
    }
}

void fan_set_duty(uint8_t duty_pct) {
    if (duty_pct > 100) {
        duty_pct = 100;
    }
    s_duty = duty_pct;
    TIM1->CCR1 = ((uint32_t)duty_pct * FAN_TIMER_ARR) / 100;
}

uint8_t fan_get_duty(void) {
    return s_duty;
}

uint16_t fan_get_rpm(void) {
    if ((xTaskGetTickCount() - s_last_pulse_tick) > pdMS_TO_TICKS(600)) {
        s_rpm = 0;
    }
    return s_rpm;
}
