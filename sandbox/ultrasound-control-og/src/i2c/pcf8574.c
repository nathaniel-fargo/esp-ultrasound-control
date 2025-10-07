#include "i2c/i2c_helper.h"
#include "esp_err.h"
#include <stdint.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PCF8574_ADDRESS 0x20 // 7-bit address for PCF8574 (0100000)

esp_err_t pcf8574_write_LEDs(uint8_t data) {
    // Send the byte to the PCF8574
    esp_err_t ret;
    ret = i2c_send_byte(PCF8574_ADDRESS, data);
    return ret;
}

// Function for PWM-like brightness effect with error checking
esp_err_t pwm_effect(uint8_t led_pattern, int brightness_steps, int pwm_period_ms) {
    esp_err_t ret;
    // const int step_delay_ms = pwm_period_ms / brightness_steps;

    // Gradually increase brightness
    for (int step = 0; step <= brightness_steps; step++) {
        int on_time = (step * pwm_period_ms) / brightness_steps;
        int off_time = pwm_period_ms - on_time;

        // Turn on LEDs for "on_time"
        ret = pcf8574_write_LEDs(led_pattern);
        if (ret != ESP_OK) return ret;
        vTaskDelay(pdMS_TO_TICKS(on_time));

        // Turn off LEDs for "off_time"
        ret = pcf8574_write_LEDs(0x00);
        if (ret != ESP_OK) return ret;
        vTaskDelay(pdMS_TO_TICKS(off_time));
    }

    // Gradually decrease brightness
    for (int step = brightness_steps; step >= 0; step--) {
        int on_time = (step * pwm_period_ms) / brightness_steps;
        int off_time = pwm_period_ms - on_time;

        // Turn on LEDs for "on_time"
        ret = pcf8574_write_LEDs(led_pattern);
        if (ret != ESP_OK) return ret;
        vTaskDelay(pdMS_TO_TICKS(on_time));

        // Turn off LEDs for "off_time"
        ret = pcf8574_write_LEDs(0x00);
        if (ret != ESP_OK) return ret;
        vTaskDelay(pdMS_TO_TICKS(off_time));
    }

    return ESP_OK; // Return success if no errors occurred
}

esp_err_t pcf8574_LED_animation() {
    uint8_t patterns[] = {
        0b00000001, // LED 0
        0b00000010, // LED 1
        0b00000100, // LED 2
        0b00001000, // LED 3
        0b00010000, // LED 4
        0b00100000, // LED 5
        0b01000000, // LED 6
        0b10000000  // LED 7
    };

    esp_err_t ret;
    while (1) {
        // Wave animation
        for (int i = 0; i < 8; i++) {
            // Turn on each LED with a PWM effect
            ret = pwm_effect(patterns[i], 20, 20); // 20 steps with 20 ms per step
            if (ret != ESP_OK) return ret;
        }
    }

    // never get here but that's ok
    return ESP_OK;
}