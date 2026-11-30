#ifndef ENCODER_INIT_H
#define ENCODER_INIT_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "scpi_commands.h"

/* Campos navegables con el botón Desplazamiento */
/* Cuentas del timer por muesca física del encoder. En modo x4 un EC11 "de 4
 * cuentas" da 4, pero hay variantes que dan 2: con el divisor equivocado las
 * muescas sueltas no llegan al umbral y se pierden pasos. Medir con
 * DIAGnostic:ENCoder? girando 10 muescas y poner el valor real. */
#define ENCODER_COUNTS_PER_DETENT   4

/* Pasos de edición por modo: el índice 0 es el dígito menos significativo, que
 * es el que usa el encoder fuera del modo edición. */
/* Timeout de edición: si no hay actividad, se CANCELA y se restauran las
 * consignas que había al entrar. Cancelar y no confirmar es a propósito: un
 * timeout que aplicara lo que quedó a medio tipear le manda a la carga una
 * consigna que nadie confirmó. */
#define UI_EDIT_TIMEOUT_MS  15000

/* En remoto, mantener DESP apretado este tiempo fuerza el paso a local, como la
 * tecla LOCAL de un instrumento: el panel nunca queda bloqueado sin salida si la
 * PC se colgó o se desconectó sin mandar SYSTem:LOCal. */
#define UI_LOCAL_HOLD_MS    2000

#define PASOS_POR_MODO  3
typedef struct {
    float       paso;
    const char *etiqueta;
} PasoEdicion_t;
extern const PasoEdicion_t ui_pasos[3][PASOS_POR_MODO];

typedef enum {
    CAMPO_MODO = 0,     // Selección de modo (CC, CR, CP)
    CAMPO_SETPOINT      // Ajuste del valor de consigna
} CampoSeleccionado_t;

/* Estado global de la interfaz de usuario */
typedef struct {
    load_mode_t modo;           // Modo activo (CC, CR, CP)
    float setpoint_corriente;   // Consigna en CC (0.0 a 5.0 A)
    float setpoint_resistencia; // Consigna en CR (1.0 a 1000.0 ohm)
    float setpoint_potencia;    // Consigna en CP (0.0 a 60.0 W)
    uint8_t salida_activa;      // 0 = OFF (relé abierto), 1 = ON (relé cerrado)
    CampoSeleccionado_t cursor; // Dónde apunta el cursor de la pantalla
    uint8_t modo_edicion;       // 0 = Navegación, 1 = Modo edición activo
    uint8_t paso_idx;           // Índice en ui_pasos[]: qué dígito mueve el encoder
} UI_State_t;

/* Control remoto (SYSTem:REMote / SYSTem:LOCal). En remoto el panel no cambia
 * modo ni consignas: el encoder, DESP y OK se ignoran, y ON/OFF sólo apaga
 * (siempre tiene que poder cortarse a mano). */
extern volatile uint8_t g_ui_remoto;

/* Pide a ui_task que cancele una edición en curso (lo usa *RST). */
void ui_cancelar_edicion(void);

/* Colas compartidas */
extern QueueHandle_t xQueueUIState;
extern QueueHandle_t xQueueSetPointCourrent;
extern TaskHandle_t xUITaskHandle;

/* Inicializaciones de hardware */
void Encoder_TIM4_Init(void);
void Buttons_Init(void);

/* Lectura de bajo nivel del encoder */
int16_t Encoder_GetDeltaClicks(void);
int16_t Encoder_GetRawCount(void);
int32_t Encoder_Read(void);

/* Tarea y ciclo de vida de la UI */
void vUITask(void *pvParameters);
void ui_task_init(void);

#endif // ENCODER_INIT_H