#ifndef I2C_H
#define I2C_H

#include <stdint.h>
#include <stddef.h>

/**
 * @brief Inicializa el periférico I2C2 en los pines PB10 (SCL) y PB11 (SDA).
 *        Velocidad configurada por defecto: 400 kHz (Modo Rápido).
 */
void i2c1_init(void);

/**
 * @brief Transmite un byte de control/registro seguido de un búfer de datos vía I2C1.
 * 
 * @param dev_addr Dirección de 7 bits desplazada (ej. 0x78 = 0x3C << 1)
 * @param reg      Byte de control (0x00 para comandos SSD1306, 0x40 para datos de pantalla)
 * @param data     Puntero a los bytes de datos
 * @param size     Cantidad de bytes a transmitir
 * @return int     0 si éxito, < 0 si hubo error o timeout
 */
int i2c1_write(uint8_t dev_addr, uint8_t reg, const uint8_t *data, size_t size);

#endif // I2C_H
