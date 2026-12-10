#include "tasks.h"
#include "load.h"
#include "meas.h"
#include "ui.h"
#include "display.h"
#include "fan_ctrl.h"
#include "scpi_server.h"
#include "wdg.h"
#include "drivers/usb_cdc.h"

typedef struct {
    TaskFunction_t fn;
    const char    *name;
    uint32_t       stack_words;
    UBaseType_t    prio;
    StackType_t   *stack;
    StaticTask_t  *tcb;
} task_def_t;

#define TASK_MEM(n, words) \
    static StackType_t s_stack_##n[words]; \
    static StaticTask_t s_tcb_##n

TASK_MEM(load, TASK_STACK_LOAD);
TASK_MEM(meas, TASK_STACK_MEAS);
TASK_MEM(ui,   TASK_STACK_UI);
TASK_MEM(disp, TASK_STACK_DISP);
TASK_MEM(fan,  TASK_STACK_FAN);
TASK_MEM(scpi, TASK_STACK_SCPI);
TASK_MEM(usb,  TASK_STACK_USB);
TASK_MEM(wdg,  TASK_STACK_WDG);

#define TASK_DEF(n, f, nombre, prio, words) \
    { (f), (nombre), (words), (prio), s_stack_##n, &s_tcb_##n }

static const task_def_t s_tasks[TASK_COUNT] = {
    [TASK_LOAD] = TASK_DEF(load, load_task,        "LOAD", TASK_PRIO_LOAD, TASK_STACK_LOAD),
    [TASK_MEAS] = TASK_DEF(meas, meas_task,        "MEAS", TASK_PRIO_MEAS, TASK_STACK_MEAS),
    [TASK_UI]   = TASK_DEF(ui,   ui_task,          "UI",   TASK_PRIO_UI,   TASK_STACK_UI),
    [TASK_DISP] = TASK_DEF(disp, display_task,     "DISP", TASK_PRIO_DISP, TASK_STACK_DISP),
    [TASK_FAN]  = TASK_DEF(fan,  fan_ctrl_task,    "FAN",  TASK_PRIO_FAN,  TASK_STACK_FAN),
    [TASK_SCPI] = TASK_DEF(scpi, scpi_server_task, "SCPI", TASK_PRIO_SCPI, TASK_STACK_SCPI),
    [TASK_USB]  = TASK_DEF(usb,  usb_task,         "USB",  TASK_PRIO_USB,  TASK_STACK_USB),
    [TASK_WDG]  = TASK_DEF(wdg,  wdg_task,         "WDG",  TASK_PRIO_WDG,  TASK_STACK_WDG),
};

static TaskHandle_t s_handles[TASK_COUNT];

void tasks_create_all(void) {
    for (int i = 0; i < TASK_COUNT; i++) {
        const task_def_t *t = &s_tasks[i];
        s_handles[i] = xTaskCreateStatic(t->fn, t->name, t->stack_words, NULL,
                                         t->prio, t->stack, t->tcb);
    }
}

TaskHandle_t task_handle(task_id_t id) {
    return (id < TASK_COUNT) ? s_handles[id] : NULL;
}

const char *task_name(task_id_t id) {
    return (id < TASK_COUNT) ? s_tasks[id].name : "?";
}

uint32_t task_stack_size_bytes(task_id_t id) {
    return (id < TASK_COUNT) ? s_tasks[id].stack_words * sizeof(StackType_t) : 0;
}

uint32_t task_stack_free_bytes(task_id_t id) {
    if (id >= TASK_COUNT || s_handles[id] == NULL) {
        return 0;
    }
    return (uint32_t)uxTaskGetStackHighWaterMark(s_handles[id]) * sizeof(StackType_t);
}

/* Memoria de la tarea idle (obligatoria con configSUPPORT_STATIC_ALLOCATION) */
void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack, uint32_t *words) {
    static StaticTask_t s_idle_tcb;
    static StackType_t  s_idle_stack[configMINIMAL_STACK_SIZE];
    *tcb   = &s_idle_tcb;
    *stack = s_idle_stack;
    *words = configMINIMAL_STACK_SIZE;
}
