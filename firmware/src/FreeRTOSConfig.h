#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "stm32f1xx.h"

/*-----------------------------------------------------------
 * Application specific definitions.
 * Adjust these for your hardware and requirements.
 *----------------------------------------------------------*/

#define configUSE_PREEMPTION            1
#define configUSE_IDLE_HOOK             0
#define configUSE_TICK_HOOK             1     /* wdg: registra qué tarea dejó de latir */
#define configCPU_CLOCK_HZ              ( SystemCoreClock )   /* 72 MHz */
#define configTICK_RATE_HZ              ( ( TickType_t ) 1000 )     /* 1 ms tick */
#define configMAX_PRIORITIES            ( 5 )
#define configMINIMAL_STACK_SIZE        ( ( unsigned short ) 128 )
#define configMAX_TASK_NAME_LEN         ( 16 )
#define configUSE_16_BIT_TICKS          0
#define configIDLE_SHOULD_YIELD         1
#define configUSE_MUTEXES               1
#define configCHECK_FOR_STACK_OVERFLOW  2

/* Un struct _reent por tarea (76 B c/u). Hizo falta cuando OLED y SCPI
 * formateaban floats con snprintf: compartían el estado de _dtoa_r y un
 * desalojo a mitad de formateo terminaba en HardFault (2026-10-14). Desde la
 * 0.4 ya no se usa printf con floats y la única que llama a la libc con
 * estado (strtod) es SCPI, pero se deja por las dudas: cuesta ~600 B.
 * Los locks de malloc están en sysmem.c. */
#define configUSE_NEWLIB_REENTRANT      1

/* Co-routines */
#define configUSE_CO_ROUTINES           0
#define configMAX_CO_ROUTINE_PRIORITIES ( 2 )

/* Software timers */
#define configUSE_TIMERS                0     /* no se usan */
#define configTIMER_TASK_PRIORITY       ( 2 )
#define configTIMER_QUEUE_LENGTH        5
#define configTIMER_TASK_STACK_DEPTH    ( configMINIMAL_STACK_SIZE * 2 )

/* API functions inclusion */
#define INCLUDE_vTaskPrioritySet        1
#define INCLUDE_uxTaskPriorityGet       1
#define INCLUDE_vTaskDelete             1
#define INCLUDE_vTaskDelay              1
#define INCLUDE_vTaskDelayUntil         1
#define INCLUDE_xTaskGetSchedulerState  1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1   /* DIAGnostic:MEMory? */

#define configMAX_SYSCALL_INTERRUPT_PRIORITY    ( 5 << 4 )

/* Todo estático (tareas, colas, mutex): la RAM se ve al linkear, en el .map
 * y en arm-none-eabi-size, y no hay heap de FreeRTOS que se pueda agotar. */
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#define configSUPPORT_STATIC_ALLOCATION  1

#define configKERNEL_INTERRUPT_PRIORITY 255




#endif /* FREERTOS_CONFIG_H */
