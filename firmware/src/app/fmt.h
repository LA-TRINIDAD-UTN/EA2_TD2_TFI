#ifndef APP_FMT_H
#define APP_FMT_H

#include <stddef.h>
#include <stdint.h>

/* =========================================================================
 * FORMATEO DE NÚMEROS SIN PRINTF
 *
 * El firmware ya no linkea el printf con floats (-u _printf_float): ocupaba
 * varios KB de flash, y su _dtoa_r pide memoria con malloc en cada llamada
 * (fue la causa del HardFault del 2026-10-14). Los números se escriben en
 * punto fijo con estas funciones, que no usan el heap ni la libc.
 * ========================================================================= */

/* Escribe `value` con `decimals` decimales (0 a 6), redondeado, con signo
 * menos si hace falta y punto decimal. Siempre termina en '\0' y nunca pasa
 * de `size`. Devuelve los caracteres escritos, sin el '\0'.
 *   fmt_fixed(buf, 12, 3.14159f, 2) -> "3.14"
 *   fmt_fixed(buf, 12, -0.004f, 2)  -> "0.00"  (no "-0.00") */
size_t fmt_fixed(char *buf, size_t size, float value, uint8_t decimals);

/* Entero sin signo en decimal. Mismas garantías que fmt_fixed. */
size_t fmt_uint(char *buf, size_t size, uint32_t value);

/* Entero sin signo en hexadecimal, 8 dígitos y con "0x": "0x0800ABCD". */
size_t fmt_hex32(char *buf, size_t size, uint32_t value);

/* Agrega `src` al final de `dst` sin pasar de `size`. Devuelve el largo final. */
size_t fmt_cat(char *dst, size_t size, const char *src);

#endif /* APP_FMT_H */
