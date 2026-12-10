#ifndef APP_SCPI_SERVER_H
#define APP_SCPI_SERVER_H

/* =========================================================================
 * SERVIDOR SCPI (tarea SCPI)
 *
 * Recibe bytes por una cola (los pone la ISR de la UART) y se los pasa al
 * intérprete de scpi-parser. Las respuestas salen por la UART. Los comandos
 * están en scpi_cmds.c.
 * ========================================================================= */
#define SCPI_RX_QUEUE_LEN       128
#define SCPI_INPUT_BUFFER_LEN   128
#define SCPI_ERROR_QUEUE_LEN    8

void scpi_server_init(void);
void scpi_server_task(void *arg);

#endif /* APP_SCPI_SERVER_H */
