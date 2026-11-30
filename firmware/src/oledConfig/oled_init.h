#ifndef OLED_INIT_H
#define OLED_INIT_H

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "adc_init.h"

void oled_init(void);
void oled_task_init(void);

extern QueueHandle_t xQueueMediciones;

#endif

