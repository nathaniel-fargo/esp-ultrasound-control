#ifndef CONTROL_TASK_H
#define CONTROL_TASK_H

#include "freertos/FreeRTOS.h"
#include "fpga/bus/bus_cmd.h"

/**
 * @brief Main control task that handles ultrasound configuration and commands
 * 
 * @param pvParams Task parameters (unused)
 */
void control_task(void *pvParams);

/**
 * @brief Send a command to the bus command queue
 * 
 * @param cmd Bus command to send
 */
void control_send_bus_cmd(bus_cmd_t cmd);

#endif // CONTROL_TASK_H
