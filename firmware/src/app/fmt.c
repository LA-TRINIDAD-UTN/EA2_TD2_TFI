#include "fmt.h"

static const uint32_t s_pow10[] = { 1, 10, 100, 1000, 10000, 100000, 1000000 };

/* Dígitos de v en orden inverso en tmp; devuelve cuántos */
static size_t rev_digits(char *tmp, uint32_t v, size_t min_digits) {
    size_t n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10));
        v /= 10;
    } while (v != 0 || n < min_digits);
    return n;
}

size_t fmt_uint(char *buf, size_t size, uint32_t value) {
    if (size == 0) {
        return 0;
    }
    char tmp[10];
    size_t n = rev_digits(tmp, value, 1);
    size_t len = 0;
    while (n > 0 && len + 1 < size) {
        buf[len++] = tmp[--n];
    }
    buf[len] = '\0';
    return len;
}

size_t fmt_fixed(char *buf, size_t size, float value, uint8_t decimals) {
    if (size == 0) {
        return 0;
    }
    if (decimals > 6) {
        decimals = 6;
    }

    // NaN: ninguna comparación da verdadero
    if (!(value == value)) {
        buf[0] = '\0';
        return fmt_cat(buf, size, "nan");
    }

    int negativo = value < 0.0f;
    double a = negativo ? -(double)value : (double)value;

    // Escalado y redondeo en enteros. En double porque en float el producto
    // pierde el último dígito en los empates (39,52055 x 10^4). Hasta 4e9 entra
    // en uint32: alcanza para cualquier magnitud de este instrumento.
    double escalado = a * (double)s_pow10[decimals] + 0.5;
    if (escalado >= 4.0e9) {
        escalado = 4.0e9;
    }
    uint32_t q = (uint32_t)escalado;
    if (q == 0) {
        negativo = 0;       // sin "-0.00"
    }

    char tmp[16];
    size_t n = rev_digits(tmp, q, (size_t)decimals + 1);

    size_t len = 0;
    if (negativo && len + 1 < size) {
        buf[len++] = '-';
    }
    while (n > 0 && len + 1 < size) {
        if (n == decimals && decimals > 0) {
            buf[len++] = '.';
            if (len + 1 >= size) break;
        }
        buf[len++] = tmp[--n];
    }
    buf[len] = '\0';
    return len;
}

size_t fmt_hex32(char *buf, size_t size, uint32_t value) {
    static const char hex[] = "0123456789ABCDEF";
    size_t len = 0;
    if (size == 0) {
        return 0;
    }
    const char *pre = "0x";
    while (*pre && len + 1 < size) {
        buf[len++] = *pre++;
    }
    for (int s = 28; s >= 0 && len + 1 < size; s -= 4) {
        buf[len++] = hex[(value >> s) & 0xF];
    }
    buf[len] = '\0';
    return len;
}

size_t fmt_cat(char *dst, size_t size, const char *src) {
    size_t len = 0;
    if (size == 0) {
        return 0;
    }
    while (len < size && dst[len] != '\0') {
        len++;
    }
    if (len == size) {          // dst sin terminar: se corta
        dst[size - 1] = '\0';
        return size - 1;
    }
    while (*src && len + 1 < size) {
        dst[len++] = *src++;
    }
    dst[len] = '\0';
    return len;
}
