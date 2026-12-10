#ifndef APP_LOGOS_H
#define APP_LOGOS_H

#include <stdint.h>

/* Logos para la pantalla de arranque (ver tools/logos). 1 bit por píxel. */
typedef struct {
    uint8_t        w, h;
    const uint8_t *data;
} logo_t;

extern const logo_t logo_utn;
extern const logo_t logo_trinidad;

#endif /* APP_LOGOS_H */
