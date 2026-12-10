/* =========================================================================
 * CARGA ELECTRÓNICA PROGRAMABLE - FIRMWARE
 *
 * STM32F103C8 (GD32F103C8 en la Blue Pill) + FreeRTOS, sin HAL.
 *
 *   src/board.h      mapa de pines y relé
 *   src/drivers/     periféricos: ADC, I2C, MCP4725, UART, encoder, botones, fan
 *   src/app/         tareas: load (DAC, relé, protecciones), meas, ui, display,
 *                    fan_ctrl, scpi_server + scpi_cmds, wdg
 *   third_party/     FreeRTOS, scpi-parser, ssd1306
 *
 * Las tareas, sus prioridades y stacks están en app/tasks.h.
 * ========================================================================= */
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "board.h"
#include "app/tasks.h"
#include "app/load.h"
#include "app/meas.h"
#include "app/ui.h"
#include "app/display.h"
#include "app/fan_ctrl.h"
#include "app/scpi_server.h"
#include "app/wdg.h"
#include "app/calib.h"

int main(void) {
    SystemCoreClockUpdate();

    // Causa del último reset, antes de que algo toque RCC->CSR
    wdg_check_reset_cause();

    calib_init();

    // El ADC antes que load_init, que le configura el watchdog analógico. El
    // relé arranca abierto igual: PB12 sin configurar deja a Q3 cortado.
    meas_init();
    load_init();
    ui_init();
    fan_ctrl_init();
    display_init();
    scpi_server_init();

    tasks_create_all();

    // Un arranque por reset del watchdog queda latcheado como falla: la salida
    // no se habilita hasta que se reconozca (OLED [WDG] / SCPI).
    if (wdg_was_watchdog_reset()) {
        load_protection_trip(PROT_WDG_RESET);
    }

    vTaskStartScheduler();

    while (1) {
        // No se llega: vTaskStartScheduler no vuelve
    }
}

/* configCHECK_FOR_STACK_OVERFLOW = 2: una tarea desbordó su stack. Se abre el
 * relé, se anota para DIAGnostic:CRASh? y se espera al IWDG. */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name) {
    (void)task;
    board_relay_force_open();
    wdg_log_stack_overflow(name);
    __disable_irq();
    while (1) {
    }
}
