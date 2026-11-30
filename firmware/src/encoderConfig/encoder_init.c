#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "encoder_init.h"
#include "dac_init.h"
#include "wdgConfig/wdg_init.h"

/* Pasos de edición por modo. Índice 0 = dígito menos significativo. */
const PasoEdicion_t ui_pasos[3][PASOS_POR_MODO] = {
    { {0.01f, "0.01A"}, {0.1f, "0.1A"}, {1.0f, "1A"}  },   // LOAD_MODE_CC
    { {0.1f,  "0.1R"},  {1.0f, "1R"},   {10.0f, "10R"} },  // LOAD_MODE_CR
    { {0.1f,  "0.1W"},  {1.0f, "1W"},   {10.0f, "10W"} },  // LOAD_MODE_CP
};

/* Handles de colas y tareas */
QueueHandle_t xQueueSetPointCourrent = NULL;
QueueHandle_t xQueueUIState = NULL;
TaskHandle_t xUITaskHandle = NULL;

volatile uint8_t g_ui_remoto = 0;
static volatile uint8_t s_cancelar_edicion = 0;

void ui_cancelar_edicion(void) {
    s_cancelar_edicion = 1;
}

/* Definición de bits para notificaciones de eventos desde ISR */
#define EVT_BTN_ENCODER (1 << 0)
#define EVT_BTN_TOGGLE  (1 << 1)
#define EVT_BTN_DESP    (1 << 2)

/* =========================================================================
 * INICIALIZACIÓN DE TIM4 EN MODO ENCODER (PB6 = TIM4_CH1/CH_B, PB7 = TIM4_CH2/CH_A)
 * ========================================================================= */
void Encoder_TIM4_Init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;

    // PB6 (TIM4_CH1 = CH_B) y PB7 (TIM4_CH2 = CH_A) como entrada con pull-up.
    //
    // El pull-up interno es REDUNDANTE: la placa ya trae 10 k a +3V3 (R22/R23) y
    // 1 k en serie (R25/R26) con 100 nF al pin (C17/C18). Se deja habilitado
    // a propósito, como red de seguridad si alguno de esos 10 k quedara sin
    // poblar; lo único que hace es quedar en paralelo (10 k || 40 k = 8 k).
    //
    // Constantes de tiempo reales en el pin: subida (carga por el pull-up)
    // 9 k x 100 nF = 0,9 ms, o 1,1 ms con el pull-up interno apagado; bajada
    // (descarga por el 1 k) 100 us. Incluso girando a 20 muescas/s hay 12,5 ms
    // por flanco de cuadratura contra 2 ms de subida 10-90 %, así que el RC no
    // es el que pierde cuentas: queda ~5x de margen.
    GPIOB->CRL &= ~(GPIO_CRL_MODE6 | GPIO_CRL_CNF6 | GPIO_CRL_MODE7 | GPIO_CRL_CNF7);
    GPIOB->CRL |= GPIO_CRL_CNF6_1 | GPIO_CRL_CNF7_1;
    GPIOB->ODR |= GPIO_ODR_ODR6 | GPIO_ODR_ODR7;

    // Modo encoder: cuenta en ambos flancos de TI1 y TI2 (Modo x4)
    TIM4->SMCR &= ~TIM_SMCR_SMS;
    TIM4->SMCR |= TIM_SMCR_SMS_1 | TIM_SMCR_SMS_0; // SMS = 011

    // CH1/CH2 como entrada mapeada a TI1/TI2
    TIM4->CCMR1 |= TIM_CCMR1_CC1S_0 | TIM_CCMR1_CC2S_0;

    // Filtro digital para atenuar rebotes residuales
    TIM4->CCMR1 |= (0x3 << TIM_CCMR1_IC1F_Pos) | (0x3 << TIM_CCMR1_IC2F_Pos);

    // Polaridad: TI1 invertido. En la placa CH_A = PB7 (TIM4_CH2) y CH_B = PB6 (TIM4_CH1),
    // al revés del prototipo de Agus; sin esto el encoder cuenta para el lado contrario
    // (verificado en el bring-up del [[2026-10-01]]).
    TIM4->CCER &= ~(TIM_CCER_CC1P | TIM_CCER_CC2P);
    TIM4->CCER |= TIM_CCER_CC1P;

    TIM4->ARR = 0xFFFF; // Contador libre de 16 bits
    TIM4->CNT = 0;

    TIM4->CR1 |= TIM_CR1_CEN;

    // Creación de colas
    if (xQueueSetPointCourrent == NULL) {
        xQueueSetPointCourrent = xQueueCreate(1, sizeof(float));
    }
    if (xQueueUIState == NULL) {
        xQueueUIState = xQueueCreate(1, sizeof(UI_State_t));
    }
}

/* =========================================================================
 * INICIALIZACIÓN DE BOTONES Y RELÉ DE CORTE
 * PB8  = BTN_ENCODER (EXTI8  -> EXTI9_5)
 * PB14 = BTN_DESP    (EXTI14 -> EXTI15_10)
 * PB15 = BTN_TOGGLE  (EXTI15 -> EXTI15_10)
 * PB12 = RELAY_EN    (GPIO OUT Push-Pull 2 MHz)
 * ========================================================================= */
void Buttons_Init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;

    // PB8 = BTN_ENCODER, PB14 = BTN_DESP, PB15 = BTN_TOGGLE (entrada pull-up).
    // Igual que el encoder: la placa trae 10 k a +3V3 (R24/R28/R30) + 1 k en
    // serie + 100 nF, y el pull-up interno queda en paralelo como respaldo.
    GPIOB->CRH &= ~(GPIO_CRH_MODE8  | GPIO_CRH_CNF8  |
                    GPIO_CRH_MODE14 | GPIO_CRH_CNF14 |
                    GPIO_CRH_MODE15 | GPIO_CRH_CNF15);
    GPIOB->CRH |= GPIO_CRH_CNF8_1 | GPIO_CRH_CNF14_1 | GPIO_CRH_CNF15_1;
    GPIOB->ODR |= GPIO_ODR_ODR8 | GPIO_ODR_ODR14 | GPIO_ODR_ODR15;

    // PB12 = RELAY_EN: Salida Push-Pull (2 MHz). Comienza en 0 (Relé abierto / Carga OFF)
    GPIOB->CRH &= ~(GPIO_CRH_MODE12 | GPIO_CRH_CNF12);
    GPIOB->CRH |= GPIO_CRH_MODE12_1;
    GPIOB->BRR  = GPIO_BRR_BR12;

    // Mapeo AFIO EXTI: EXTI8 -> EXTICR[2], EXTI14/15 -> EXTICR[3]
    AFIO->EXTICR[2] &= ~AFIO_EXTICR3_EXTI8;
    AFIO->EXTICR[2] |=  AFIO_EXTICR3_EXTI8_PB;
    AFIO->EXTICR[3] &= ~(AFIO_EXTICR4_EXTI14 | AFIO_EXTICR4_EXTI15);
    AFIO->EXTICR[3] |=  (AFIO_EXTICR4_EXTI14_PB | AFIO_EXTICR4_EXTI15_PB);

    // Habilitar máscara de interrupciones y flanco descendente (pulsación a GND)
    EXTI->IMR  |=  EXTI_IMR_MR8  | EXTI_IMR_MR14  | EXTI_IMR_MR15;
    EXTI->FTSR |=  EXTI_FTSR_TR8 | EXTI_FTSR_TR14 | EXTI_FTSR_TR15;
    EXTI->RTSR &= ~(EXTI_RTSR_TR8 | EXTI_RTSR_TR14 | EXTI_RTSR_TR15);

    // Limpiar banderas previas
    EXTI->PR    =  EXTI_PR_PR8 | EXTI_PR_PR14 | EXTI_PR_PR15;

    // Prioridades seguras para FreeRTOS (>= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY)
    NVIC_SetPriority(EXTI9_5_IRQn, 5);   NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_SetPriority(EXTI15_10_IRQn, 5); NVIC_EnableIRQ(EXTI15_10_IRQn);
}

/* =========================================================================
 * MANEJADORES DE INTERRUPCIÓN (EXTI)
 * ========================================================================= */
void EXTI9_5_IRQHandler(void) {
    if (EXTI->PR & EXTI_PR_PR8) {
        EXTI->PR = EXTI_PR_PR8;
        BaseType_t w = pdFALSE;
        if (xUITaskHandle != NULL) {
            xTaskNotifyFromISR(xUITaskHandle, EVT_BTN_ENCODER, eSetBits, &w);
        }
        portYIELD_FROM_ISR(w);
    }
}

void EXTI15_10_IRQHandler(void) {
    uint32_t ev = 0;
    if (EXTI->PR & EXTI_PR_PR14) {
        EXTI->PR = EXTI_PR_PR14;
        ev |= EVT_BTN_DESP;
    }
    if (EXTI->PR & EXTI_PR_PR15) {
        EXTI->PR = EXTI_PR_PR15;
        ev |= EVT_BTN_TOGGLE;
    }
    if (ev) {
        BaseType_t w = pdFALSE;
        if (xUITaskHandle != NULL) {
            xTaskNotifyFromISR(xUITaskHandle, ev, eSetBits, &w);
        }
        portYIELD_FROM_ISR(w);
    }
}

/* =========================================================================
 * CÁLCULO DE DESPLAZAMIENTO DEL ENCODER
 * ========================================================================= */
int16_t Encoder_GetDeltaClicks(void) {
    static int16_t contadorAnterior = 0;
    static int16_t acumuladorPulsos = 0;

    int16_t contadorActual = (int16_t)TIM4->CNT;
    int16_t deltaPulsos = contadorActual - contadorAnterior;
    contadorAnterior = contadorActual;

    acumuladorPulsos += deltaPulsos;

    // Cuentas por muesca según el encoder real (ENCODER_COUNTS_PER_DETENT).
    // El residuo se preserva: así no se pierde el movimiento parcial entre
    // llamadas, que es lo que hace que una muesca suelta "no haga nada".
    int16_t clicks = acumuladorPulsos / ENCODER_COUNTS_PER_DETENT;
    acumuladorPulsos = acumuladorPulsos % ENCODER_COUNTS_PER_DETENT;

    return clicks;
}

int16_t Encoder_GetRawCount(void) {
    return (int16_t)TIM4->CNT;
}

int32_t Encoder_Read(void) {
    return (int32_t)((int16_t)TIM4->CNT);
}

/* =========================================================================
 * TAREA DE INTERFAZ DE USUARIO (vUITask)
 * Muestrea periódicamente botones y encoder, gestiona el estado y controla PB12
 * ========================================================================= */
void vUITask(void *pvParameters) {
    (void) pvParameters;

    UI_State_t ui_state = {
        .modo = LOAD_MODE_CC,
        .setpoint_corriente = 0.0f,
        .setpoint_resistencia = 10.0f,
        .setpoint_potencia = 0.0f,
        .salida_activa = 0,
        .cursor = CAMPO_SETPOINT,
        .modo_edicion = 0,
        .paso_idx = 0
    };

    uint32_t eventos = 0;

    /* Foto de las consignas al entrar en edición, para poder cancelar */
    struct {
        load_mode_t modo;
        float corriente, resistencia, potencia;
    } previo = {0};
    TickType_t tick_actividad_edicion = 0;
    
    // Tiempos y estados individuales para antirrebote por software (inmune a rebotes de protoboard)
    static uint8_t desp_prev = 0;
    static uint8_t encoder_btn_prev = 0;
    static uint8_t toggle_prev = 0;

    TickType_t tick_ultimo_desp = 0;
    TickType_t tick_ultimo_encoder = 0;
    TickType_t tick_ultimo_toggle = 0;
    TickType_t tick_inicio_desp = 0;     // para el mantener-DESP de remoto a local

    // Publicar estado inicial a las colas
    float setpoint_inicial = 0.0f;
    xQueueOverwrite(xQueueSetPointCourrent, &setpoint_inicial);
    xQueueOverwrite(xQueueUIState, &ui_state);

    while (1) {
        uint8_t estado_modificado = 0;
        TickType_t ahora = xTaskGetTickCount();

        // En remoto, o si lo pidió *RST, una edición en curso se cancela igual
        // que por timeout: se restaura la copia y se sale.
        uint8_t remoto = g_ui_remoto;
        if ((remoto || s_cancelar_edicion) && ui_state.modo_edicion) {
            ui_state.modo = previo.modo;
            ui_state.setpoint_corriente   = previo.corriente;
            ui_state.setpoint_resistencia = previo.resistencia;
            ui_state.setpoint_potencia    = previo.potencia;
            ui_state.modo_edicion = 0;
            ui_state.paso_idx = 0;
            estado_modificado = 1;
        }
        s_cancelar_edicion = 0;

        // Sincronizar cambios externos (SCPI / DAC / Protecciones). Editando se
        // conservan modo y consignas locales, pero el ON/OFF se toma igual: no es
        // un campo que se edite, y si no, un OUTP OFF durante la edición quedaba
        // pisado cuando la UI volvía a publicar su estado con la salida en ON.
        UI_State_t ext_ui;
        if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ext_ui, 0) == pdPASS) {
            if (!ui_state.modo_edicion) {
                ui_state.modo = ext_ui.modo;
                ui_state.setpoint_corriente = ext_ui.setpoint_corriente;
                ui_state.setpoint_resistencia = ext_ui.setpoint_resistencia;
                ui_state.setpoint_potencia = ext_ui.setpoint_potencia;
            }
            ui_state.salida_activa = ext_ui.salida_activa;
        }

        if (g_protection_tripped != PROT_NONE) {
            ui_state.salida_activa = 0;
        }

        // Limpiar eventos recibidos de EXTI (no bloqueante)
        xTaskNotifyWait(0, 0xFFFFFFFF, &eventos, 0);

        // Lectura de niveles lógicos reales (0 = presionado a GND)
        uint8_t encoder_presionado = ((GPIOB->IDR & GPIO_IDR_IDR8)  == 0);
        uint8_t desp_presionado    = ((GPIOB->IDR & GPIO_IDR_IDR14) == 0);
        uint8_t toggle_presionado  = ((GPIOB->IDR & GPIO_IDR_IDR15) == 0);

        // --- BOTÓN ON/OFF (PB15 / BTN_TOGGLE) ---
        if ((eventos & EVT_BTN_TOGGLE) || (toggle_presionado && !toggle_prev)) {
            if (toggle_presionado && (ahora - tick_ultimo_toggle >= pdMS_TO_TICKS(250))) {
                tick_ultimo_toggle = ahora;

                if (g_protection_tripped != PROT_NONE) {
                    // No permitir encendido si hay protección disparada
                    ui_state.salida_activa = 0;
                    GPIOB->BRR = GPIO_BRR_BR12;
                } else if (remoto && !ui_state.salida_activa) {
                    // En remoto el panel sólo puede apagar; encender es de la PC
                } else {
                    ui_state.salida_activa = !ui_state.salida_activa;

                    if (ui_state.salida_activa) {
                        GPIOB->BSRR = GPIO_BSRR_BS12; // Relé cerrado (PB12)
                        float sp = ui_state.setpoint_corriente;
                        xQueueOverwrite(xQueueSetPointCourrent, &sp);
                    } else {
                        // Bloque B.1: Corte en frío (consigna a 0 -> delay 50 ms -> abrir relé)
                        float sp_cero = 0.0f;
                        xQueueOverwrite(xQueueSetPointCourrent, &sp_cero);
                        xQueueOverwrite(xQueueUIState, &ui_state);   // el DAC pone 0 A en <= 20 ms
                        vTaskDelay(pdMS_TO_TICKS(50));               // corte en frío
                        GPIOB->BRR = GPIO_BRR_BR12;                  // recién ahora, abrir el relé
                    }
                    estado_modificado = 1;
                }
                if (ui_state.modo_edicion) tick_actividad_edicion = ahora;
            }
        }
        toggle_prev = toggle_presionado;

        // --- BOTÓN DESPLAZAMIENTO (PB14 / BTN_DESP) ---
        if ((eventos & EVT_BTN_DESP) || (desp_presionado && !desp_prev)) {
            if (desp_presionado && !remoto && (ahora - tick_ultimo_desp >= pdMS_TO_TICKS(250))) {
                tick_ultimo_desp = ahora;
                if (ui_state.modo_edicion) {
                    // En edición: elegir qué dígito mueve el encoder
                    ui_state.paso_idx = (uint8_t)((ui_state.paso_idx + 1) % PASOS_POR_MODO);
                    tick_actividad_edicion = ahora;
                } else {
                    // En navegación: mover el cursor entre MODO y SETPOINT
                    ui_state.cursor = (ui_state.cursor == CAMPO_MODO) ? CAMPO_SETPOINT : CAMPO_MODO;
                }
                estado_modificado = 1;
            }
        }
        // Remoto -> local manteniendo DESP. La acción normal de DESP es sobre el
        // flanco de apretar, que en remoto se ignoró, así que al soltar no hace nada.
        if (desp_presionado && !desp_prev) {
            tick_inicio_desp = ahora;
        }
        if (remoto && desp_presionado &&
            (ahora - tick_inicio_desp) >= pdMS_TO_TICKS(UI_LOCAL_HOLD_MS)) {
            g_ui_remoto = 0;
            remoto = 0;
            estado_modificado = 1;
        }
        desp_prev = desp_presionado;

        // --- BOTÓN OK / ENCODER SWITCH (PB8 / BTN_ENCODER) ---
        if ((eventos & EVT_BTN_ENCODER) || (encoder_presionado && !encoder_btn_prev)) {
            if (encoder_presionado && !remoto && (ahora - tick_ultimo_encoder >= pdMS_TO_TICKS(250))) {
                tick_ultimo_encoder = ahora;
                
                if (ui_state.modo_edicion) {
                    // CONFIRMAR: Saliendo del modo edición
                    ui_state.modo_edicion = 0;

                    // Al salir de edit, si la salida está activa, aplicar nueva consigna
                    if (ui_state.salida_activa && ui_state.modo == LOAD_MODE_CC) {
                        float sp = ui_state.setpoint_corriente;
                        xQueueOverwrite(xQueueSetPointCourrent, &sp);
                    }
                } else {
                    // ENTRAR en modo edición para el campo apuntado por el cursor,
                    // arrancando siempre por el dígito menos significativo
                    ui_state.modo_edicion = 1;
                    ui_state.paso_idx = 0;
                    // Foto para poder cancelar por timeout
                    previo.modo        = ui_state.modo;
                    previo.corriente   = ui_state.setpoint_corriente;
                    previo.resistencia = ui_state.setpoint_resistencia;
                    previo.potencia    = ui_state.setpoint_potencia;
                    tick_actividad_edicion = ahora;
                }
                estado_modificado = 1;
            }
        }
        encoder_btn_prev = encoder_presionado;

        // 2. Procesar giro del encoder rotativo.
        //
        //  - En NAVEGACIÓN mueve el dígito menos significativo (ui_pasos[modo][0])
        //    y el cambio se aplica en tiempo real: el DAC toma las consignas de
        //    xQueueUIState en cuanto modo_edicion vale 0.
        //  - En EDICIÓN mueve el dígito elegido con BTN_DESP y se aplica al
        //    confirmar, para no mandarle a la carga un salto de 1 A de golpe.
        //  - El MODO sólo se cambia entrando en edición, a propósito: pasar de CC
        //    a CR en caliente cambia la ley de control con la salida activa.
        int16_t clicks = Encoder_GetDeltaClicks();
        if (remoto) clicks = 0;     // se leen igual, para no acumularlos hasta volver a local
        uint8_t girar_setpoint = (clicks != 0) &&
                                 (ui_state.cursor == CAMPO_SETPOINT);

        if (clicks != 0 && ui_state.modo_edicion) {
            tick_actividad_edicion = ahora;
        }

        if (clicks != 0 && ui_state.modo_edicion && ui_state.cursor == CAMPO_MODO) {
            // Ciclar entre modos: CC (0) -> CR (1) -> CP (2)
            int nuevo_modo = (int)ui_state.modo + clicks;
            while (nuevo_modo < 0) nuevo_modo += 3;
            nuevo_modo %= 3;
            ui_state.modo = (load_mode_t)nuevo_modo;
            ui_state.paso_idx = 0;      // el dígito elegido no aplica al modo nuevo
            estado_modificado = 1;
        }

        if (girar_setpoint) {
            // Fuera de edición, siempre el dígito menos significativo
            uint8_t idx = ui_state.modo_edicion ? ui_state.paso_idx : 0;
            if (idx >= PASOS_POR_MODO) idx = 0;
            float paso = ui_pasos[(int)ui_state.modo][idx].paso;

            if (ui_state.modo == LOAD_MODE_CC) {
                ui_state.setpoint_corriente += (float)clicks * paso;
                if (ui_state.setpoint_corriente < 0.0f) ui_state.setpoint_corriente = 0.0f;
                if (ui_state.setpoint_corriente > 5.0f) ui_state.setpoint_corriente = 5.0f;   // §8.3
            }
            else if (ui_state.modo == LOAD_MODE_CR) {
                ui_state.setpoint_resistencia += (float)clicks * paso;
                if (ui_state.setpoint_resistencia < 1.0f) ui_state.setpoint_resistencia = 1.0f;
                if (ui_state.setpoint_resistencia > 1000.0f) ui_state.setpoint_resistencia = 1000.0f;
            }
            else if (ui_state.modo == LOAD_MODE_CP) {
                ui_state.setpoint_potencia += (float)clicks * paso;
                if (ui_state.setpoint_potencia < 0.0f) ui_state.setpoint_potencia = 0.0f;
                if (ui_state.setpoint_potencia > 60.0f) ui_state.setpoint_potencia = 60.0f;   // §8.3
            }

            // Tiempo real en navegación: publicar la consigna ya, sin confirmar
            if (!ui_state.modo_edicion && ui_state.salida_activa &&
                ui_state.modo == LOAD_MODE_CC) {
                float sp = ui_state.setpoint_corriente;
                xQueueOverwrite(xQueueSetPointCourrent, &sp);
            }
            estado_modificado = 1;
        }

        // 2b. Timeout de edición: CANCELA y restaura la foto previa.
        // Se restaura y no se confirma a propósito (ver UI_EDIT_TIMEOUT_MS):
        // lo que quedó a medio tipear no lo confirmó nadie.
        if (ui_state.modo_edicion &&
            (ahora - tick_actividad_edicion) >= pdMS_TO_TICKS(UI_EDIT_TIMEOUT_MS)) {
            ui_state.modo = previo.modo;
            ui_state.setpoint_corriente   = previo.corriente;
            ui_state.setpoint_resistencia = previo.resistencia;
            ui_state.setpoint_potencia    = previo.potencia;
            ui_state.modo_edicion = 0;
            ui_state.paso_idx = 0;
            estado_modificado = 1;
        }

        // 3. Notificar a la pantalla OLED si hubo cualquier cambio
        if (estado_modificado) {
            xQueueOverwrite(xQueueUIState, &ui_state);
        }

        wdg_kick(WDG_TASK_UI);
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

/* =========================================================================
 * CREACIÓN DE LA TAREA DE UI
 * ========================================================================= */
void ui_task_init(void) {
    Encoder_TIM4_Init();
    Buttons_Init();
    xTaskCreate(vUITask, "ui_task", 256, NULL, tskIDLE_PRIORITY + 2, &xUITaskHandle);
}