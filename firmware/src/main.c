#include <stdint.h>
#include <stddef.h>
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include "uartConfig/initUart.h"
#include "uartConfig/scpi_task.h"
#include "adcConfig/adc_init.h"
#include "oledConfig/oled_init.h"
#include "encoderConfig/encoder_init.h"
#include "dacConfig/dac_init.h"
#include "fanConfig/fan_init.h"
#include "wdgConfig/wdg_init.h"

//======= IMPLEMNTEAR READ Y WRITE PARA SCPI NO BLOQUEANTE LUEGO  =======

/* Tarea de telemetría reservada para etapas posteriores
void vSendTelemetryTask(void *pvParameters) {
    (void) pvParameters;

    while (1) {
        float volt = 12.0f;
        float courrent = 1.5f;
        float temp = 25.0f;
        const char* modo = "AUTO";
        uint8_t out_activo = 1;
        const char* estado = "OK";

        // sendTelemetry(volt, courrent, temp, modo, out_activo, estado);

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
*/

/////////////////////////////////////////////////////////////////////      MAIN      //////////////////////////////////////////////////////////////////

int main(void) {
    // 1. Actualizar frecuencia del reloj del sistema (72 MHz)
    SystemCoreClockUpdate();

    // Causa del último reset, antes de que algo toque RCC->CSR
    wdg_check_reset_cause();

    // 2. Inicializar periféricos (USART1 a 115200 baudios con interrupciones)
    usart1_init();

    // 3. Inicializar cola y crear tarea FreeRTOS de SCPI
    scpi_task_init();

    adc_init();
    oled_init();

    adc_task_init();
    ui_task_init();
    dac_task_init();
    fan_task_init();
    oled_task_init();
    wdg_task_init();

    // Si el arranque viene de un reset del watchdog, queda latcheado como falla:
    // la salida no se habilita hasta que se reconozca (OLED [WDG] / SCPI).
    if (wdg_was_watchdog_reset()) {
        g_protection_tripped = PROT_WDG_RESET;
    }
    
    // 4. Iniciar planificador de FreeRTOS
    vTaskStartScheduler();

    while (1) {
        // Bucle infinito en caso de error al iniciar el scheduler
    }
}

/* =========================================================================
 * HOOK DE DESBORDAMIENTO DE PILA (configCHECK_FOR_STACK_OVERFLOW = 2)
 * Si alguna tarea satura su stack, corta el relé inmediatamente y se detiene.
 * ========================================================================= */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    (void)xTask;

    // Desconectar carga abriendo el relé PB12
    GPIOB->BRR = GPIO_BRR_BR12;

    // Queda registrado para DIAGnostic:CRASh? después del reset del IWDG
    wdg_log_stack_overflow(pcTaskName);

    __disable_irq();
    while (1) {
    }
}


/* =========================================================================
 * LOCKS DE MALLOC PARA NEWLIB (configUSE_NEWLIB_REENTRANT = 1)
 * El heap de newlib (_sbrk) es uno solo para todas las tareas; _dtoa_r pide
 * memoria ahí cada vez que se formatea un float. Suspender el scheduler
 * alcanza porque ninguna ISR usa malloc ni printf.
 * ========================================================================= */
void __malloc_lock(struct _reent *r) {
    (void)r;
    vTaskSuspendAll();
}

void __malloc_unlock(struct _reent *r) {
    (void)r;
    (void)xTaskResumeAll();
}
