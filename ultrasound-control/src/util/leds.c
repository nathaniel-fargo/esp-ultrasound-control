#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "util/leds.h"
#include "friends/pcf8574.h"
#include "esp_log.h"

static const char *TAG = "leds";

// Create the LED queue
QueueHandle_t led_queue = NULL;

void led_task(void *pvParameters) {

    ESP_LOGI(TAG, "LED Task started");

    // Initialize the LED queue if it hasn't been created yet
    if (led_queue == NULL) {
        led_queue = xQueueCreate(10, sizeof(led_command_t));
        if (led_queue == NULL) {
            ESP_LOGE(TAG, "Failed to create LED queue");
            vTaskDelete(NULL);
            return;
        }
    }

    // Turn off all LEDs initially
    pcf8574_write_LEDs(0x00);

    led_command_t current_cmd = {
        .state = LED_STATE_OFF,
        .pattern = 0x00
    };

    uint8_t led_state = 0x03;

    TickType_t queue_timeout = pdMS_TO_TICKS(100);

    while (1) {
        
        // Check if there's a new command in the queue
        led_command_t new_cmd;
        if (xQueueReceive(led_queue, &new_cmd, queue_timeout) == pdTRUE) {
            // if (new_cmd.state != current_cmd.state || new_cmd.pattern != current_cmd.pattern) {
            //     ESP_LOGI(TAG, "Received new LED command: state=%d, pattern=0x%02x", 
            //             new_cmd.state, new_cmd.pattern);
            // }
            // Update the current command
            current_cmd = new_cmd;
        }

        // Handle the current command based on its state
        switch (current_cmd.state) {
            case LED_STATE_OFF:
                pcf8574_write_LEDs(0x00);
                queue_timeout = portMAX_DELAY;
                break;
                
            case LED_STATE_ON:
                pcf8574_write_LEDs(0xFF);
                queue_timeout = portMAX_DELAY;
                break;
                
            case LED_STATE_CUSTOM:
                pcf8574_write_LEDs(current_cmd.pattern);
                queue_timeout = portMAX_DELAY;
                break;
                
            case LED_STATE_CYCLE:
                led_state = ((led_state & 0x10) >> 4) | ((led_state & 0xE0) >> 1) | ((led_state & 0x07) << 1) | ((led_state & 0x08) << 4);

                pcf8574_write_LEDs(led_state);
                queue_timeout = pdMS_TO_TICKS(100);
                break;
                
            case LED_STATE_ERROR:
                // Blink all LEDs as an error indicator
                pcf8574_write_LEDs(0xFF);
                vTaskDelay(pdMS_TO_TICKS(500));
                pcf8574_write_LEDs(0x00);
                queue_timeout = pdMS_TO_TICKS(500);
                break;
                
            default:
                // Unknown state, turn off LEDs
                pcf8574_write_LEDs(0x00);
                queue_timeout = portMAX_DELAY;
                break;
        }
    }
}