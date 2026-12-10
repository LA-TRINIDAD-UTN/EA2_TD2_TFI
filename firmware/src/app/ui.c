#include "ui.h"
#include "tasks.h"
#include "wdg.h"
#include "drivers/buttons.h"
#include "drivers/encoder.h"

const ui_step_t ui_steps[LOAD_MODE_COUNT][UI_STEPS] = {
    [LOAD_MODE_CC] = { {0.01f, "0.01A"}, {0.1f, "0.1A"}, {1.0f,  "1A"}  },
    [LOAD_MODE_CR] = { {0.1f,  "0.1R"},  {1.0f, "1R"},   {10.0f, "10R"} },
    [LOAD_MODE_CP] = { {0.1f,  "0.1W"},  {1.0f, "1W"},   {10.0f, "10W"} },
};

static ui_view_t     s_view;            // copia publicada para la pantalla
static volatile bool s_remote = false;
static volatile bool s_cancel_req = false;

void ui_init(void) {
    encoder_init();
    buttons_init();
}

void ui_get_view(ui_view_t *v) {
    taskENTER_CRITICAL();
    *v = s_view;
    taskEXIT_CRITICAL();
}

void ui_set_remote(bool remote) { s_remote = remote; }
bool ui_is_remote(void)         { return s_remote; }
void ui_cancel_edit(void)       { s_cancel_req = true; }

/* Flanco de apretar: por notificación de la EXTI o por nivel contra la pasada
 * anterior (por si la EXTI se perdió). Después, bloqueo de UI_DEBOUNCE_MS. */
static bool pressed_edge(uint32_t btn, uint32_t ev, uint32_t now_b, uint32_t prev_b,
                         TickType_t ahora, TickType_t *t_last) {
    if (!((ev & btn) || ((now_b & btn) && !(prev_b & btn)))) {
        return false;
    }
    if (!(now_b & btn) || (ahora - *t_last) < pdMS_TO_TICKS(UI_DEBOUNCE_MS)) {
        return false;
    }
    *t_last = ahora;
    return true;
}

void ui_task(void *arg) {
    (void)arg;
    buttons_attach(xTaskGetCurrentTaskHandle());

    ui_view_t v = {
        .cursor = UI_FIELD_SETPOINT,
        .editing = false,
        .step_idx = 0,
    };
    load_get_config(&v.edit);

    uint32_t prev = 0;
    TickType_t t_push = 0, t_option = 0, t_onoff = 0;
    TickType_t t_desp_down = 0;
    TickType_t t_onoff_down = 0;
    bool clear_hecho = false;       // un solo reset por pulsación
    TickType_t t_actividad = 0;

    while (1) {
        TickType_t ahora = xTaskGetTickCount();
        bool remote = s_remote;

        // En remoto, o si lo pidió *RST, una edición en curso se descarta
        if ((remote || s_cancel_req) && v.editing) {
            v.editing = false;
            v.step_idx = 0;
        }
        s_cancel_req = false;

        uint32_t ev = 0;
        xTaskNotifyWait(0, 0xFFFFFFFF, &ev, 0);
        uint32_t now_b = buttons_read();

        // --- ON/OFF ---
        if (pressed_edge(BTN_ONOFF, ev, now_b, prev, ahora, &t_onoff)) {
            bool on = load_output_requested();
            if (load_protection() != PROT_NONE) {
                load_set_output(false);
            } else if (remote && !on) {
                // En remoto el panel sólo apaga: encender es de la PC
            } else {
                load_set_output(!on);
            }
            if (v.editing) t_actividad = ahora;
        }

        // Reconocer una protección manteniendo ON/OFF
        if ((now_b & BTN_ONOFF) && !(prev & BTN_ONOFF)) {
            t_onoff_down = ahora;
            clear_hecho = false;
        }
        v.clear_progress = 0;
        if (!remote && !clear_hecho && (now_b & BTN_ONOFF) && load_protection() != PROT_NONE) {
            TickType_t mantenido = ahora - t_onoff_down;
            if (mantenido >= pdMS_TO_TICKS(UI_PROT_CLEAR_HOLD_MS)) {
                load_set_output(false);
                load_protection_clear();
                clear_hecho = true;
            } else {
                v.clear_progress = (uint8_t)(mantenido * 100 / pdMS_TO_TICKS(UI_PROT_CLEAR_HOLD_MS));
            }
        }

        // --- OPTION ---
        if (!remote && pressed_edge(BTN_OPTION, ev, now_b, prev, ahora, &t_option)) {
            if (v.editing) {
                v.step_idx = (uint8_t)((v.step_idx + 1) % UI_STEPS);
                t_actividad = ahora;
            } else {
                v.cursor = (v.cursor == UI_FIELD_MODE) ? UI_FIELD_SETPOINT : UI_FIELD_MODE;
            }
        }
        // Remoto -> local manteniendo OPTION
        if ((now_b & BTN_OPTION) && !(prev & BTN_OPTION)) {
            t_desp_down = ahora;
        }
        if (remote && (now_b & BTN_OPTION) &&
            (ahora - t_desp_down) >= pdMS_TO_TICKS(UI_LOCAL_HOLD_MS)) {
            s_remote = false;
            remote = false;
        }

        // --- PUSH ---
        if (!remote && pressed_edge(BTN_PUSH, ev, now_b, prev, ahora, &t_push)) {
            if (v.editing) {
                load_set_config(&v.edit);       // confirmar
                v.editing = false;
            } else {
                load_get_config(&v.edit);       // entrar a edición sobre una copia
                v.editing = true;
                v.step_idx = 0;
                t_actividad = ahora;
            }
        }
        prev = now_b;

        // --- Encoder ---
        // Se lee siempre, también en remoto, para no acumular muescas hasta
        // volver a local.
        int16_t clicks = encoder_get_detents();
        if (remote) clicks = 0;

        if (clicks != 0) {
            if (v.editing) {
                t_actividad = ahora;
            }

            if (v.editing && v.cursor == UI_FIELD_MODE) {
                int m = ((int)v.edit.mode + clicks) % LOAD_MODE_COUNT;
                if (m < 0) m += LOAD_MODE_COUNT;
                v.edit.mode = (load_mode_t)m;
                // Sin salto: la consigna sugerida es la que coincide con lo que
                // está pasando (o la segura). Se puede retocar antes del PUSH.
                v.edit.setpoint[m] = load_matched_setpoint((load_mode_t)m);
                v.step_idx = 0;     // el dígito elegido no aplica al modo nuevo
            } else if (v.cursor == UI_FIELD_SETPOINT) {
                if (v.editing) {
                    load_mode_t m = v.edit.mode;
                    float paso = ui_steps[m][v.step_idx % UI_STEPS].step;
                    v.edit.setpoint[m] = load_clamp(m, v.edit.setpoint[m] + clicks * paso);
                } else {
                    // Navegación: dígito menos significativo, en el acto
                    load_config_t c;
                    load_get_config(&c);
                    float paso = ui_steps[c.mode][0].step;
                    load_set_setpoint(c.mode, c.setpoint[c.mode] + clicks * paso);
                }
            }
        }

        // --- Timeout de edición: cancela ---
        if (v.editing && (ahora - t_actividad) >= pdMS_TO_TICKS(UI_EDIT_TIMEOUT_MS)) {
            v.editing = false;
            v.step_idx = 0;
        }

        v.remote = remote;
        taskENTER_CRITICAL();
        s_view = v;
        taskEXIT_CRITICAL();

        wdg_kick(TASK_UI);
        vTaskDelay(pdMS_TO_TICKS(UI_PERIOD_MS));
    }
}
