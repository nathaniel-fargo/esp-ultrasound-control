#ifndef CONTROL_TASK_H
#define CONTROL_TASK_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Current state of the control task
typedef enum {
    CTRL_STATE_PDN,
    CTRL_STATE_INIT,
    CTRL_STATE_IDLE,
    CTRL_STATE_SCAN_START,
    CTRL_STATE_SCAN_RUN,
    CTRL_STATE_SCAN_TRANSFER,
    CTRL_STATE_SCAN_TIMEOUT,
    CTRL_STATE_ERROR
} ctrl_state_t;

// Instructions that can be sent to change the control task state
typedef enum {
    CTRL_INST_BUTTON_PRESS,
    CTRL_INST_BF_TX_READY,
    CTRL_INST_FPGA_SCAN_STARTED,
    CTRL_INST_FPGA_SCAN_COMPLETED,
    CTRL_INST_SCAN_TRANSFER_FINISHED
    // to be added upon later
} control_instruction_t;

// Queue handle for sending instructions to other tasks
extern QueueHandle_t control_instruction_queue;

// Function prototypes
esp_err_t init_control_task(void);
void control_task(void *pvParameters);

#endif