#ifndef BUS_QUEUE_H
#define BUS_QUEUE_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "fpga/bus/bus_cmd.h"

#define BUS_QUEUE_LENGTH 10
#define BUS_QUEUE_ITEM_SIZE sizeof(bus_cmd_t)

extern QueueHandle_t bus_cmd_queue;

#endif // BUS_QUEUE_H