#ifndef DRIVERS_I2C_H
#define DRIVERS_I2C_H

#include <stdint.h>
#include <stddef.h>

/* I2C2 en PB10 (SCL) / PB11 (SDA), 400 kHz. Lo comparten el OLED y el
 * MCP4725: un mutex serializa las transferencias una vez arrancado el
 * scheduler. Se puede llamar más de una vez. */
void i2c_init(void);

/* Escribe [reg][data...] al esclavo. dev_addr es la dirección de 7 bits ya
 * desplazada (0x3C -> 0x78). Devuelve 0 si salió bien, < 0 si hubo NACK,
 * timeout o el bus estaba ocupado. */
int i2c_write(uint8_t dev_addr, uint8_t reg, const uint8_t *data, size_t size);

#endif /* DRIVERS_I2C_H */
