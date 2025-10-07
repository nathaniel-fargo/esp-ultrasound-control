#ifndef WRITE_BF_TASK_H
#define WRITE_BF_TASK_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// define instruction types
typedef enum {
    BF_INST_REQUEST,
    BF_INST_STOP,
    BF_INST_RESET
} bf_inst_type_t;

extern QueueHandle_t bf_queue;

void write_bf_task(void *pvParameters);

#endif