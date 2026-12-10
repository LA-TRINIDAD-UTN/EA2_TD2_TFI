#ifndef APP_UI_H
#define APP_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "load.h"

/* =========================================================================
 * PANEL FRONTAL (tarea UI, 30 ms): encoder + PUSH, OPTION y ON/OFF
 *
 * Navegación: OPTION mueve el cursor entre MODO y SETPOINT. Con el cursor en
 * SETPOINT el encoder mueve el dígito menos significativo y se aplica en el
 * acto.
 *
 * Edición (PUSH): se trabaja sobre una copia de la configuración. OPTION elige
 * qué dígito mueve el encoder, con el cursor en MODO el encoder cambia de
 * modo. PUSH confirma y recién ahí se manda a LOAD, para no pedirle a la carga
 * un salto de 1 A de golpe ni cambiar la ley de control en caliente.
 * Sin actividad durante UI_EDIT_TIMEOUT_MS se CANCELA: un timeout que aplicara
 * lo que quedó a medio tipear mandaría una consigna que nadie confirmó.
 *
 * Protecciones: con una disparada, ON/OFF sólo apaga. Mantenerlo
 * UI_PROT_CLEAR_HOLD_MS la reconoce (como OUTPut:PROTection:CLEar), sin
 * encender la salida. Si la causa sigue (sigue caliente, sigue el corto),
 * LOAD la vuelve a disparar en el ciclo siguiente. En remoto no: la
 * protección la reconoce la PC.
 *
 * Remoto (SYSTem:REMote): el encoder, OPTION y PUSH se ignoran y ON/OFF sólo
 * apaga. Mantener OPTION UI_LOCAL_HOLD_MS vuelve a local, como la tecla LOCAL de
 * un instrumento, por si la PC se colgó sin mandar SYSTem:LOCal.
 * ========================================================================= */
#define UI_PERIOD_MS        30
#define UI_DEBOUNCE_MS      250
#define UI_EDIT_TIMEOUT_MS  15000
#define UI_LOCAL_HOLD_MS    2000
#define UI_PROT_CLEAR_HOLD_MS 2000

/* Pasos del encoder por modo. Índice 0 = dígito menos significativo. */
#define UI_STEPS            3
typedef struct {
    float       step;
    const char *label;
} ui_step_t;
extern const ui_step_t ui_steps[LOAD_MODE_COUNT][UI_STEPS];

typedef enum {
    UI_FIELD_MODE = 0,
    UI_FIELD_SETPOINT
} ui_field_t;

/* Lo que necesita la pantalla para dibujar el panel */
typedef struct {
    ui_field_t    cursor;
    bool          editing;
    uint8_t       step_idx;     // dígito que mueve el encoder en edición
    load_config_t edit;         // copia en edición (válida si editing)
    bool          remote;
    uint8_t       clear_progress;   // 0-100: ON/OFF mantenido con una protección
} ui_view_t;

void ui_init(void);
void ui_task(void *arg);
void ui_get_view(ui_view_t *v);

void ui_set_remote(bool remote);
bool ui_is_remote(void);
void ui_cancel_edit(void);      // lo usa *RST

#endif /* APP_UI_H */
