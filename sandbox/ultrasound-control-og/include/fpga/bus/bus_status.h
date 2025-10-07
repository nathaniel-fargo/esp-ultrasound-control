// bus_status.h
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef enum {
    BUS_STATUS_IDLE = 0,
    BUS_STATUS_WRITING,
    BUS_STATUS_WRITE_COMPLETE,
    BUS_STATUS_WRITE_ERROR,
    BUS_STATUS_READING,
    BUS_STATUS_READ_COMPLETE,
    BUS_STATUS_READ_ERROR
} bus_status_t;

// Queue for bus status updates
extern QueueHandle_t bus_status_queue;

// Queue length definitions
#define BUS_STATUS_QUEUE_LENGTH 5
#define BUS_STATUS_QUEUE_ITEM_SIZE sizeof(bus_status_t)