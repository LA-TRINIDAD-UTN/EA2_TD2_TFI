#include <errno.h>
#include <stddef.h>
#include "sysmem.h"
#include "FreeRTOS.h"
#include "task.h"

/* Símbolos del linker script: su DIRECCIÓN es el valor */
extern uint8_t end;
extern uint8_t _estack;
extern uint8_t _Min_Stack_Size;

static uint8_t *s_brk = NULL;

static uint8_t *heap_limit(void) {
    return &_estack - (uint32_t)&_Min_Stack_Size;
}

/* Reemplaza al _sbrk de libnosys, que crece sin límite y termina pisando el
 * stack de interrupciones sin avisar. Éste devuelve ENOMEM y malloc da NULL. */
void *_sbrk(ptrdiff_t incr) {
    if (s_brk == NULL) {
        s_brk = &end;
    }
    uint8_t *prev = s_brk;
    if (incr > 0 && (size_t)incr > (size_t)(heap_limit() - s_brk)) {
        errno = ENOMEM;
        return (void *)-1;
    }
    s_brk += incr;
    return prev;
}

uint32_t sysmem_heap_size(void) {
    return (uint32_t)(heap_limit() - &end);
}

uint32_t sysmem_heap_peak(void) {
    return (s_brk == NULL) ? 0 : (uint32_t)(s_brk - &end);
}

/* =========================================================================
 * LOCKS DE MALLOC (configUSE_NEWLIB_REENTRANT = 1)
 * El heap de newlib es uno solo para todas las tareas. Suspender el scheduler
 * alcanza porque ninguna ISR usa malloc.
 * ========================================================================= */
void __malloc_lock(struct _reent *r) {
    (void)r;
    vTaskSuspendAll();
}

void __malloc_unlock(struct _reent *r) {
    (void)r;
    (void)xTaskResumeAll();
}

/* =========================================================================
 * assert() de la libc (lo usa strtod internamente). El de newlib imprime con
 * fprintf, que arrastra todo stdio para un mensaje que nadie lee. Acá se
 * provoca una excepción: el HardFault abre el relé y deja el PC en
 * DIAGnostic:CRASh?.
 * ========================================================================= */
void __assert_func(const char *file, int line, const char *func, const char *expr) {
    (void)file; (void)line; (void)func; (void)expr;
    __builtin_trap();
}
