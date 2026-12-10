#ifndef DRIVERS_ENCODER_H
#define DRIVERS_ENCODER_H

#include <stdint.h>

/* Cuentas del timer por muesca. En x4 un EC11 "de 4 cuentas" da 4, pero hay
 * variantes que dan 2: con el divisor equivocado las muescas sueltas no llegan
 * al umbral y se pierden pasos. Medir con DIAGnostic:ENCoder? girando 10
 * muescas y poner el valor real. */
#define ENCODER_COUNTS_PER_DETENT   4

/* TIM4 en modo encoder x4: PB6 = TIM4_CH1 (CH_B), PB7 = TIM4_CH2 (CH_A). */
void    encoder_init(void);

/* Muescas giradas desde la llamada anterior (con signo). Guarda el residuo,
 * así un movimiento parcial no se pierde. La llama una sola tarea. */
int16_t encoder_get_detents(void);

/* Cuenta cruda del timer, para DIAGnostic:ENCoder? */
int16_t encoder_get_raw(void);

#endif /* DRIVERS_ENCODER_H */
