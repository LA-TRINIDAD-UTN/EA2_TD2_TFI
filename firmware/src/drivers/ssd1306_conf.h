/**
 * Archivo de configuración para la librería SSD1306 con CMSIS (sin CubeHAL).
 */

#ifndef __SSD1306_CONF_H__
#define __SSD1306_CONF_H__

// Modo de comunicación: I2C
#define SSD1306_USE_I2C

// Dirección I2C del OLED (la mayoría usa 0x3C; si no funciona prueba 0x3D)
#define SSD1306_I2C_ADDR        (0x3C << 1)

// Dimensiones de la pantalla (128x64 por defecto para OLED 0.96")
#define SSD1306_WIDTH           128
#define SSD1306_HEIGHT          64

// Para pantallas SH1106 (típicas de 1.3"), se requiere un offset de 2 píxeles
// para centrar la imagen en su memoria de 132 columnas y eliminar ruido en el borde:
#define SSD1306_X_OFFSET        2

// Si la imagen aparece invertida o espejada, descomenta:
// #define SSD1306_MIRROR_VERT
// #define SSD1306_MIRROR_HORIZ
// #define SSD1306_INVERSE_COLOR

// Fuentes incluidas
#define SSD1306_INCLUDE_FONT_6x8
#define SSD1306_INCLUDE_FONT_7x10      // P y T en el panel
#define SSD1306_INCLUDE_FONT_11x18
// #define SSD1306_INCLUDE_FONT_16x26

#endif /* __SSD1306_CONF_H__ */
