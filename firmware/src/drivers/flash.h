#ifndef DRIVERS_FLASH_H
#define DRIVERS_FLASH_H

#include <stdint.h>
#include <stddef.h>

/* Escritura de la flash interna (FPEC). Páginas de 1 KB en el F103C8 y en el
 * GD32F103C8. Mientras se borra o programa, la CPU se frena en cada lectura de
 * flash (código incluido): borrar una página la para unos 20-40 ms. Quien llame
 * tiene que asegurarse de que eso no importe (salida apagada). */
#define FLASH_PAGE_SIZE     1024u

/* Borra la página que empieza en addr (alineada a 1 KB). 0 si salió bien. */
int flash_erase_page(uint32_t addr);

/* Programa len bytes (par) en addr (par, ya borrado) y verifica. 0 si salió bien. */
int flash_program(uint32_t addr, const void *data, size_t len);

#endif /* DRIVERS_FLASH_H */
