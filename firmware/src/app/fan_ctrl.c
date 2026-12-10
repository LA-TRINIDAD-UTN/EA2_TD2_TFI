#include "fan_ctrl.h"
#include "tasks.h"
#include "meas.h"
#include "load.h"
#include "wdg.h"
#include "drivers/fan.h"

static volatile bool s_stalled = false;

void fan_ctrl_init(void) {
    fan_init(FAN_DUTY_MIN);
}

bool fan_ctrl_is_stalled(void) {
    return s_stalled;
}

static float duty_for(const meas_t *m) {
    float t = m->temperature;
    float duty;

    if (t < FAN_TEMP_MIN_C) {
        duty = FAN_DUTY_MIN;
    } else if (t >= FAN_TEMP_MAX_C) {
        duty = FAN_DUTY_MAX;
    } else {
        duty = FAN_DUTY_MIN + (t - FAN_TEMP_MIN_C) / (FAN_TEMP_MAX_C - FAN_TEMP_MIN_C)
                              * (float)(FAN_DUTY_MAX - FAN_DUTY_MIN);
    }

    float p = m->voltage * m->current;
    if (p > FAN_FF_MIN_W) {
        duty += (p / LOAD_P_MAX_W) * FAN_FF_MAX_EXTRA;
    }

    if (duty < FAN_DUTY_MIN) duty = FAN_DUTY_MIN;
    if (duty > FAN_DUTY_MAX) duty = FAN_DUTY_MAX;
    return duty;
}

void fan_ctrl_task(void *arg) {
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    meas_t m = {0};
    float duty = FAN_DUTY_MIN;
    uint32_t ciclos_trabado = 0;

    while (1) {
        meas_get(&m, 0);

        duty = 0.90f * duty + 0.10f * duty_for(&m);
        fan_set_duty((uint8_t)(duty + 0.5f));

        if (fan_get_duty() >= FAN_DUTY_MIN && fan_get_rpm() < FAN_STALL_RPM) {
            if (++ciclos_trabado >= FAN_STALL_CICLOS) {
                s_stalled = true;
            }
        } else {
            ciclos_trabado = 0;
            s_stalled = false;
        }

        wdg_kick(TASK_FAN);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(100));
    }
}
