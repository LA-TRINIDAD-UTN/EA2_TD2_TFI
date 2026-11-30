#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "scpi/scpi.h"
#include "scpi_commands.h"
#include "initUart.h"
#include "scpi_task.h"
#include "fw_version.h"
#include "stm32f1xx.h"
#include "encoder_init.h"

/* Definición de la cola compartida con la ISR de USART1 */
QueueHandle_t xRxQueue = NULL;



// buffer y configuraciones necesarias para recibir comandos SCPI
#define SCPI_INPUT_BUFFER_LENGTH 128
static char scpi_input_buffer[SCPI_INPUT_BUFFER_LENGTH];

// cola de errores para SCPI
#define SCPI_ERROR_QUEUE_SIZE 8
static scpi_error_t scpi_error_queue_data[SCPI_ERROR_QUEUE_SIZE];

// Estructura de contexto SCPI
static scpi_t scpi_context;

// Limpia la salida
static scpi_result_t SCPI_Flush(scpi_t * context) 
{ 
    (void)context; 
    return SCPI_RES_OK; 
}

// Envia los datos por uart luego de que entra el comando a scpi
static size_t SCPI_Write(scpi_t * context, const char * data, size_t len) 
{
    (void)context;
    for (size_t i = 0; i < len; i++) {
        usart1_send_char(data[i]);
    }
    return len;
}

// Callback de error: la librería ya dejó el error en su cola, y ahí se queda
// hasta que la PC lo lea con SYSTem:ERRor?. Antes se imprimía "Error: N" por la
// UART y se vaciaba la cola: SYST:ERR? devolvía siempre 0 y aparecían líneas que
// nadie había pedido, mezcladas con las respuestas de las consultas.
static int SCPI_Error(scpi_t * context, int_fast16_t err)
{
    (void)context;
    (void)err;
    return 0;
}

// Callback de reset (*RST): salida apagada con corte en frío, modo CC y
// consignas en su valor de arranque. Una protección latcheada NO se borra: para
// eso está OUTPut:PROTection:CLEar. El estado remoto/local tampoco cambia.
static scpi_result_t SCPI_Reset(scpi_t * context)
{
    (void)context;
    UI_State_t ui;
    ui_cancelar_edicion();
    if (xQueueUIState != NULL && xQueuePeek(xQueueUIState, &ui, 0) == pdPASS) {
        ui.salida_activa = 0;
        ui.modo = LOAD_MODE_CC;
        ui.setpoint_corriente = 0.0f;
        ui.setpoint_resistencia = 10.0f;
        ui.setpoint_potencia = 0.0f;
        ui.modo_edicion = 0;                // el DAC toma las consignas nuevas ya
        xQueueOverwrite(xQueueUIState, &ui);
        vTaskDelay(pdMS_TO_TICKS(50));      // corte en frío: el DAC pone 0 A en <= 20 ms
    }
    GPIOB->BRR = GPIO_BRR_BR12;             // recién ahora, abrir el relé
    return SCPI_RES_OK;
}

// Empaquetado de punteros a funciones para entregárselos a la librería SCPI
static scpi_interface_t scpi_interface = {
    .error   = SCPI_Error,
    .write   = SCPI_Write,
    .control = NULL, // No se requiere control para UART básica
    .flush   = SCPI_Flush,
    .reset   = SCPI_Reset,
};

////////////////////////// TAREA FREERTOS PARA SCPI //////////////////////////

static void vTaskSCPI(void *pvParameters) {
    (void) pvParameters;
    char c;

    SCPI_Init(&scpi_context,
              scpi_commands, 
              &scpi_interface, 
              scpi_units_def,
              "Trinidad", "LEP", "0000", FW_VERSION_STR " " FW_BUILD_DATE,
              scpi_input_buffer,
              SCPI_INPUT_BUFFER_LENGTH, 
              scpi_error_queue_data, 
              SCPI_ERROR_QUEUE_SIZE);

    while (1) {
        if (xQueueReceive(xRxQueue, &c, portMAX_DELAY) == pdPASS) {
            SCPI_Input(&scpi_context, &c, 1);
        }
    }
}

void scpi_task_init(void) {
    control_queue_init();
    xRxQueue = xQueueCreate(RX_QUEUE_SIZE, sizeof(char));
    
    xTaskCreate(vTaskSCPI, "SCPI_Task", 512, NULL, tskIDLE_PRIORITY + 3, NULL);
}