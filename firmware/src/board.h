#ifndef BOARD_H
#define BOARD_H

/* =========================================================================
 * MAPA DE PINES DE LA PLACA (pcb-v1-jlc)
 *
 *   PA2   FAN_TACH     TIM2_CH3, captura         drivers/fan.c
 *   PA4   I_SENSE      ADC1 canal 4              drivers/adc.c, app/meas.c
 *   PA5   T_SENSE      ADC1 canal 5
 *   PA6   V_SENSE      ADC1 canal 6
 *   PA8   FAN_PWM      TIM1_CH1, open-drain      drivers/fan.c
 *   PA9   UART_TX      USART1                    drivers/uart.c
 *   PA10  UART_RX      USART1
 *   PB6   ENC_B        TIM4_CH1, modo encoder    drivers/encoder.c
 *   PB7   ENC_A        TIM4_CH2
 *   PB8   BTN_OK       EXTI8 (pulsador del encoder)   drivers/buttons.c
 *   PB10  I2C_SCL      I2C2 (OLED 0x3C, MCP4725 0x60) drivers/i2c.c
 *   PB11  I2C_SDA      I2C2
 *   PB12  RELAY_EN     salida push-pull, 1 = relé cerrado
 *   PB14  BTN_DESP     EXTI14
 *   PB15  BTN_ONOFF    EXTI15
 * ========================================================================= */

#include "stm32f1xx.h"

/* Canales del ADC */
#define ADC_CH_CURRENT      4
#define ADC_CH_TEMP         5
#define ADC_CH_VOLTAGE      6

/* -------------------------------------------------------------------------
 * Relé de salida (PB12)
 *
 * El único que lo maneja en funcionamiento normal es app/load.c, que es el
 * que sabe hacer el corte en frío. board_relay_force_open() es para los
 * caminos de emergencia (HardFault, desborde de stack), que lo abren en
 * caliente porque no hay nada mejor que hacer.
 * ------------------------------------------------------------------------- */
void board_relay_init(void);

static inline void board_relay_set(int closed) {
    if (closed) {
        GPIOB->BSRR = GPIO_BSRR_BS12;
    } else {
        GPIOB->BRR = GPIO_BRR_BR12;
    }
}

static inline int board_relay_is_closed(void) {
    return (GPIOB->ODR & GPIO_ODR_ODR12) != 0;
}

static inline void board_relay_force_open(void) {
    GPIOB->BRR = GPIO_BRR_BR12;
}

#endif /* BOARD_H */
