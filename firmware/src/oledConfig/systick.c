#include "systick.h"
#include "stm32f1xx.h"

void systick_init(void) {
    // SysTick es gestionado exclusivamente por el scheduler de FreeRTOS.
}

void delay_ms(uint32_t ms) {
    // Bucle de retardo por software (~72 MHz, ~7200 iters/ms)
    for (volatile uint32_t i = 0; i < ms * 7200; i++) {
        __NOP();
    }
}

uint32_t get_tick(void) {
    return 0;
}

