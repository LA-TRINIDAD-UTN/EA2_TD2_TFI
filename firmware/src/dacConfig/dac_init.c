#include "dac_init.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "oledConfig/i2c.h"
#include "adcConfig/adc_init.h"
#include "encoderConfig/encoder_init.h"
#include "uartConfig/scpi_commands.h"
#include "fanConfig/fan_init.h"
#include "wdgConfig/wdg_init.h"

/* Colas externas del sistema */
extern QueueHandle_t xQueueSetPointCourrent;
extern QueueHandle_t xQueueUIState;
extern QueueHandle_t xQueueMediciones;

/* =========================================================================
 * INICIALIZACIÓN DEL DAC MCP4725
 * ========================================================================= */
void dac_init(void) {
    // Asegurar que el bus I2C2 (PB10/PB11) esté inicializado
    i2c1_init();

    // Establecer salida en 0 V / 0 A por seguridad en el arranque
    dac_set_current(0.0f);
}

/* =========================================================================
 * ESCRITURA EN EL MCP4725 (Fast Mode Write)
 * Envía 2 bytes de datos con bits de configuración C2=0, C1=0, PD1=0, PD0=0
 * ========================================================================= */
int dac_set_raw(uint16_t code) {
    if (code > DAC_MAX_CODE) {
        code = DAC_MAX_CODE;
    }

    // Byte 1: C2=0, C1=0, PD1=0, PD0=0, D11..D8
    uint8_t upper = (uint8_t)((code >> 8) & 0x0F);

    // Byte 2: D7..D0
    uint8_t lower = (uint8_t)(code & 0xFF);

    return i2c1_write(MCP4725_ADDR_DEFAULT, upper, &lower, 1);
}

/* =========================================================================
 * CONVERSIÓN DE TENSIÓN A CÓDIGO DAC (0.0 V a 3.3 V)
 * ========================================================================= */
int dac_set_voltage(float volts) {
    if (volts < 0.0f) volts = 0.0f;
    if (volts > DAC_VREF_VOLTS) volts = DAC_VREF_VOLTS;

    uint16_t code = (uint16_t)((volts / DAC_VREF_VOLTS) * (float)DAC_MAX_CODE + 0.5f);
    return dac_set_raw(code);
}

/* =========================================================================
 * CONVERSIÓN DE CORRIENTE (A) A TENSIÓN DE CONSIGNA DAC
 * Sensibilidad: 0.517 V/A (shunt 0.094 ohm * ganancia 5.5)
 * A 5.0 A -> 2.585 V
 * ========================================================================= */
int dac_set_current(float amperes) {
    if (amperes > I_MAX_AMPERES) amperes = I_MAX_AMPERES;

    // 0 A es código 0 exacto, SIN el offset de calibración. Con el offset el DAC
    // quedaba en 3,22 mV (código 4), por encima de los ~2,4 mV de offset que da el
    // restador con corriente nula: con el relé abierto (salida OFF, o sin DUT) el
    // integrador veía un error positivo que nunca se cerraba y llevaba el gate al
    // riel de 12 V. Al cerrar el relé, el MOSFET arrancaba saturado (windup, §4.3).
    // Con código 0 la referencia queda debajo de CURR_FB y el integrador se va al
    // riel bajo: gate apagado. Entre 0 y ~5 mA pedidos la carga entrega ~0 de
    // todos modos (es el offset que corrige DAC_CAL_OFFSET).
    if (amperes <= 0.0f) {
        return dac_set_raw(0);
    }

    float v_target = (amperes * DAC_CAL_GAIN + DAC_CAL_OFFSET) * V_PER_AMP;
    if (v_target < 0.0f) v_target = 0.0f;
    return dac_set_voltage(v_target);
}

volatile ProtectionTrip_t g_protection_tripped = PROT_NONE;

void dac_protection_clear(void) {
    g_protection_tripped = PROT_NONE;
}

/* =========================================================================
 * TAREA DE CONTROL DEL DAC (vTaskDAC)
 * Ejecuta el cálculo de consigna según el modo activo (CC, CR, CP),
 * aplica rampa de consigna (0,5 A por iteración de 20 ms = 25 A/s)
 * y supervisa las protecciones (§8.2 OTP, SENSOR_FAULT) y límites (§8.3).
 * ========================================================================= */
void vTaskDAC(void *pvParameters) {
    (void) pvParameters;

    // Asegura corte en el arranque
    dac_set_current(0.0f);

    UI_State_t ui_data = {0};
    sensores medidas = {0};
    float corriente_objetivo = 0.0f;
    static float s_corriente_rampa = 0.0f;

    // Historia de lo mandado al DAC, para la OCP relativa (ver dac_init.h)
    float hist_consigna[OCP_HIST_CICLOS] = {0};
    uint8_t hist_idx = 0;

    while (1) {
        // 1. Obtener estado de la UI
        if (xQueueUIState != NULL) {
            UI_State_t temp_ui;
            if (xQueuePeek(xQueueUIState, &temp_ui, 0) == pdPASS) {
                // El estado ON/OFF del relé siempre se actualiza inmediatamente
                ui_data.salida_activa = temp_ui.salida_activa;

                // El modo y las consignas solo se aplican al salir de edición (confirmados)
                if (!temp_ui.modo_edicion) {
                    ui_data.modo = temp_ui.modo;
                    ui_data.setpoint_corriente = temp_ui.setpoint_corriente;
                    ui_data.setpoint_resistencia = temp_ui.setpoint_resistencia;
                    ui_data.setpoint_potencia = temp_ui.setpoint_potencia;
                }
            }
        }

        wdg_kick(WDG_TASK_DAC);

        // 2. Obtener mediciones analógicas en tiempo real
        uint8_t medicion_valida = 0;
        if (xQueueMediciones != NULL && xQueuePeek(xQueueMediciones, &medidas, 0) == pdPASS) {
            medicion_valida = 1;
        }

        // 3. Supervisión de protecciones de hardware (§8.2)
        if (medicion_valida && g_protection_tripped == PROT_NONE) {
            // SENSOR_FAULT: Sensor LM35 roto o desconectado (T < 5 °C o T > 130 °C)
            if (medidas.temperatura < 5.0f || medidas.temperatura > 130.0f) {
                g_protection_tripped = PROT_SENSOR_FAULT;
            }
            // OTP: Sobretemperatura en disipador (umbral en dac_init.h)
            else if (medidas.temperatura > OTP_TRIP_C) {
                g_protection_tripped = PROT_OTP;
            }
            // FAN_STALL: ventilador trabado. Solo corta si además hay algo que
            // disipar; un tacómetro sin pulsos con la carga en reposo no es una
            // emergencia y no tiene que dejar el instrumento inutilizable.
            else if (fan_is_stalled() &&
                     ((medidas.voltaje * medidas.corriente) > 5.0f || medidas.temperatura > 45.0f)) {
                g_protection_tripped = PROT_FAN_STALL;
            }
            // OVP: se evalúa también con la salida apagada, así un DUT de más de
            // 30 V no se puede armar.
            else if (medidas.voltaje > OVP_TRIP_V) {
                g_protection_tripped = PROT_OVP;
            }
            // OCP absoluta
            else if (medidas.corriente > OCP_TRIP_A) {
                g_protection_tripped = PROT_OCP;
            }
            // OPP sobre la potencia medida
            else if ((medidas.voltaje * medidas.corriente) > OPP_TRIP_W) {
                g_protection_tripped = PROT_OPP;
            }
            else {
                // OCP relativa: la corriente no sigue a lo que se mandó al DAC
                float consigna_max = 0.0f;
                for (uint8_t i = 0; i < OCP_HIST_CICLOS; i++) {
                    if (hist_consigna[i] > consigna_max) consigna_max = hist_consigna[i];
                }
                if (medidas.corriente > consigna_max * (1.0f + OCP_REL_MARGIN) + OCP_REL_FLOOR_A) {
                    g_protection_tripped = PROT_OCP;
                }
            }
        }

        // Si se disparó una protección: corte inmediato y latcheado
        if (g_protection_tripped != PROT_NONE) {
            corriente_objetivo = 0.0f;
            s_corriente_rampa = 0.0f;
            dac_set_current(0.0f);
            GPIOB->BRR = GPIO_BRR_BR12; // Abrir relé inmediatamente

            if (ui_data.salida_activa) {
                ui_data.salida_activa = 0;
                if (xQueueUIState != NULL) {
                    UI_State_t curr_ui;
                    if (xQueuePeek(xQueueUIState, &curr_ui, 0) == pdPASS) {
                        curr_ui.salida_activa = 0;
                        xQueueOverwrite(xQueueUIState, &curr_ui);
                    }
                }
            }
        }
        else if (!ui_data.salida_activa) {
            // Carga apagada (salida_activa == 0): forzar 0 A
            corriente_objetivo = 0.0f;
            s_corriente_rampa = 0.0f;
        } else {
            // Salida activa (ON): calcular corriente según el modo de operación (§5)
            switch (ui_data.modo) {
                case LOAD_MODE_CC:
                    corriente_objetivo = ui_data.setpoint_corriente;
                    break;

                case LOAD_MODE_CR:
                    if (medidas.voltaje > 0.3f && ui_data.setpoint_resistencia > 0.1f) {
                        corriente_objetivo = (float)medidas.voltaje / ui_data.setpoint_resistencia;
                    } else {
                        corriente_objetivo = 0.0f;
                    }
                    break;

                case LOAD_MODE_CP:
                    if (medidas.voltaje > 0.5f) {
                        corriente_objetivo = ui_data.setpoint_potencia / (float)medidas.voltaje;
                    } else {
                        corriente_objetivo = 0.0f;
                    }
                    break;

                default:
                    corriente_objetivo = 0.0f;
                    break;
            }

            // Límite de potencia de seguridad §8.3 (Tope en 60 W)
            if (medidas.voltaje > 0.1f) {
                float potencia_actual = (float)medidas.voltaje * corriente_objetivo;
                if (potencia_actual > P_MAX_WATTS) {
                    corriente_objetivo = P_MAX_WATTS / (float)medidas.voltaje;
                }
            }

            // Límite de corriente de seguridad §8.3 (Tope absoluto en 5 A)
            if (corriente_objetivo > I_MAX_AMPERES) {
                corriente_objetivo = I_MAX_AMPERES;
            }
            if (corriente_objetivo < 0.0f) {
                corriente_objetivo = 0.0f;
            }

            // Rampa de consigna (§4.3.1): 0,5 A por iteración de 20 ms = 25 A/s.
            // El RC de referencia se validó con escalones de 0,5 A (0 % de sobrepico);
            // con 1 A se salía de lo medido.
            const float max_step = 0.5f;
            if (s_corriente_rampa < corriente_objetivo) {
                s_corriente_rampa += max_step;
                if (s_corriente_rampa > corriente_objetivo) {
                    s_corriente_rampa = corriente_objetivo;
                }
            } else if (s_corriente_rampa > corriente_objetivo) {
                s_corriente_rampa -= max_step;
                if (s_corriente_rampa < corriente_objetivo) {
                    s_corriente_rampa = corriente_objetivo;
                }
            }
        }

        // 4. Enviar consigna al hardware del DAC
        float corriente_a_enviar = (g_protection_tripped != PROT_NONE || !ui_data.salida_activa) ? 0.0f : s_corriente_rampa;
        int res = dac_set_current(corriente_a_enviar);

        hist_consigna[hist_idx] = corriente_a_enviar;
        hist_idx = (uint8_t)((hist_idx + 1) % OCP_HIST_CICLOS);

        // Si el DAC no responde (no conectado aún), esperar 200 ms para no saturar el bus I2C
        if (res < 0) {
            vTaskDelay(pdMS_TO_TICKS(200));
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}

/* =========================================================================
 * CREACIÓN DE LA TAREA DEL DAC
 * ========================================================================= */
void dac_task_init(void) {
    dac_init();
    // Prioridad 4 (la más alta): es la tarea que aplica las protecciones §8.2.
    // Antes corría en 1, por debajo del refresco del OLED y de la UI.
    xTaskCreate(vTaskDAC, "dac_task", 192, NULL, tskIDLE_PRIORITY + 4, NULL);
}
