#ifndef LED_EXAMPLES_H
#define LED_EXAMPLES_H

#include "aux/leds.h"

/**
 * @brief Example of how to send LED commands to the queue
 * 
 * This file provides examples of how to use the LED command structure
 * to control the LEDs via the queue.
 */

// Turn all LEDs off
static inline void led_all_off(void) {
    led_command_t cmd = {
        .state = LED_STATE_OFF,
        .pattern = 0x00  // Not used for this state
    };
    xQueueSend(led_queue, &cmd, portMAX_DELAY);
}

// Turn all LEDs on
static inline void led_all_on(void) {
    led_command_t cmd = {
        .state = LED_STATE_ON,
        .pattern = 0x00  // Not used for this state
    };
    xQueueSend(led_queue, &cmd, portMAX_DELAY);
}

// Start LED cycling animation
static inline void led_start_cycle(void) {
    led_command_t cmd = {
        .state = LED_STATE_CYCLE,
        .pattern = 0x00  // Not used for this state
    };
    xQueueSend(led_queue, &cmd, portMAX_DELAY);
}

// Show error pattern
static inline void led_show_error(void) {
    led_command_t cmd = {
        .state = LED_STATE_ERROR,
        .pattern = 0x00  // Not used for this state
    };
    xQueueSend(led_queue, &cmd, portMAX_DELAY);
}

// Set a custom LED pattern
static inline void led_set_custom(uint8_t pattern) {
    led_command_t cmd = {
        .state = LED_STATE_CUSTOM,
        .pattern = pattern
    };
    xQueueSend(led_queue, &cmd, portMAX_DELAY);
}

// Example: Turn on specific LEDs by position (0-7)
static inline void led_set_by_position(uint8_t led_position) {
    if (led_position < 8) {
        uint8_t pattern = (1 << led_position);
        led_set_custom(pattern);
    }
}

// Example: Turn on multiple LEDs by position
static inline void led_set_multiple(uint8_t led_positions[], size_t count) {
    uint8_t pattern = 0x00;
    
    for (size_t i = 0; i < count; i++) {
        if (led_positions[i] < 8) {
            pattern |= (1 << led_positions[i]);
        }
    }
    
    led_set_custom(pattern);
}

// Example: Create a progress bar pattern (0-8 steps)
static inline void led_progress_bar(uint8_t level) {
    if (level > 8) level = 8;
    
    uint8_t pattern = 0x00;
    
    // Fill from right to left (LSB to MSB)
    for (uint8_t i = 0; i < level; i++) {
        pattern |= (1 << i);
    }
    
    led_set_custom(pattern);
}

#endif /* LED_EXAMPLES_H */ 