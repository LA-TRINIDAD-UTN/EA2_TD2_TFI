#include "meas.h"
#include "calib.h"
#include "board.h"
#include "tasks.h"
#include "wdg.h"
#include "drivers/adc.h"
#include "queue.h"

/* Cola de un elemento con xQueueOverwrite: siempre tiene la última medición */
static QueueHandle_t s_queue = NULL;
static StaticQueue_t s_queue_buf;
static uint8_t       s_queue_storage[sizeof(meas_t)];

void meas_init(void) {
    adc_init();
    s_queue = xQueueCreateStatic(1, sizeof(meas_t), s_queue_storage, &s_queue_buf);
}

bool meas_get(meas_t *m, TickType_t wait) {
    return xQueuePeek(s_queue, m, wait) == pdPASS;
}

static inline float counts_to_volts(uint16_t raw) {
    return ((float)raw * ADC_VREF_VOLTS) / ADC_MAX_COUNT;
}

void meas_task(void *arg) {
    (void)arg;
    float temp_filtrada = 0.0f;
    bool primera = true;

    adc_start(xTaskGetCurrentTaskHandle());

    while (1) {
        // Espera a que el DMA complete una ventana de 100 ms. Si no llega, no
        // se late: el watchdog resetea antes que dejar a LOAD con mediciones
        // viejas.
        uint32_t ev = 0;
        if (xTaskNotifyWait(0, ADC_EVT_HALF0 | ADC_EVT_HALF1, &ev, pdMS_TO_TICKS(300)) != pdPASS) {
            continue;
        }
        // Si llegaron las dos mitades juntas, la más nueva es la que el DMA
        // acaba de terminar; la otra ya se está sobrescribiendo
        const adc_block_t *blk = adc_block((ev & ADC_EVT_HALF1) ? 1 : 0);

        uint32_t acc_i = 0, acc_t = 0, acc_v = 0;
        for (int n = 0; n < ADC_BLOCK_SETS; n++) {
            acc_i += (*blk)[n][ADC_IDX_CURRENT];
            acc_t += (*blk)[n][ADC_IDX_TEMP];
            acc_v += (*blk)[n][ADC_IDX_VOLTAGE];
        }

        // Promedio en cuentas, antes de escalar: el redondeo no se arrastra
        meas_t m;
        m.raw_current = (uint16_t)(acc_i / ADC_BLOCK_SETS);
        m.raw_temp    = (uint16_t)(acc_t / ADC_BLOCK_SETS);
        m.raw_voltage = (uint16_t)(acc_v / ADC_BLOCK_SETS);

        calib_t cal;
        calib_get(&cal);

        // Temperatura
        float t = counts_to_volts(m.raw_temp) / TEMP_V_PER_C + cal.temp_offset;
        if (primera) {
            temp_filtrada = t;
            primera = false;
        } else {
            temp_filtrada += MEAS_TEMP_IIR_ALPHA * (t - temp_filtrada);
        }
        m.temperature = temp_filtrada;

        // Tensión en bornes
        float v = (counts_to_volts(m.raw_voltage) / VOLT_DIV_GAIN) * cal.volt_gain + cal.volt_offset;
        // Zona muerta de ~4 LSB (1 LSB en bornes = 8,06 mV). Con el DUT
        // desconectado el restador queda con las entradas al aire a través del
        // divisor y aparecían 20 mV. El cero de verdad se mide con el sensado
        // en corto; si ahí da más de 2 LSB hay que corregir el offset, no
        // taparlo con esto (§12.4.2).
        m.voltage = (v < 0.03f) ? 0.0f : v;

        // Corriente
        float i = (counts_to_volts(m.raw_current) / CURR_V_PER_A) * cal.curr_gain + cal.curr_offset;
        // Zona muerta de 2 LSB (1 LSB = 1,56 mA), sólo para no mostrar
        // corriente negativa: el offset del restador lo corrige cal.curr_offset.
        m.current = (i < 0.003f) ? 0.0f : i;

        xQueueOverwrite(s_queue, &m);
        wdg_kick(TASK_MEAS);
    }
}
