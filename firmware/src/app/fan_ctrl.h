#ifndef APP_FAN_CTRL_H
#define APP_FAN_CTRL_H

#include <stdbool.h>

/* =========================================================================
 * CONTROL DEL VENTILADOR (tarea FAN, 100 ms)
 *
 * Duty según la temperatura del disipador (§5):
 *   T < 40 °C -> 30 %,  40..60 °C -> rampa lineal a 100 %,  T >= 60 °C -> 100 %
 * más un adelanto por potencia (hasta +20 % a 60 W) para que el fan suba antes
 * de que el calor llegue al LM35. Un IIR suaviza el duty para que no zumbe.
 *
 * Traba: con el duty en el mínimo o más y menos de 300 RPM durante 2 s, se
 * considera trabado. A 30 % el Wraith ya gira bien por encima de 300 RPM, así
 * que un fan muerto se detecta en el arranque. Quien decide cortar es LOAD
 * (PROT_FAN_STALL), sólo si además hay algo que disipar.
 * ========================================================================= */
#define FAN_DUTY_MIN            30
#define FAN_DUTY_MAX            100
#define FAN_TEMP_MIN_C          40.0f
#define FAN_TEMP_MAX_C          60.0f
#define FAN_FF_MIN_W            5.0f    // debajo de esto no hay adelanto
#define FAN_FF_MAX_EXTRA        20.0f   // % extra a LOAD_P_MAX_W
#define FAN_STALL_RPM           300
#define FAN_STALL_CICLOS        20      // 20 x 100 ms = 2 s

void fan_ctrl_init(void);
void fan_ctrl_task(void *arg);
bool fan_ctrl_is_stalled(void);

#endif /* APP_FAN_CTRL_H */
