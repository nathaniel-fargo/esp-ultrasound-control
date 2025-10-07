#ifndef LEDS_H
#define LEDS_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// define state/instruction set
typedef enum {
    LED_STATE_OFF,
    LED_STATE_ON,
    LED_STATE_CYCLE,
    LED_STATE_CUSTOM,  // Special type for custom LED patterns
    LED_STATE_ERROR
} led_state_type_t;

// Command structure that can include a custom pattern
typedef struct {
    led_state_type_t state;
    uint8_t pattern;  // Only used when state is LED_STATE_CUSTOM_OUT
} led_command_t;

// setup queue to change state of LEDs
extern QueueHandle_t led_queue;

void led_task(void *pvParameters);

#endif