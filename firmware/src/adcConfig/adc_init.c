#include "stm32f1xx.h"
#include "adc_init.h"
#include "wdgConfig/wdg_init.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

QueueHandle_t xQueueMediciones = NULL;
volatile uint16_t adc_value = 0;

static void vSensoresTask(void *pvParameters);
static uint16_t adc_read_channel(uint8_t channel);

void adc_init(void) {
    // 1. Habilitar reloj de GPIOA y ADC1
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_ADC1EN;

    // 2. Configurar prescaler del ADC: ADCCLK = 72 MHz / 6 = 12 MHz (max 14 MHz)
    RCC->CFGR &= ~RCC_CFGR_ADCPRE;
    RCC->CFGR |= RCC_CFGR_ADCPRE_DIV6;

    // 3. Configurar PA4, PA5 y PA6 como entradas analógicas (MODE = 00, CNF = 00)
    GPIOA->CRL &= ~(GPIO_CRL_MODE4 | GPIO_CRL_CNF4 |
                    GPIO_CRL_MODE5 | GPIO_CRL_CNF5 |
                    GPIO_CRL_MODE6 | GPIO_CRL_CNF6);

    // 4. Configurar tiempo de muestreo largo para canales 4, 5 y 6 (239.5 ciclos para máxima precisión)
    ADC1->SMPR2 |= (ADC_SMPR2_SMP4 | ADC_SMPR2_SMP5 | ADC_SMPR2_SMP6);

    // 5. Encender el ADC (bit ADON)
    ADC1->CR2 |= ADC_CR2_ADON;

    // Demora breve de estabilización (t_STAB >= 1 us)
    for (volatile int i = 0; i < 100; i++);

    // 6. Resetear y ejecutar calibración
    ADC1->CR2 |= ADC_CR2_RSTCAL;
    while (ADC1->CR2 & ADC_CR2_RSTCAL);

    ADC1->CR2 |= ADC_CR2_CAL;
    while (ADC1->CR2 & ADC_CR2_CAL);
}

void adc_task_init(void) {
    xQueueMediciones = xQueueCreate(1, sizeof(sensores));

    // Prioridad 3: alimenta a la tarea de protecciones, no puede quedar detrás de la UI.
    xTaskCreate(vSensoresTask, "read_adc", 256, NULL, tskIDLE_PRIORITY + 3, NULL);
}

static uint16_t adc_read_channel(uint8_t channel) {
    ADC1->SQR3 = channel & 0x1F;
    ADC1->SR &= ~ADC_SR_EOC;
    ADC1->CR2 |= ADC_CR2_ADON;

    while (!(ADC1->SR & ADC_SR_EOC));
    return (uint16_t)ADC1->DR;
}

static void vSensoresTask(void *pvParameters) {
    (void) pvParameters;
    sensores datoEnviar;
    TickType_t xLastWakeTime = xTaskGetTickCount();

    // Filtro IIR de temperatura para limpiar acople digital (§5)
    float temp_filtrada = 25.0f;
    uint8_t primer_arranque = 1;

    while (1) {
        // Sobremuestreo: ADC_OVERSAMPLE muestras uniformes a lo largo de la
        // ventana de 100 ms (ver adc_init.h). El promedio de ventana completa
        // anula la red y sus armónicas en vez de aliasearlas.
        // Asignación de canales según §5.1 de la nota de proyecto:
        // PA4 = Canal 4 -> I_SENSE (Shunt 0.094 ohm + restador 5.5)
        // PA5 = Canal 5 -> T_SENSE (LM35 + MCP6002 x3)
        // PA6 = Canal 6 -> V_SENSE (Kelvin 4 hilos + atenuador 0.1)
        uint32_t acc_curr = 0, acc_temp = 0, acc_volt = 0;

        for (uint16_t i = 0; i < ADC_OVERSAMPLE; i++) {
            acc_curr += adc_read_channel(4);
            acc_temp += adc_read_channel(5);
            acc_volt += adc_read_channel(6);
            vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(ADC_SAMPLE_PERIOD_MS));
        }

        // Promedio en cuentas, antes de escalar: así el redondeo no se arrastra
        uint16_t raw_curr = (uint16_t)(acc_curr / ADC_OVERSAMPLE);
        uint16_t raw_temp = (uint16_t)(acc_temp / ADC_OVERSAMPLE);
        uint16_t raw_volt = (uint16_t)(acc_volt / ADC_OVERSAMPLE);

        // 1. Conversión de Temperatura (°C):
        // LM35 (10 mV/°C) * G_opamp (3.0) = 30 mV/°C = 0.030 V/°C
        float v_temp_pin = ((float)raw_temp * ADC_VREF_VOLTS) / ADC_MAX_COUNT;
        float temp_inst  = (v_temp_pin / TEMP_V_PER_C) + TEMP_CAL_OFFSET;

        if (primer_arranque) {
            temp_filtrada = temp_inst;
            primer_arranque = 0;
        } else {
            // Filtro exponencial IIR (constante en adc_init.h)
            temp_filtrada = (temp_filtrada * (1.0f - TEMP_IIR_ALPHA)) + (temp_inst * TEMP_IIR_ALPHA);
        }

        // 2. Conversión de Tensión DUT (V):
        // Atenuador 10k / 100k -> G = 0.1 (30V -> 3V)
        float v_volt_pin = ((float)raw_volt * ADC_VREF_VOLTS) / ADC_MAX_COUNT;
        float volt_inst  = (v_volt_pin / VOLT_DIV_GAIN) * VOLT_CAL_GAIN + VOLT_CAL_OFFSET;
        if (volt_inst < 0.03f) {
            // Zona muerta de ~4 LSB (1 LSB en el borne = 8,06 mV). Con el DUT
            // DESCONECTADO el restador queda con las entradas al aire a través
            // del divisor, que no es lo mismo que cero volts, y aparecían 20 mV
            // en pantalla. El cero de verdad se mide con los bornes de sensado
            // EN CORTO; si ahí da más de 2 LSB, hay que corregir el offset en
            // vez de taparlo con la zona muerta (§12.4.2).
            volt_inst = 0.0f;
        }

        // 3. Conversión de Corriente (A):
        // Shunt 0.094 ohm * OPA2170 (5.5) = 0.517 V/A
        float v_curr_pin = ((float)raw_curr * ADC_VREF_VOLTS) / ADC_MAX_COUNT;
        float curr_inst  = (v_curr_pin / CURR_V_PER_A) * CURR_CAL_GAIN + CURR_CAL_OFFSET;
        if (curr_inst < 0.003f) {
            // Zona muerta: 2 LSB (1 LSB = 1,56 mA). Era 0,01 A para tapar los
            // 4,7 mA de offset del restador, que ahora los corrige
            // CURR_CAL_OFFSET; queda sólo para no mostrar corriente negativa.
            curr_inst = 0.0f;
        }

        // Cargar estructura con magnitudes de ingeniería y valores crudos
        datoEnviar.voltaje          = volt_inst;
        datoEnviar.corriente        = curr_inst;
        datoEnviar.temperatura      = temp_filtrada;
        datoEnviar.raw_voltaje      = raw_volt;
        datoEnviar.raw_corriente    = raw_curr;
        datoEnviar.raw_temperatura  = raw_temp;

        if (xQueueMediciones != NULL) {
            xQueueOverwrite(xQueueMediciones, &datoEnviar);
        }

        wdg_kick(WDG_TASK_ADC);
        // El ritmo de 100 ms lo marca el lazo de sobremuestreo
        // (ADC_OVERSAMPLE x ADC_SAMPLE_PERIOD_MS), no un delay acá.
    }
}
