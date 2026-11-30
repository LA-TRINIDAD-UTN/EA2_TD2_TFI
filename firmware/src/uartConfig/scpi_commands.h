#ifndef SCPI_COMMANDS_H
#define SCPI_COMMANDS_H

#include "FreeRTOS.h"
#include "queue.h"
#include "scpi/scpi.h"

/* Tabla exportada con todos los comandos soportados */
extern const scpi_command_t scpi_commands[];

typedef enum {
    LOAD_MODE_CC = 0,
    LOAD_MODE_CR,
    LOAD_MODE_CP
} load_mode_t;

extern const scpi_choice_def_t load_mode_choices[];

void control_queue_init(void);

#endif /* SCPI_COMMANDS_H */
