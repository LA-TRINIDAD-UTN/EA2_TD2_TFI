#include "board.h"

void board_relay_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;

    // Primero el nivel y después el modo, para que el pin no pase por alto
    GPIOB->BRR  = GPIO_BRR_BR12;
    GPIOB->CRH &= ~(GPIO_CRH_MODE12 | GPIO_CRH_CNF12);
    GPIOB->CRH |= GPIO_CRH_MODE12_1;    // salida push-pull, 2 MHz
}
