#include "fan_init.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "adcConfig/adc_init.h"
#include "wdgConfig/wdg_init.h"

/* Variables de estado del ventilador */
static volatile uint16_t s_last_capture = 0;
static volatile uint16_t s_rpm = 0;
static volatile TickType_t s_last_pulse_tick = 0;

static uint8_t s_current_duty = FAN_DUTY_MIN;
static uint8_t s_is_stalled = 0;

/* =========================================================================
 * INICIALIZACIÓN DE HARDWARE: PWM (PA8 / TIM1_CH1) Y TACH (PA2 / TIM2_CH3)
 * ========================================================================= */
void fan_init(void) {
    // 1. Habilitar relojes de GPIOA, TIM1 y TIM2
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_TIM1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;

    // 2. Configurar PA8 como Alternate Function Open-Drain 50 MHz (TIM1_CH1 / FAN_PWM)
    // El fan posee pull-up interno a ~5 V. PA8 es 5V-tolerante (FT).
    GPIOA->CRH &= ~(GPIO_CRH_MODE8 | GPIO_CRH_CNF8);
    GPIOA->CRH |=  (GPIO_CRH_MODE8 | GPIO_CRH_CNF8); // MODE=11 (50 MHz), CNF=11 (AF Open-Drain)

    // 3. Configurar TIM1 para PWM de 25 kHz
    // Reloj timer = 72 MHz. Frecuencia PWM = 72 MHz / 2880 = 25 kHz.
    TIM1->PSC = 0;
    TIM1->ARR = FAN_TIMER_ARR; // 2879

    // Canal 1 en PWM Modo 1 con preload activo
    TIM1->CCMR1 &= ~TIM_CCMR1_OC1M;
    TIM1->CCMR1 |= TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1PE;

    // Habilitar salida del canal 1
    TIM1->CCER |= TIM_CCER_CC1E;

    // Arrancar con duty mínimo seguro (30%)
    TIM1->CCR1 = (uint32_t)((FAN_TIMER_ARR * FAN_DUTY_MIN) / 100);
    s_current_duty = FAN_DUTY_MIN;

    // TIM1 es timer avanzado: sin MOE (Main Output Enable) no sale señal
    TIM1->BDTR |= TIM_BDTR_MOE;

    // Habilitar auto-reload preload y encender TIM1
    TIM1->CR1 |= TIM_CR1_ARPE | TIM_CR1_CEN;

    // 4. Configurar PA2 como entrada con Pull-Up (TIM2_CH3 / FAN_TACH)
    // Salida colector abierto del fan (2 pulsos por vuelta).
    GPIOA->CRL &= ~(GPIO_CRL_MODE2 | GPIO_CRL_CNF2);
    GPIOA->CRL |= GPIO_CRL_CNF2_1; // Input con pull-up/pull-down
    GPIOA->ODR |= GPIO_ODR_ODR2;   // Pull-up activo

    // 5. Configurar TIM2_CH3 en modo Captura de Entrada (Input Capture)
    // Prescaler a 719 -> 72 MHz / 720 = 100 kHz (10 us de resolución)
    TIM2->PSC = 719;
    TIM2->ARR = 0xFFFF;

    // Mapear IC3 sobre TI3 con filtro digital (8 ciclos)
    TIM2->CCMR2 &= ~(TIM_CCMR2_CC3S | TIM_CCMR2_IC3F);
    TIM2->CCMR2 |= TIM_CCMR2_CC3S_0 | TIM_CCMR2_IC3F_0 | TIM_CCMR2_IC3F_1;

    // Captura en flanco ascendente
    TIM2->CCER &= ~TIM_CCER_CC3P;
    TIM2->CCER |= TIM_CCER_CC3E;

    // Habilitar interrupción de captura de canal 3
    TIM2->DIER |= TIM_DIER_CC3IE;

    // Configurar prioridad de interrupción compatible con FreeRTOS (>= 5)
    NVIC_SetPriority(TIM2_IRQn, 6);
    NVIC_EnableIRQ(TIM2_IRQn);

    // Encender TIM2
    TIM2->CR1 |= TIM_CR1_CEN;
}

/* =========================================================================
 * INTERRUPCIÓN DE CAPTURA DEL TACÓMETRO (TIM2_IRQHandler)
 * ========================================================================= */
void TIM2_IRQHandler(void) {
    if (TIM2->SR & TIM_SR_CC3IF) {
        TIM2->SR &= ~TIM_SR_CC3IF; // Limpiar bandera

        uint16_t current_capture = (uint16_t)TIM2->CCR3;
        uint16_t delta = (current_capture - s_last_capture) & 0xFFFF;
        s_last_capture = current_capture;

        // Rechazo de rebotes y ruidos espurios (delta > 150 cuentas = > 1.5 ms -> < 20.000 RPM)
        if (delta > 150) {
            // Con reloj de 100 kHz y 2 pulsos/rev:
            // RPM = 60 * 100000 / (delta * 2) = 3000000 / delta
            s_rpm = (uint16_t)(3000000UL / delta);
            s_last_pulse_tick = xTaskGetTickCountFromISR();
        }
    }
}

/* =========================================================================
 * CONTROL MANUAL O DIRECTO DEL DUTY CYCLE (0 a 100 %)
 * ========================================================================= */
void fan_set_duty(uint8_t duty_pct) {
    if (duty_pct > FAN_DUTY_MAX) {
        duty_pct = FAN_DUTY_MAX;
    }
    s_current_duty = duty_pct;

    uint32_t ccr_val = ((uint32_t)duty_pct * FAN_TIMER_ARR) / 100;
    TIM1->CCR1 = ccr_val;
}

uint8_t fan_get_duty(void) {
    return s_current_duty;
}

uint16_t fan_get_rpm(void) {
    // Si no se recibieron pulsos en los últimos 600 ms, el fan está detenido
    if ((xTaskGetTickCount() - s_last_pulse_tick) > pdMS_TO_TICKS(600)) {
        s_rpm = 0;
    }
    return s_rpm;
}

uint8_t fan_is_stalled(void) {
    return s_is_stalled;
}

/* =========================================================================
 * TAREA DE CONTROL TÉRMICO DEL VENTILADOR (vTaskFan)
 * Frecuencia: 10 Hz (cada 100 ms)
 * ========================================================================= */
void vTaskFan(void *pvParameters) {
    (void) pvParameters;

    TickType_t xLastWakeTime = xTaskGetTickCount();
    sensores medidas = {0};

    float duty_suavizado = (float)FAN_DUTY_MIN;
    uint32_t contador_bloqueo = 0;

    while (1) {
        // 1. Obtener mediciones analógicas actualizadas
        if (xQueueMediciones != NULL) {
            xQueuePeek(xQueueMediciones, &medidas, 0);
        }

        // 2. Rampa de temperatura según especificación (§5 del .md):
        // T < 40 °C  -> 30% duty
        // 40..70 °C  -> rampa lineal de 30% a 100%
        // T >= 70 °C -> 100% duty
        float temp = medidas.temperatura;
        float duty_objetivo = (float)FAN_DUTY_MIN;

        if (temp < FAN_TEMP_MIN) {
            duty_objetivo = (float)FAN_DUTY_MIN;
        } else if (temp >= FAN_TEMP_MAX) {
            duty_objetivo = (float)FAN_DUTY_MAX;
        } else {
            // Interpolación lineal de 30% a 100% entre 40 °C y 70 °C
            duty_objetivo = (float)FAN_DUTY_MIN + 
                ((temp - FAN_TEMP_MIN) / (FAN_TEMP_MAX - FAN_TEMP_MIN)) * (float)(FAN_DUTY_MAX - FAN_DUTY_MIN);
        }

        // 3. Anticipación por potencia disipada (Feedforward, §5):
        // P = V * I. Si disipa potencia apreciable, incrementa el fan antes
        // de que el calor alcance físicamente al LM35.
        float potencia = medidas.voltaje * medidas.corriente;
        if (potencia > 5.0f) {
            float duty_extra_potencia = (potencia / 60.0f) * 20.0f; // Hasta +20% a 60 W
            duty_objetivo += duty_extra_potencia;
        }

        // Limitar dentro del rango [30%, 100%]
        if (duty_objetivo < (float)FAN_DUTY_MIN) duty_objetivo = (float)FAN_DUTY_MIN;
        if (duty_objetivo > (float)FAN_DUTY_MAX) duty_objetivo = (float)FAN_DUTY_MAX;

        // 4. Filtro de suavizado (IIR) para evitar saltos o zumbidos audibles constantes
        duty_suavizado = (duty_suavizado * 0.90f) + (duty_objetivo * 0.10f);
        fan_set_duty((uint8_t)(duty_suavizado + 0.5f));

        // 5. Diagnóstico de ventilador trabado (Stall Detection)
        uint16_t rpm_actual = fan_get_rpm();
        // Se evalúa desde el duty mínimo (30 %): a 30 % el Wraith ya gira bien
        // por encima de 300 RPM, así que un fan muerto se detecta en el arranque
        // y no recién cuando hay potencia.
        if (s_current_duty >= FAN_DUTY_MIN && rpm_actual < 300) {
            contador_bloqueo++;
            if (contador_bloqueo >= 20) { // 2 segundos seguidos trabado
                s_is_stalled = 1;
            }
        } else {
            contador_bloqueo = 0;
            s_is_stalled = 0;
        }

        wdg_kick(WDG_TASK_FAN);
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(100));
    }
}

/* =========================================================================
 * CREACIÓN DE LA TAREA DEL VENTILADOR
 * ========================================================================= */
void fan_task_init(void) {
    fan_init();
    xTaskCreate(vTaskFan, "fan_task", 192, NULL, tskIDLE_PRIORITY + 2, NULL);
}
