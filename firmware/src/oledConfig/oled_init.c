#include <stdint.h>
#include <stdio.h>
#include "stm32f1xx.h"
#include "systick.h"
#include "i2c.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "ssd1306_tests.h"
#include "adc_init.h"
#include "wdgConfig/wdg_init.h"
#include "fw_version.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "scpi_commands.h"
#include "encoder_init.h"
#include "dac_init.h"

extern QueueHandle_t xQueueMediciones;
extern QueueHandle_t xQueueSetPointCourrent;
extern QueueHandle_t xQueueUIState;

void oled_init(void){
    systick_init();
    i2c1_init();
    ssd1306_Init();
    ssd1306_Fill(Black);
}

static void vScreenTask(void *pvParameters){
    (void) pvParameters;
    sensores medidas = {0};

    char tension[16];
    char corriente[16];
    char temperatura[16];
    char potencia[16];
    const char* nombre_modo = "CC";
    load_mode_t modo_actual = LOAD_MODE_CC;

    // Pantalla de bienvenida: identifica QUÉ firmware quedó cargado. La versión
    // la bumpea el Makefile a mano, el hash de git y la fecha los pone solo.
    char linea_ver[24];
    ssd1306_Fill(Black);
    ssd1306_SetCursor(7, 10);
    ssd1306_WriteString("Trinity PEL", Font_11x18, White);

    snprintf(linea_ver, sizeof(linea_ver), "v%s", FW_VERSION_STR);
    ssd1306_SetCursor(7, 36);
    ssd1306_WriteString(linea_ver, Font_6x8, White);

    ssd1306_SetCursor(7, 48);
    ssd1306_WriteString(FW_BUILD_DATE, Font_6x8, White);

    if (wdg_was_watchdog_reset()) {
        ssd1306_SetCursor(86, 48);
        ssd1306_WriteString("[WDG]", Font_6x8, White);
    }
    ssd1306_UpdateScreen();

    vTaskDelay(pdMS_TO_TICKS(2500));

    ssd1306_Fill(Black);
    ssd1306_UpdateScreen();

    while(1){
        // 1. Obtener última medición del ADC sin bloquear la pantalla
        if (xQueueMediciones != NULL) {
            xQueuePeek(xQueueMediciones, &medidas, 0);
        }

        // 2. Obtener estado de la UI (encoder, cursor, setpoint, relé)
        UI_State_t ui_data = {
            .modo = modo_actual,
            .salida_activa = 0,
            .cursor = CAMPO_SETPOINT,
            .modo_edicion = 0,
            .setpoint_corriente = 0.0f,
            .setpoint_resistencia = 10.0f,
            .setpoint_potencia = 0.0f
        };

        if (xQueueUIState != NULL) {
            xQueuePeek(xQueueUIState, &ui_data, 0);
            modo_actual = ui_data.modo;
        }

        switch (modo_actual)
        {
        case LOAD_MODE_CC:
            nombre_modo = "CC";
            break;
            
        case LOAD_MODE_CR:
            nombre_modo = "CR";
            break;

        case LOAD_MODE_CP:
            nombre_modo = "CP";
            break;

        default:
            nombre_modo = "CC";
            break;
        }

        ssd1306_Fill(Black);

        // Fila 0 (Y = 0): Campo MODO y Estado ON/OFF o Protección
        char fila_modo[16];
        snprintf(fila_modo, sizeof(fila_modo), "%sMOD: %s",
                 (ui_data.cursor == CAMPO_MODO) ? ">" : " ",
                 nombre_modo);
        ssd1306_SetCursor(0, 0);
        ssd1306_WriteString(fila_modo, Font_6x8, White);

        // Estado ON/OFF / Protecciones de la salida
        ssd1306_SetCursor(80, 0);
        if (g_protection_tripped != PROT_NONE) {
            if (g_protection_tripped == PROT_OTP) {
                ssd1306_WriteString("[OTP]", Font_6x8, White);
            } else if (g_protection_tripped == PROT_SENSOR_FAULT) {
                ssd1306_WriteString("[FLT]", Font_6x8, White);
            } else if (g_protection_tripped == PROT_FAN_STALL) {
                ssd1306_WriteString("[FAN]", Font_6x8, White);
            } else if (g_protection_tripped == PROT_WDG_RESET) {
                ssd1306_WriteString("[WDG]", Font_6x8, White);
            } else if (g_protection_tripped == PROT_OVP) {
                ssd1306_WriteString("[OVP]", Font_6x8, White);
            } else if (g_protection_tripped == PROT_OCP) {
                ssd1306_WriteString("[OCP]", Font_6x8, White);
            } else if (g_protection_tripped == PROT_OPP) {
                ssd1306_WriteString("[OPP]", Font_6x8, White);
            } else {
                ssd1306_WriteString("[TRP]", Font_6x8, White);
            }
        } else {
            ssd1306_WriteString(ui_data.salida_activa ? "[ON ]" : "[OFF]", Font_6x8, White);
        }

        // Fila 1 (Y = 12): Campo SETPOINT y aviso [EDIT] si está activo
        char fila_set[16];
        if (ui_data.modo == LOAD_MODE_CC) {
            snprintf(fila_set, sizeof(fila_set), "%sSET: %.2fA",
                     (ui_data.cursor == CAMPO_SETPOINT) ? ">" : " ",
                     ui_data.setpoint_corriente);
        } else if (ui_data.modo == LOAD_MODE_CR) {
            snprintf(fila_set, sizeof(fila_set), "%sSET: %.1fR",
                     (ui_data.cursor == CAMPO_SETPOINT) ? ">" : " ",
                     ui_data.setpoint_resistencia);
        } else {
            snprintf(fila_set, sizeof(fila_set), "%sSET: %.1fW",
                     (ui_data.cursor == CAMPO_SETPOINT) ? ">" : " ",
                     ui_data.setpoint_potencia);
        }
        ssd1306_SetCursor(0, 12);
        ssd1306_WriteString(fila_set, Font_6x8, White);

        if (ui_data.modo_edicion) {
            // En edición se muestra QUÉ dígito mueve el encoder, que es lo que
            // elige BTN_DESP. Fuera de edición el encoder mueve siempre el menos
            // significativo, así que no hace falta indicador.
            uint8_t idx = (ui_data.paso_idx < PASOS_POR_MODO) ? ui_data.paso_idx : 0;
            char paso_txt[10];
            snprintf(paso_txt, sizeof(paso_txt), "[%s]",
                     ui_pasos[(int)ui_data.modo][idx].etiqueta);
            ssd1306_SetCursor(80, 12);
            ssd1306_WriteString(paso_txt, Font_6x8, White);
        } else if (g_ui_remoto) {
            // Control remoto: el panel sólo puede apagar la salida
            ssd1306_SetCursor(80, 12);
            ssd1306_WriteString("[REM]", Font_6x8, White);
        }

        // Fila 2 (Y = 28): Tensión y Corriente medidas
        snprintf(tension, sizeof(tension), "V: %.2fV", medidas.voltaje);
        ssd1306_SetCursor(0, 28);
        ssd1306_WriteString(tension, Font_6x8, White);

        snprintf(corriente, sizeof(corriente), "I: %.2fA", medidas.corriente);
        ssd1306_SetCursor(64, 28);
        ssd1306_WriteString(corriente, Font_6x8, White);

        // Fila 3 (Y = 44): Potencia calculada y Temperatura medida
        snprintf(potencia, sizeof(potencia), "P: %.1fW", medidas.voltaje * medidas.corriente);
        ssd1306_SetCursor(0, 44);
        ssd1306_WriteString(potencia, Font_6x8, White);

        snprintf(temperatura, sizeof(temperatura), "T: %.0fC", medidas.temperatura);
        ssd1306_SetCursor(64, 44);
        ssd1306_WriteString(temperatura, Font_6x8, White);

        ssd1306_UpdateScreen();

        wdg_kick(WDG_TASK_OLED);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void oled_task_init(void){
    xTaskCreate(vScreenTask, "set_oled", 256, NULL, tskIDLE_PRIORITY + 2, NULL);
}


