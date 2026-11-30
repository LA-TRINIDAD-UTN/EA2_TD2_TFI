#include "wdg_init.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"

static volatile TickType_t s_last_kick[WDG_TASK_COUNT];
static volatile uint32_t   s_seen_mask = 0;     // tareas que ya latieron al menos una vez
static volatile uint8_t    s_wdg_reset = 0;
static volatile uint8_t    s_armed = 0;

#define WDG_ALL_SEEN    ((1UL << WDG_TASK_COUNT) - 1UL)
#define WDG_CRASH_MAGIC 0xC4A5B10Cu

/* El de .noinit lo escribe la corrida actual; s_last_crash es la copia de la
 * corrida anterior que se reporta por SCPI. */
static wdg_crash_log_t s_crash_noinit __attribute__((section(".noinit")));
static wdg_crash_log_t s_last_crash;
static uint8_t         s_has_last_crash = 0;

static const char *const s_task_names[WDG_TASK_COUNT] = {
    [WDG_TASK_ADC]  = "ADC",
    [WDG_TASK_DAC]  = "DAC",
    [WDG_TASK_UI]   = "UI",
    [WDG_TASK_FAN]  = "FAN",
    [WDG_TASK_OLED] = "OLED",
};

const char *wdg_task_name(wdg_task_id_t id) {
    // Sin nombre cargado (tarea agregada al enum y no acá): "?" en vez de NULL
    return (id < WDG_TASK_COUNT && s_task_names[id] != NULL) ? s_task_names[id] : "?";
}

const wdg_crash_log_t *wdg_last_crash(void) {
    return s_has_last_crash ? &s_last_crash : NULL;
}

/* Solo se anota la PRIMERA causa: un STALL puede terminar en HardFault o al
 * revés, y lo que importa es lo que pasó primero. */
static wdg_crash_log_t *crash_slot(void) {
    if (s_crash_noinit.magic == WDG_CRASH_MAGIC) {
        return NULL;
    }
    return &s_crash_noinit;
}

static void crash_copy_name(char *dst, const char *src) {
    uint32_t i = 0;
    if (src != NULL) {
        for (; i < configMAX_TASK_NAME_LEN - 1 && src[i] != '\0'; i++) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

/* =========================================================================
 * CAUSA DEL ÚLTIMO RESET (se lee antes de arrancar el scheduler)
 * ========================================================================= */
void wdg_check_reset_cause(void) {
    uint32_t csr = RCC->CSR;

    if (csr & RCC_CSR_IWDGRSTF) {
        s_wdg_reset = 1;
    }

    // Tras un power-on la RAM es basura aunque el magic coincida de casualidad
    if (!(csr & RCC_CSR_PORRSTF) && s_crash_noinit.magic == WDG_CRASH_MAGIC) {
        s_last_crash = s_crash_noinit;
        s_has_last_crash = 1;
    }
    s_crash_noinit.magic = 0;   // libre para la corrida actual

    RCC->CSR |= RCC_CSR_RMVF;   // limpiar banderas de reset

    // Con el debugger en halt, congelar el IWDG para que no resetee en breakpoints
    DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP;
}

uint8_t wdg_was_watchdog_reset(void) { return s_wdg_reset; }
uint8_t wdg_is_armed(void)           { return s_armed; }

void wdg_kick(wdg_task_id_t id) {
    if (id < WDG_TASK_COUNT) {
        s_last_kick[id] = xTaskGetTickCount();
        s_seen_mask |= (1UL << id);
    }
}

/* =========================================================================
 * ARRANQUE DEL IWDG (irreversible)
 * ========================================================================= */
static void wdg_start(void) {
    IWDG->KR  = 0x5555;             // habilitar escritura de PR/RLR
    IWDG->PR  = WDG_IWDG_PRESCALER;
    IWDG->RLR = WDG_IWDG_RELOAD;
    IWDG->KR  = 0xAAAA;             // recargar
    IWDG->KR  = 0xCCCC;             // arrancar
    s_armed = 1;
}

/* =========================================================================
 * TAREA SUPERVISORA (vTaskWdg)
 *
 * Prioridad mínima a propósito: si una tarea de mayor prioridad monopoliza la
 * CPU, esta no corre, no recarga y el IWDG resetea. Eso es justamente lo que
 * se quiere detectar.
 * ========================================================================= */
void vTaskWdg(void *pvParameters) {
    (void) pvParameters;

    TickType_t xLastWakeTime = xTaskGetTickCount();

    for (wdg_task_id_t i = 0; i < WDG_TASK_COUNT; i++) {
        s_last_kick[i] = xLastWakeTime;
    }

    while (1) {
        // 1. El IWDG arranca recién cuando todas las tareas dieron señal de vida.
        // El splash del OLED tarda 2 s, más que el timeout: armarlo en main
        // provocaría un reset en el arranque.
        if (!s_armed) {
            if (s_seen_mask == WDG_ALL_SEEN) {
                wdg_start();
            }
            vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(WDG_SUPERVISOR_PERIOD_MS));
            continue;
        }

        // 2. Recargar solo si TODAS las tareas latieron dentro del plazo
        TickType_t ahora = xTaskGetTickCount();
        uint8_t todas_vivas = 1;

        for (wdg_task_id_t i = 0; i < WDG_TASK_COUNT; i++) {
            if ((ahora - s_last_kick[i]) > pdMS_TO_TICKS(WDG_TASK_TIMEOUT_MS)) {
                todas_vivas = 0;
                break;
            }
        }

        if (todas_vivas) {
            IWDG->KR = 0xAAAA;
        }
        // Si no, no se recarga: el IWDG resetea el micro en <= 1,6 s y el relé
        // se abre solo. No se intenta "arreglar" el estado desde acá.

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(WDG_SUPERVISOR_PERIOD_MS));
    }
}

/* =========================================================================
 * TICK HOOK: detección de STALL (ISR del SysTick, cada 1 ms)
 *
 * Mismo criterio que el supervisor, pero desde la ISR: si una tarea de
 * prioridad alta queda girando, vTaskWdg (prioridad 1) no corre y no podría
 * anotar nada. El PC sale del frame que apiló el hardware en la PSP de la
 * tarea interrumpida.
 * ========================================================================= */
void vApplicationTickHook(void) {
    if (!s_armed) {
        return;
    }

    TickType_t ahora = xTaskGetTickCountFromISR();
    uint32_t stale = 0;

    for (wdg_task_id_t i = 0; i < WDG_TASK_COUNT; i++) {
        if ((ahora - s_last_kick[i]) > pdMS_TO_TICKS(WDG_TASK_TIMEOUT_MS)) {
            stale |= (1UL << i);
        }
    }
    if (stale == 0) {
        return;
    }

    wdg_crash_log_t *log = crash_slot();
    if (log == NULL) {
        return;
    }

    uint32_t *frame = (uint32_t *)__get_PSP();
    log->cause      = WDG_CRASH_STALL;
    log->stale_mask = stale;
    log->pc         = frame[6];
    log->lr         = frame[5];
    log->cfsr = log->hfsr = log->bfar = 0;
    log->uptime_ms  = (uint32_t)ahora * portTICK_PERIOD_MS;
    crash_copy_name(log->task, pcTaskGetName(NULL));
    log->magic      = WDG_CRASH_MAGIC;
}

void wdg_log_stack_overflow(const char *task_name) {
    wdg_crash_log_t *log = crash_slot();
    if (log == NULL) {
        return;
    }
    log->cause      = WDG_CRASH_STACK_OVF;
    log->stale_mask = 0;
    log->pc = log->lr = log->cfsr = log->hfsr = log->bfar = 0;
    log->uptime_ms  = (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS;
    crash_copy_name(log->task, task_name);
    log->magic      = WDG_CRASH_MAGIC;
}

/* =========================================================================
 * HARDFAULT (reemplaza al Default_Handler débil del startup)
 *
 * Anota el frame, abre el relé y se queda en un loop: el IWDG resetea en
 * <= 1,6 s, igual que antes, pero ahora queda registrado dónde fue.
 * BusFault/MemManage/UsageFault no están habilitados y escalan acá.
 * ========================================================================= */
/* "used": solo la llama el assembler de HardFault_Handler, que el compilador
 * no ve; con LTO (rama usb-cdc) sin esto la descarta y el link falla. */
__attribute__((used)) void wdg_hardfault_c(uint32_t *frame) {
    GPIOB->BRR = GPIO_BRR_BR12;     // relé abierto antes que nada

    wdg_crash_log_t *log = crash_slot();
    if (log != NULL) {
        log->cause      = WDG_CRASH_HARDFAULT;
        log->stale_mask = 0;
        log->pc         = frame[6];
        log->lr         = frame[5];
        log->cfsr       = SCB->CFSR;
        log->hfsr       = SCB->HFSR;
        log->bfar       = SCB->BFAR;
        log->uptime_ms  = (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS;
        log->task[0]    = '\0';
        log->magic      = WDG_CRASH_MAGIC;
        // El nombre al final: si el TCB está roto y esto vuelve a fallar, lo
        // de arriba ya quedó guardado
        crash_copy_name(log->task, pcTaskGetName(NULL));
    }

    while (1) {
    }
}

__attribute__((naked)) void HardFault_Handler(void) {
    __asm volatile (
        "tst   lr, #4          \n"   // bit 2 de EXC_RETURN: 0 = MSP, 1 = PSP
        "ite   eq              \n"
        "mrseq r0, msp         \n"
        "mrsne r0, psp         \n"
        "b     wdg_hardfault_c \n"
    );
}

void wdg_task_init(void) {
    // Prioridad 1: por encima de idle (para que corra) y por debajo de todo lo demás
    xTaskCreate(vTaskWdg, "wdg_task", 96, NULL, tskIDLE_PRIORITY + 1, NULL);
}
