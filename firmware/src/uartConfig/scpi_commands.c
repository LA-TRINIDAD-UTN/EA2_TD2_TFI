#include "scpi_commands.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "stm32f1xx.h"
#include "adc_init.h"
#include "initUart.h"
#include "encoder_init.h"
#include "dac_init.h"
#include "wdgConfig/wdg_init.h"
#include <stdio.h>
#include <string.h>

extern QueueHandle_t xQueueMediciones;
extern QueueHandle_t xQueueUIState;

const scpi_choice_def_t load_mode_choices[] = {
    {"CC", LOAD_MODE_CC},
    {"CR", LOAD_MODE_CR},
    {"CP", LOAD_MODE_CP},
    SCPI_CHOICE_LIST_END
};

void control_queue_init(void) {
    // xQueueUIState se inicializa en ui_task_init()
}

/* =========================================================================
 * SUBSISTEMA OUTPut
 * ========================================================================= */

static scpi_result_t SCPI_OutputState(scpi_t * context)
{
    scpi_bool_t state;
    if (!SCPI_ParamBool(context, &state, TRUE)) {
        return SCPI_RES_ERR;
    }

    if (state && g_protection_tripped != PROT_NONE) {
        SCPI_ErrorPush(context, SCPI_ERROR_EXECUTION_ERROR);
        return SCPI_RES_ERR;
    }

    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        if (state) {
            ui.salida_activa = 1;
            GPIOB->BSRR = GPIO_BSRR_BS12; // Relé cerrado (PB12)
            xQueueOverwrite(xQueueUIState, &ui);
        } else {
            // Bloque B.1: Corte en frío (consigna a 0 -> delay 50 ms -> abrir relé)
            ui.salida_activa = 0;
            xQueueOverwrite(xQueueUIState, &ui);
            vTaskDelay(pdMS_TO_TICKS(50));
            GPIOB->BRR = GPIO_BRR_BR12; // Relé abierto (PB12)
        }
    }
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_OutputStateQ(scpi_t * context)
{
    UI_State_t ui = {0};
    if (xQueueUIState != NULL) {
        xQueuePeek(xQueueUIState, &ui, 0);
    }
    SCPI_ResultBool(context, ui.salida_activa ? TRUE : FALSE);
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_OutputProtectionTrippedQ(scpi_t * context)
{
    const char *str = "NONE";
    switch (g_protection_tripped) {
        case PROT_OTP:          str = "OTP"; break;
        case PROT_OCP:          str = "OCP"; break;
        case PROT_OPP:          str = "OPP"; break;
        case PROT_OVP:          str = "OVP"; break;
        case PROT_SENSOR_FAULT: str = "SENSOR_FAULT"; break;
        case PROT_FAN_STALL:    str = "FAN_STALL"; break;
        case PROT_WDG_RESET:    str = "WDG_RESET"; break;
        default:                str = "NONE"; break;
    }
    SCPI_ResultMnemonic(context, str);
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_OutputProtectionClear(scpi_t * context)
{
    (void)context;
    dac_protection_clear();
    return SCPI_RES_OK;
}

/* =========================================================================
 * SUBSISTEMA SOURce
 * ========================================================================= */

static scpi_result_t SCPI_SourceFunction(scpi_t * context)
{
    int32_t mode;
    if (!SCPI_ParamChoice(context, load_mode_choices, &mode, TRUE)) {
        return SCPI_RES_ERR;
    }

    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        ui.modo = (load_mode_t)mode;
        xQueueOverwrite(xQueueUIState, &ui);
    }

    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourceFunctionQ(scpi_t * context)
{
    load_mode_t current_mode = LOAD_MODE_CC;
    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        current_mode = ui.modo;
    }
    const char *str = "CC";
    if (current_mode == LOAD_MODE_CR) str = "CR";
    else if (current_mode == LOAD_MODE_CP) str = "CP";

    SCPI_ResultMnemonic(context, str);
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourceCurrentLevel(scpi_t * context)
{
    float current;
    if (!SCPI_ParamFloat(context, &current, TRUE)) {
        return SCPI_RES_ERR;
    }

    if (current < 0.0f) current = 0.0f;
    if (current > 5.0f) current = 5.0f;

    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        ui.setpoint_corriente = current;
        xQueueOverwrite(xQueueUIState, &ui);
    }
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourceCurrentLevelQ(scpi_t * context)
{
    float current = 0.0f;
    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        current = ui.setpoint_corriente;
    }
    SCPI_ResultFloat(context, current);
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourceResistanceLevel(scpi_t * context)
{
    float res;
    if (!SCPI_ParamFloat(context, &res, TRUE)) {
        return SCPI_RES_ERR;
    }

    if (res < 1.0f) res = 1.0f;
    if (res > 1000.0f) res = 1000.0f;

    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        ui.setpoint_resistencia = res;
        xQueueOverwrite(xQueueUIState, &ui);
    }
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourceResistanceLevelQ(scpi_t * context)
{
    float res = 10.0f;
    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        res = ui.setpoint_resistencia;
    }
    SCPI_ResultFloat(context, res);
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourcePowerLevel(scpi_t * context)
{
    float pwr;
    if (!SCPI_ParamFloat(context, &pwr, TRUE)) {
        return SCPI_RES_ERR;
    }

    if (pwr < 0.0f) pwr = 0.0f;
    if (pwr > 60.0f) pwr = 60.0f;

    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        ui.setpoint_potencia = pwr;
        xQueueOverwrite(xQueueUIState, &ui);
    }
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SourcePowerLevelQ(scpi_t * context)
{
    float pwr = 0.0f;
    UI_State_t ui;
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        pwr = ui.setpoint_potencia;
    }
    SCPI_ResultFloat(context, pwr);
    return SCPI_RES_OK;
}

/* =========================================================================
 * SUBSISTEMA MEASure
 * ========================================================================= */

static scpi_result_t SCPI_MeasureVoltageQ(scpi_t * context)
{
    sensores medida;

    if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medida, pdMS_TO_TICKS(50)) == pdPASS) {
        SCPI_ResultFloat(context, (float)medida.voltaje);
    } else {
        SCPI_ResultFloat(context, 0.0f);
    }

    return SCPI_RES_OK;
}

static scpi_result_t SCPI_MeasureCurrentQ(scpi_t * context)
{
        sensores medida;

    if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medida, pdMS_TO_TICKS(50)) == pdPASS) {
        SCPI_ResultFloat(context, (float)medida.corriente);
    } else {
        SCPI_ResultFloat(context, 0.0f);
    }
    // Maneja "MEASure:CURRent?" -> lectura del ADC de corriente
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_MeasurePowerQ(scpi_t * context)
{
        sensores medida;

    if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medida, pdMS_TO_TICKS(50)) == pdPASS) {
        SCPI_ResultFloat(context, (float)((medida.voltaje)*(medida.corriente)));
    } else {
        SCPI_ResultFloat(context, 0.0f);
    }
    // Maneja "MEASure:POWer?" -> devuelve potencia calculada (V * I)
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_MeasureTemperatureQ(scpi_t * context)
{
        sensores medida;

    if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medida, pdMS_TO_TICKS(50)) == pdPASS) {
        SCPI_ResultFloat(context, (float)medida.temperatura);
    } else {
        SCPI_ResultFloat(context, 0.0f);
    }
    // Maneja "MEASure:TEMPerature?" -> lectura del ADC de temperatura (LM35)
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_MeasureAllQ(scpi_t * context)
{
    sensores medida;
   
    if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medida, pdMS_TO_TICKS(50)) == pdPASS) {

         float potencia = medida.corriente*medida.voltaje;

        SCPI_ResultFloat(context, (float)medida.voltaje);
        SCPI_ResultFloat(context, (float)medida.corriente);
        SCPI_ResultFloat(context, potencia);
        SCPI_ResultFloat(context, (float)medida.temperatura);


    }
    // Maneja "MEASure:ALL?" -> devuelve "V, I, P, T" en una sola cadena
    return SCPI_RES_OK;
}

/* =========================================================================
 * DIAGnostic:ENCoder? -> cuenta cruda de TIM4
 *
 * Para medir cuántas cuentas da una muesca del encoder: se lee, se giran 10
 * muescas contándolas, se vuelve a leer y se divide la diferencia por 10. Ese
 * número va en ENCODER_COUNTS_PER_DETENT; si no coincide, las muescas sueltas
 * no llegan al umbral del divisor y se pierden pasos.
 * ========================================================================= */
static scpi_result_t SCPI_DiagEncoderQ(scpi_t * context)
{
    SCPI_ResultInt32(context, (int32_t)Encoder_GetRawCount());
    return SCPI_RES_OK;
}

/* =========================================================================
 * DIAGnostic:CRASh? -> causa del último reset del watchdog (ver wdg_init.h)
 *
 *   NONE                                         arranque limpio o power-on
 *   STALL,<tareas atrasadas>,<corriendo>,PC,LR,uptime_ms
 *   HARDFAULT,<tarea>,PC,LR,CFSR,HFSR,BFAR,uptime_ms
 *   STACK_OVF,<tarea>,uptime_ms
 *
 * El PC/LR se traduce con arm-none-eabi-addr2line -f -e build/app.elf <PC>,
 * con el .elf del firmware que estaba grabado cuando se colgó.
 * ========================================================================= */
static scpi_result_t SCPI_DiagCrashQ(scpi_t * context)
{
    const wdg_crash_log_t *c = wdg_last_crash();
    char buf[112];

    if (c == NULL) {
        SCPI_ResultCharacters(context, "NONE", 4);
        return SCPI_RES_OK;
    }

    switch (c->cause) {
    case WDG_CRASH_STALL: {
        char tareas[32] = "";
        for (wdg_task_id_t i = 0; i < WDG_TASK_COUNT; i++) {
            if (c->stale_mask & (1UL << i)) {
                if (tareas[0] != '\0') {
                    strncat(tareas, "|", sizeof(tareas) - strlen(tareas) - 1);
                }
                strncat(tareas, wdg_task_name(i), sizeof(tareas) - strlen(tareas) - 1);
            }
        }
        snprintf(buf, sizeof(buf), "STALL,%s,%s,0x%08lX,0x%08lX,%lu",
                 tareas, c->task, (unsigned long)c->pc, (unsigned long)c->lr,
                 (unsigned long)c->uptime_ms);
        break;
    }
    case WDG_CRASH_HARDFAULT:
        snprintf(buf, sizeof(buf), "HARDFAULT,%s,0x%08lX,0x%08lX,0x%08lX,0x%08lX,0x%08lX,%lu",
                 c->task, (unsigned long)c->pc, (unsigned long)c->lr,
                 (unsigned long)c->cfsr, (unsigned long)c->hfsr,
                 (unsigned long)c->bfar, (unsigned long)c->uptime_ms);
        break;
    case WDG_CRASH_STACK_OVF:
        snprintf(buf, sizeof(buf), "STACK_OVF,%s,%lu", c->task, (unsigned long)c->uptime_ms);
        break;
    default:
        snprintf(buf, sizeof(buf), "UNKNOWN,%lu", (unsigned long)c->cause);
        break;
    }

    SCPI_ResultCharacters(context, buf, strlen(buf));
    return SCPI_RES_OK;
}

/* =========================================================================
 * DIAGnostic:RAW? -> cuentas crudas del ADC: I, V, T
 *
 * Para calibrar. Devuelve el promedio de la ventana de 100 ms en cuentas, antes
 * de escalar: así se ve el ruido real y no hay doble redondeo por pasar por las
 * constantes teóricas. Repetir la consulta varias veces da la dispersión.
 * ========================================================================= */
static scpi_result_t SCPI_DiagRawQ(scpi_t * context)
{
    sensores medida;

    if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medida, pdMS_TO_TICKS(50)) == pdPASS) {
        SCPI_ResultUInt32(context, (uint32_t)medida.raw_corriente);
        SCPI_ResultUInt32(context, (uint32_t)medida.raw_voltaje);
        SCPI_ResultUInt32(context, (uint32_t)medida.raw_temperatura);
    }
    return SCPI_RES_OK;
}

/* =========================================================================
 * SUBSISTEMA SYSTem
 * ========================================================================= */

static scpi_result_t SCPI_SystemLocal(scpi_t * context)
{
    // SYSTem:LOCal -> el panel vuelve a controlar modo y consignas
    (void)context;
    g_ui_remoto = 0;
    return SCPI_RES_OK;
}

static scpi_result_t SCPI_SystemRemote(scpi_t * context)
{
    // SYSTem:REMote -> el panel queda bloqueado salvo ON/OFF, que sólo apaga
    (void)context;
    g_ui_remoto = 1;
    return SCPI_RES_OK;
}

const scpi_command_t scpi_commands[] = {
    /* §7.1 Comandos Comunes (IEEE 488.2) */
    { .pattern = "*IDN?",                  .callback = SCPI_CoreIdnQ },
    { .pattern = "*RST",                   .callback = SCPI_CoreRst },
    { .pattern = "*CLS",                   .callback = SCPI_CoreCls },

    /* §7.2 Subsistema OUTPut */
    { .pattern = "OUTPut:STATe",           .callback = SCPI_OutputState },
    { .pattern = "OUTPut:STATe?",          .callback = SCPI_OutputStateQ },
    { .pattern = "OUTPut:PROTection:TRIPped?", .callback = SCPI_OutputProtectionTrippedQ },
    { .pattern = "OUTPut:PROTection:CLEar",    .callback = SCPI_OutputProtectionClear },

    /* §7.3 Subsistema SOURce */
    { .pattern = "SOURce:FUNCtion",        .callback = SCPI_SourceFunction },
    { .pattern = "SOURce:FUNCtion?",       .callback = SCPI_SourceFunctionQ },
    { .pattern = "SOURce:CURRent:LEVel",   .callback = SCPI_SourceCurrentLevel },
    { .pattern = "SOURce:CURRent:LEVel?",  .callback = SCPI_SourceCurrentLevelQ },
    { .pattern = "SOURce:RESistance:LEVel",  .callback = SCPI_SourceResistanceLevel },
    { .pattern = "SOURce:RESistance:LEVel?", .callback = SCPI_SourceResistanceLevelQ },
    { .pattern = "SOURce:POWer:LEVel",       .callback = SCPI_SourcePowerLevel },
    { .pattern = "SOURce:POWer:LEVel?",      .callback = SCPI_SourcePowerLevelQ },

    /* §7.4 Subsistema MEASure */
    { .pattern = "MEASure:VOLTage?",       .callback = SCPI_MeasureVoltageQ },
    { .pattern = "MEASure:CURRent?",       .callback = SCPI_MeasureCurrentQ },
    { .pattern = "MEASure:POWer?",         .callback = SCPI_MeasurePowerQ },
    { .pattern = "MEASure:TEMPerature?",   .callback = SCPI_MeasureTemperatureQ },
    { .pattern = "MEASure:ALL?",           .callback = SCPI_MeasureAllQ },

    /* §7.5 Subsistema SYSTem */
    { .pattern = "SYSTem:ERRor?",          .callback = SCPI_SystemErrorNextQ },
    { .pattern = "SYSTem:LOCal",           .callback = SCPI_SystemLocal },
    { .pattern = "SYSTem:REMote",          .callback = SCPI_SystemRemote },

    /* Diagnóstico: cuentas crudas del ADC, para calibración (§12.4.2) */
    { .pattern = "DIAGnostic:RAW?",        .callback = SCPI_DiagRawQ },
    { .pattern = "DIAGnostic:ENCoder?",    .callback = SCPI_DiagEncoderQ },
    { .pattern = "DIAGnostic:CRASh?",      .callback = SCPI_DiagCrashQ },

    SCPI_CMD_LIST_END  /* Marca obligatoria de fin de tabla ({NULL, NULL}) */
};
