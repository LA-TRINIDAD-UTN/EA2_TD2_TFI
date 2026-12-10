#ifndef DRIVERS_MCP4725_H
#define DRIVERS_MCP4725_H

#include <stdint.h>

/* DAC MCP4725 en I2C2, A0 a GND: dirección 0x60 (0xC0 desplazada).
 * VREF = VDD = 3,3 V. */
#define MCP4725_ADDR        0xC0
#define MCP4725_MAX_CODE    4095
#define MCP4725_VREF_VOLTS  3.3f

/* Escribe el código en modo rápido (sin EEPROM, sin power-down).
 * Devuelve 0 si salió bien, < 0 si el DAC no respondió. */
int mcp4725_write(uint16_t code);

#endif /* DRIVERS_MCP4725_H */
