#ifndef APP_SCPI_CMDS_H
#define APP_SCPI_CMDS_H

#include "scpi/scpi.h"

/* Tabla de comandos (§7 de la nota). Los números salen en punto fijo, sin
 * exponente: V con 3 decimales, A con 4, W con 3, °C con 1, ohm con 3. */
extern const scpi_command_t scpi_commands[];

#endif /* APP_SCPI_CMDS_H */
