#ifndef INIT_BOTONES_H
#define INIT_BOTONES_H

#include <stdint.h>
#include "stm32f1xx.h"

/* Banderas de evento de los botones */
extern volatile uint8_t flag_btn_encoder;
extern volatile uint8_t flag_btn_togle;
extern volatile uint8_t flag_btn_desp;

/**
 * @brief Inicializa los pines GPIO y las interrupciones externas (EXTI) para los botones.
 *        - PA4: BTN_ENCODER (Switch encoder) -> EXTI4
 *        - PB0: BTN_TOGLE   (ON/OFF)         -> EXTI0
 *        - PB1: BTN_DESP    (Desplazamiento) -> EXTI1
 */
void init_botones(void);

#endif /* INIT_BOTONES_H */
