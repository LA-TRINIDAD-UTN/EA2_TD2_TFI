#ifndef SYSMEM_H
#define SYSMEM_H

#include <stdint.h>

/* Heap de newlib (malloc). Va desde el final de .bss/.noinit hasta el stack
 * de interrupciones (_estack - _Min_Stack_Size, ver el linker script).
 * Lo usa strtod al parsear números de SCPI; nada más pide memoria. */
uint32_t sysmem_heap_size(void);    // bytes disponibles en total
uint32_t sysmem_heap_peak(void);    // máximo que llegó a pedir malloc

#endif /* SYSMEM_H */
