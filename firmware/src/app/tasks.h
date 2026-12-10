#ifndef APP_TASKS_H
#define APP_TASKS_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/* =========================================================================
 * TAREAS DEL SISTEMA
 *
 * Todas se crean desde la tabla de tasks.c, con stack y TCB estáticos: la RAM
 * que ocupan aparece en el .map y en arm-none-eabi-size, no en el heap.
 * Prioridad y stack (en palabras de 4 B) están todos juntos acá para verlos
 * de un vistazo. DIAGnostic:MEMory? informa lo que le sobró a cada stack.
 *
 *   tarea   prio  período   qué hace
 *   LOAD     4    20 ms     consigna del DAC, protecciones, relé
 *   MEAS     3    100 ms    ADC sobremuestreado, conversión a V/A/°C
 *   SCPI     3    eventos   intérprete de comandos (UART y USB)
 *   USB      3    <= 20 ms  pila TinyUSB, pasa lo recibido a la cola de SCPI
 *   UI       2    30 ms     encoder y botones
 *   DISP     2    200 ms    pantalla OLED
 *   FAN      2    100 ms    curva del ventilador, detección de traba
 *   WDG      1    100 ms    supervisor de latidos, recarga del IWDG
 * ========================================================================= */
typedef enum {
    TASK_LOAD = 0,
    TASK_MEAS,
    TASK_UI,
    TASK_DISP,
    TASK_FAN,
    TASK_SCPI,
    TASK_USB,
    TASK_WDG,
    TASK_COUNT
} task_id_t;

#define TASK_PRIO_LOAD      (tskIDLE_PRIORITY + 4)
#define TASK_PRIO_MEAS      (tskIDLE_PRIORITY + 3)
#define TASK_PRIO_SCPI      (tskIDLE_PRIORITY + 3)
#define TASK_PRIO_USB       (tskIDLE_PRIORITY + 3)    // igual que SCPI: ninguna espera a la otra
#define TASK_PRIO_UI        (tskIDLE_PRIORITY + 2)
#define TASK_PRIO_DISP      (tskIDLE_PRIORITY + 2)
#define TASK_PRIO_FAN       (tskIDLE_PRIORITY + 2)
#define TASK_PRIO_WDG       (tskIDLE_PRIORITY + 1)

/* Mismos valores que antes del refactor. Recortar con lo que informe
 * DIAGnostic:MEMory? después de una corrida larga, dejando margen. */
#define TASK_STACK_LOAD     192
#define TASK_STACK_MEAS     256
#define TASK_STACK_UI       256
#define TASK_STACK_DISP     256
#define TASK_STACK_FAN      192
#define TASK_STACK_SCPI     512
#define TASK_STACK_USB      256     // tud_task + descriptores + 64 B de rx
#define TASK_STACK_WDG      96

void         tasks_create_all(void);
TaskHandle_t task_handle(task_id_t id);
const char  *task_name(task_id_t id);
uint32_t     task_stack_size_bytes(task_id_t id);
uint32_t     task_stack_free_bytes(task_id_t id);   // mínimo histórico libre

#endif /* APP_TASKS_H */
