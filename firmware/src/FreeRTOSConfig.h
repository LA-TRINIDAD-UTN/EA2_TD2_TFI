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
#define configTOTAL_HEAP_SIZE           ( ( size_t ) ( 13 * 1024 ) ) /* 13 KB heap */
#define configMAX_TASK_NAME_LEN         ( 16 )
#define configUSE_16_BIT_TICKS          0
#define configIDLE_SHOULD_YIELD         1
#define configUSE_MUTEXES               1
#define configCHECK_FOR_STACK_OVERFLOW  2

/* Un struct _reent por tarea (76 B c/u). Sin esto, OLED (snprintf "%.2f") y
 * SCPI (snprintf "%g" en SCPI_ResultFloat) comparten el estado global de
 * _dtoa_r y su lista de Bigints: si SCPI desaloja a OLED a mitad de un
 * formateo, la lista queda corrupta -> HardFault -> reset del IWDG.
 * Los locks de malloc que pide newlib están en main.c. */
#define configUSE_NEWLIB_REENTRANT      1

/* Co-routines */
#define configUSE_CO_ROUTINES           0
#define configMAX_CO_ROUTINE_PRIORITIES ( 2 )

/* Software timers */
#define configUSE_TIMERS                0     /* no se usan; libera 1 KB de heap para los _reent */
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

#define configMAX_SYSCALL_INTERRUPT_PRIORITY    ( 5 << 4 )

/* Memoria dinámica */
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configSUPPORT_STATIC_ALLOCATION  0

#define configKERNEL_INTERRUPT_PRIORITY 255




#endif /* FREERTOS_CONFIG_H */
