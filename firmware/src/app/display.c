#include "display.h"
#include "tasks.h"
#include "meas.h"
#include "load.h"
#include "ui.h"
#include "fmt.h"
#include "wdg.h"
#include "fw_version.h"
#include "logos.h"
#include "drivers/i2c.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"

void display_init(void) {
    i2c_init();
    ssd1306_Init();
    ssd1306_Fill(Black);
}

static void text(uint8_t x, uint8_t y, const char *s) {
    ssd1306_SetCursor(x, y);
    ssd1306_WriteString((char *)s, Font_6x8, White);
}

static void big(uint8_t x, uint8_t y, const char *s) {
    ssd1306_SetCursor(x, y);
    ssd1306_WriteString((char *)s, Font_11x18, White);
}

/* "<pre><valor><unidad>" en buf, con el valor en punto fijo */
static void value_str(char *buf, size_t size, const char *pre, float v, uint8_t dec, const char *unit) {
    buf[0] = '\0';
    fmt_cat(buf, size, pre);
    size_t n = fmt_cat(buf, size, "");
    fmt_fixed(buf + n, size - n, v, dec);
    fmt_cat(buf, size, unit);
}

/* Logo a la izquierda (56 px de alto), nombre y versión a la derecha. La
 * fecha de compilación no entra: el hash la identifica y *IDN? la informa. */
static void splash(void) {
#if SPLASH_LOGO == LOGO_TRINIDAD
    const logo_t *logo = &logo_trinidad;
#else
    const logo_t *logo = &logo_utn;
#endif
    char linea[16] = "v";
    fmt_cat(linea, sizeof(linea), FW_VERSION);

    ssd1306_Fill(Black);
    ssd1306_DrawBitmap((uint8_t)((60 - logo->w) / 2), 4, logo->data, logo->w, logo->h, White);
    big(62, 2, "CEP");
    text(62, 24, "La");
    text(62, 33, "Trinidad");
    text(62, 46, linea);
    text(62, 55, FW_GIT);
    if (wdg_was_watchdog_reset()) {
        text(92, 46, "[WDG]");
    }
    ssd1306_UpdateScreen();
}

/* =========================================================================
 * PANEL (128 x 64)
 *
 *   y 0   >CC >1.50A        REM [ON ]     modo, consigna, estado (6x8)
 *   y 12  12.26V      18.37W              V e I grandes (11x18), a la
 *   y 33  1.495A      26.8C               derecha P y T (7x10) y la
 *                     LIMITADO / ->1.23A  corriente pedida en CR/CP o el
 *                                         aviso en CC (6x8)
 *   y 56  línea de ayuda                  protección, edición o remoto
 *
 * En edición el dígito que mueve el encoder va en video inverso.
 * ========================================================================= */
#define COL_DER     74

static const uint8_t    sp_dec[LOAD_MODE_COUNT]  = { 2, 1, 1 };
static const char *const sp_unit[LOAD_MODE_COUNT] = { "A", "R", "W" };

static void mid(uint8_t x, uint8_t y, const char *s) {
    ssd1306_SetCursor(x, y);
    ssd1306_WriteString((char *)s, Font_7x10, White);
}


/* Exponente decimal del paso: 0,01 -> -2, 1 -> 0, 10 -> 1 */
static int step_exp(float paso) {
    int k = 0;
    while (paso >= 9.99f) { paso /= 10.0f; k++; }
    while (paso < 0.999f) { paso *= 10.0f; k--; }
    return k;
}

/* Consigna en (x, 0). Si resaltar, invierte el dígito del paso 10^k: si la
 * parte entera no llega a ese dígito se completa con ceros ("05.0R"), así se
 * ve dónde va a caer el encoder. */
static void draw_setpoint(uint8_t x, float valor, uint8_t dec, const char *unit,
                          bool resaltar, int k) {
    char num[12];
    fmt_fixed(num, sizeof(num), valor, dec);

    int p = 0;                          // dígitos enteros = posición del punto
    while (num[p] != '\0' && num[p] != '.') p++;

    char buf[16] = "";
    int ceros = (resaltar && k >= 0 && p < k + 1) ? (k + 1 - p) : 0;
    for (int i = 0; i < ceros; i++) fmt_cat(buf, sizeof(buf), "0");
    fmt_cat(buf, sizeof(buf), num);
    fmt_cat(buf, sizeof(buf), unit);
    p += ceros;
    text(x, 0, buf);

    if (resaltar) {
        int idx = (k >= 0) ? (p - 1 - k) : (p - k);    // salta el punto
        uint8_t cx = (uint8_t)(x + idx * 6);
        ssd1306_InvertRectangle(cx, 0, cx + 5, 7);
    }
}

/* Promedio lento sólo para la pantalla, para que el último dígito no baile.
 * Un salto grande (cambio de consigna, encendido) pasa directo. */
static float smooth(float prev, float x, float salto) {
    float d = x - prev;
    if (d > salto || d < -salto) return x;
    return prev + 0.4f * d;
}

static void draw(const load_status_t *st, const ui_view_t *v, const meas_t *m) {
    static float v_disp = 0.0f, i_disp = 0.0f;
    v_disp = smooth(v_disp, m->voltage, 0.1f + 0.01f * m->voltage);
    i_disp = smooth(i_disp, m->current, 0.02f + 0.01f * m->current);
    float i_mostrar = i_disp < 0.0f ? 0.0f : i_disp;   // -0,000 A no informa nada

    // En edición se muestra la copia que se está editando, no lo aplicado
    const load_config_t *cfg = v->editing ? &v->edit : &st->cfg;
    load_mode_t modo = cfg->mode < LOAD_MODE_COUNT ? cfg->mode : LOAD_MODE_CC;
    char buf[24];

    ssd1306_Fill(Black);

    // --- Fila superior: modo, consigna, estado ---
    text(0, 0, v->cursor == UI_FIELD_MODE ? ">" : " ");
    text(6, 0, load_mode_name(modo));
    if (v->editing && v->cursor == UI_FIELD_MODE) {
        ssd1306_InvertRectangle(6, 0, 17, 7);
    }
    text(24, 0, v->cursor == UI_FIELD_SETPOINT ? ">" : " ");
    bool edit_sp = v->editing && v->cursor == UI_FIELD_SETPOINT;
    draw_setpoint(30, cfg->setpoint[modo], sp_dec[modo], sp_unit[modo], edit_sp,
                  step_exp(ui_steps[modo][v->step_idx % UI_STEPS].step));

    if (st->prot != PROT_NONE) {
        buf[0] = '\0';
        fmt_cat(buf, sizeof(buf), "[");
        fmt_cat(buf, sizeof(buf), prot_tag(st->prot));
        fmt_cat(buf, sizeof(buf), "]");
        text(98, 0, buf);
        ssd1306_InvertRectangle(98, 0, 127, 7);
    } else {
        text(98, 0, st->output_on ? "[ON ]" : "[OFF]");
    }
    ssd1306_Line(0, 9, 127, 9, White);

    // --- V e I grandes ---
    value_str(buf, sizeof(buf), "", m->voltage < 0.0f ? 0.0f : v_disp, 2, "V");
    big(0, 12, buf);
    value_str(buf, sizeof(buf), "", i_mostrar, 3, "A");
    big(0, 33, buf);

    // --- Columna derecha ---
    value_str(buf, sizeof(buf), "", v_disp * i_mostrar, 2, "W");
    mid(COL_DER, 13, buf);
    value_str(buf, sizeof(buf), "", m->temperature, 1, "C");
    mid(COL_DER, 25, buf);

    if (st->output_on && st->prot == PROT_NONE) {
        if (load_is_limited()) {
            // No llega a lo pedido: el DUT no entrega esa corriente
            text(COL_DER, 37, "LIMITADO");
            ssd1306_InvertRectangle(COL_DER - 1, 36, COL_DER + 48, 44);
        }
        if (cfg->mode != LOAD_MODE_CC || load_is_limited()) {
            // En CR y CP, la corriente que resulta de la ley del modo. Limitado,
            // la referencia acotada por el anti-windup.
            value_str(buf, sizeof(buf), "->", load_current_command(), 2, "A");
            text(COL_DER, 47, buf);
        }
    }

    // --- Línea de ayuda ---
    if (st->prot != PROT_NONE && !v->remote) {
        text(0, 56, "ON/OFF 2s: reconocer");
        if (v->clear_progress > 0) {
            ssd1306_InvertRectangle(0, 56, (uint8_t)(v->clear_progress * 127 / 100), 63);
        }
    } else if (v->remote) {
        text(0, 56, "REM  OPTION 2s: local");
    } else if (v->editing) {
        text(0, 56, "PUSH ok OPTION digito");
    }

    ssd1306_UpdateScreen();
}

void display_task(void *arg) {
    (void)arg;

    splash();
    vTaskDelay(pdMS_TO_TICKS(DISPLAY_SPLASH_MS));

    meas_t m = {0};
    while (1) {
        load_status_t st;
        ui_view_t v;
        meas_get(&m, 0);
        load_get_status(&st);
        ui_get_view(&v);

        draw(&st, &v, &m);

        wdg_kick(TASK_DISP);
        vTaskDelay(pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
    }
}
