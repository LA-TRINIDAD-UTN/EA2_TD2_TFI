#ifndef APP_WDG_H
#define APP_WDG_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "tasks.h"

/* =========================================================================
 * WATCHDOG INDEPENDIENTE (IWDG) CON SUPERVISIÓN DE TAREAS (§8.2)
 *
 * El IWDG corre del LSI (~40 kHz), independiente del PLL: si se cuelga el
 * reloj principal, igual resetea. Una vez arrancado no se puede parar.
 *
 * No lo recarga cada tarea por su cuenta (eso solo prueba que una tarea vive),
 * sino una tarea supervisora que recarga SOLO si todas las tareas críticas
 * marcaron latido dentro de su plazo. Así un cuelgue, un deadlock de mutex o
 * una tarea en inanición terminan en reset en vez de dejar la carga disipando
 * con la última consigna y el relé cerrado.
 *
 * Tras el reset el relé queda abierto por hardware (PB12 vuelve a entrada,
 * Q3 corta) y main latchea PROT_WDG_RESET para que el reinicio quede
 * visible y haya que reconocerlo antes de volver a habilitar la salida.
 * ========================================================================= */

/* Tiempo de IWDG: LSI/64 = 625 Hz -> 1,6 ms por cuenta. RLR 999 -> ~1,6 s */
#define WDG_IWDG_PRESCALER      4       // 0b100 = /64
#define WDG_IWDG_RELOAD         999     // ~1,6 s

#define WDG_SUPERVISOR_PERIOD_MS 100    // cada cuánto evalúa los latidos
#define WDG_TASK_TIMEOUT_MS      800    // plazo máximo sin latido de una tarea
/* Si a los 5 s del arranque alguna tarea nunca latió, el IWDG se arma igual:
 * la tarea muerta queda vencida, el tick hook anota STALL con su nombre y el
 * micro resetea. Antes quedaba funcionando sin watchdog. 5 s cubre los 2 s
 * del splash del OLED. */
#define WDG_ARM_DEADLINE_MS      5000

/* Tareas supervisadas (bits de task_id_t). SCPI no entra: es por eventos y
 * puede quedar bloqueada legítimamente esperando un comando. */
#define WDG_SUPERVISED_MASK ((1UL << TASK_LOAD) | (1UL << TASK_MEAS) | (1UL << TASK_UI) | \
                             (1UL << TASK_DISP) | (1UL << TASK_FAN) | (1UL << TASK_USB))

void     wdg_check_reset_cause(void);   // llamar en main antes del scheduler
void     wdg_kick(task_id_t id);        // la llama cada tarea supervisada en su loop
uint8_t  wdg_was_watchdog_reset(void);  // 1 si el arranque viene de un reset del IWDG
uint8_t  wdg_is_armed(void);            // 1 cuando el IWDG ya está corriendo

void wdg_task(void *arg);

/* =========================================================================
 * REGISTRO DE LA ÚLTIMA CAÍDA (DIAGnostic:CRASh?)
 *
 * Un reset del IWDG no dice por qué: tanto una tarea colgada como un
 * HardFault o un desborde de stack terminan en un loop infinito y el IWDG
 * resetea. Antes de eso se anota la causa en RAM .noinit, que sobrevive al
 * reset (no a un corte de alimentación), y al arrancar se copia para
 * reportarla por SCPI.
 *
 * - STALL: alguna tarea pasó WDG_TASK_TIMEOUT_MS sin latir. Lo detecta el
 *   tick hook (corre en la ISR del SysTick, así que funciona aunque una tarea
 *   de prioridad alta acapare la CPU) y guarda qué tareas se atrasaron, cuál
 *   estaba corriendo y su PC: si una tarea quedó girando en un while, el PC
 *   cae adentro de ese while.
 * - HARDFAULT: PC/LR del frame apilado + CFSR/HFSR/BFAR.
 * - STACK_OVF: nombre de la tarea (hook de FreeRTOS).
 *
 * El PC se traduce a función y línea con el .elf QUE ESTÁ GRABADO:
 *   arm-none-eabi-addr2line -f -e build/app.elf 0x0800xxxx
 * ========================================================================= */
typedef enum {
    WDG_CRASH_NONE = 0,
    WDG_CRASH_STALL,
    WDG_CRASH_HARDFAULT,
    WDG_CRASH_STACK_OVF
} wdg_crash_cause_t;

typedef struct {
    uint32_t magic;
    uint32_t cause;         // wdg_crash_cause_t
    uint32_t stale_mask;    // STALL: bit i = tarea task_id_t i atrasada
    uint32_t pc;
    uint32_t lr;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t bfar;
    uint32_t uptime_ms;
    char     task[configMAX_TASK_NAME_LEN];  // tarea corriendo / desbordada
} wdg_crash_log_t;

const wdg_crash_log_t *wdg_last_crash(void);    // NULL si el arranque anterior no registró nada
void wdg_log_stack_overflow(const char *task_name);

#endif /* APP_WDG_H */
