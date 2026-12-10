#include "scpi_server.h"
#include "scpi_cmds.h"
#include "load.h"
#include "ui.h"
#include "fw_version.h"
#include "drivers/uart.h"
#include "drivers/usb_cdc.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "scpi/scpi.h"

static QueueHandle_t s_rx_queue = NULL;
static StaticQueue_t s_rx_queue_buf;
static uint8_t       s_rx_storage[SCPI_RX_QUEUE_LEN];

static char         s_input_buffer[SCPI_INPUT_BUFFER_LEN];
static scpi_error_t s_error_queue[SCPI_ERROR_QUEUE_LEN];
static scpi_t       s_context;

/* La respuesta sale por el canal del que llegó el último byte. Mandarla por
 * los dos ensuciaba el otro: lo que se acumulaba para el USB le llegaba a la
 * PC al abrir el puerto. */
static bool desde_usb(void) {
    // Resta con signo: anda igual cuando el contador de ticks da la vuelta
    return (int32_t)(usb_cdc_last_rx_tick() - uart_last_rx_tick()) > 0;
}

static size_t scpi_write(scpi_t *context, const char *data, size_t len) {
    (void)context;
    if (desde_usb()) {
        usb_cdc_write(data, len);
    } else {
        uart_write(data, len);
    }
    return len;
}

/* Fin de respuesta: el USB junta en paquetes de 64 B y acá se despacha lo que
 * quedó. La UART manda byte a byte y no necesita nada. */
static scpi_result_t scpi_flush(scpi_t *context) {
    (void)context;
    usb_cdc_flush();
    return SCPI_RES_OK;
}

/* El error queda en la cola de la librería hasta que la PC lo lea con
 * SYSTem:ERRor?. No se imprime nada acá: aparecían líneas que nadie había
 * pedido, mezcladas con las respuestas. */
static int scpi_error(scpi_t *context, int_fast16_t err) {
    (void)context;
    (void)err;
    return 0;
}

/* *RST: salida apagada (LOAD hace el corte en frío), modo CC y consignas de
 * arranque. Una protección latcheada NO se borra (para eso está
 * OUTPut:PROTection:CLEar) y el estado remoto/local tampoco cambia. */
static scpi_result_t scpi_reset(scpi_t *context) {
    (void)context;
    ui_cancel_edit();
    load_reset();
    return SCPI_RES_OK;
}

static scpi_interface_t s_interface = {
    .error   = scpi_error,
    .write   = scpi_write,
    .control = NULL,
    .flush   = scpi_flush,
    .reset   = scpi_reset,
};

void scpi_server_init(void) {
    s_rx_queue = xQueueCreateStatic(SCPI_RX_QUEUE_LEN, sizeof(char), s_rx_storage, &s_rx_queue_buf);
    uart_init(s_rx_queue);
    usb_cdc_init(s_rx_queue);
}

void scpi_server_task(void *arg) {
    (void)arg;

    SCPI_Init(&s_context, scpi_commands, &s_interface, scpi_units_def,
              "La Trinidad", "CEP", "0000", FW_VERSION_STR " " FW_BUILD_DATE,
              s_input_buffer, SCPI_INPUT_BUFFER_LEN,
              s_error_queue, SCPI_ERROR_QUEUE_LEN);

    char c;
    while (1) {
        if (xQueueReceive(s_rx_queue, &c, portMAX_DELAY) == pdPASS) {
            SCPI_Input(&s_context, &c, 1);
        }
    }
}
