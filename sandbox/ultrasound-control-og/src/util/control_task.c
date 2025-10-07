#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/timers.h"
#include "esp_task_wdt.h"
#include "esp_log.h"
#include "esp_system.h"
#include "driver/gpio.h"

#include "i2c/pca9536.h"
#include "i2c/pcf8574.h"
#include "i2c/mcp4019.h"
#include "i2c/i2c_helper.h"

#include "fpga/fpga_uart.h"
#include "fpga/bus/bus_cmd.h"
#include "fpga/bus/bus_queue.h"
#include "fpga/bus/bus_status.h"
#include "ultrasound/ultrasound_config.h"
#include "ultrasound/ultrasound_cmd.h"
#include "ultrasound/ultrasound_start.h"
#include "util/command_interface.h"
#include "util/gpio_config.h"

// Add at the top with other defines
#define WATCHDOG_UART_INTERVAL_MS 5000  // 5 second interval
#define LED_UPDATE_INTERVAL_MS 100  // 100ms interval
#define CANCEL_READ_DELAY_MS 100
#define SCAN_TIMEOUT_MS 10000  // 10 second timeout for scanning

static const char *TAG = "CONTROL_TASK";

// Add this variable near other state tracking variables
static TickType_t scan_start_time = 0;
static bool scanning_active = false;

// Add near the top of the file, after includes but before any function definitions
void control_send_bus_cmd(bus_cmd_t cmd);

void control_task(void *pvParams)
{
    // do some initialization
    ESP_LOGI(TAG, "Control task initialized");
    
    // initially write idle command
    bus_cmd_t cmd = BUS_CMD_WRITE_IDLE;
    if (xQueueSend(bus_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to send WRITE_IDLE command");
        vTaskDelay(pdMS_TO_TICKS(1000)); // Add delay before retry or recovery
    } else {
        ESP_LOGI(TAG, "Initiated bus_task to WRITE_IDLE");
    }

    // setup ultrasound config
    esp_err_t ret = init_ultrasound_config();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize ultrasound config: %s", esp_err_to_name(ret));
        return;
    }

    // Add timing variable after initialization
    TickType_t last_watchdog_time = xTaskGetTickCount();
    TickType_t last_led_update_time = xTaskGetTickCount();
    TickType_t last_gpio_check_time = xTaskGetTickCount();

    // create led state
    uint8_t led_state = 0x07;

    // Check some data blah blah blah
    send_command(0x1000); // attempt read adc registers

    // send_command(0x3C81); // disable bf_sync
    // send_command(0x4381); // disable echo
    // send_command(0x4481); // disable pulse

    // Add switch state tracking
    bool last_switch_state = !gpio_get_level(GPIO_SWITCH_PIN);
    bool last_button_state = !gpio_get_level(GPIO_BUTTON_PIN);

    while (1) {
        TickType_t current_time = xTaskGetTickCount();

        // Check GPIO states every 250ms
        if ((current_time - last_gpio_check_time) >= pdMS_TO_TICKS(GPIO_CHECK_INTERVAL_MS)) {
            // Read current switch and button states
            bool current_switch_state = gpio_get_level(GPIO_SWITCH_PIN);
            bool current_button_state = gpio_get_level(GPIO_BUTTON_PIN);

            // ESP_LOGI(TAG, "Switch state: %d, Button state: %d", current_switch_state, current_button_state);

            // Handle switch state change
            if (current_switch_state != last_switch_state) {
                if (!current_switch_state) {
                    // Switch turned off - send IDLE command
                    bus_cmd_t cmd = BUS_CMD_WRITE_IDLE;
                    if (xQueueSend(bus_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) {
                        ESP_LOGE(TAG, "Failed to send WRITE_IDLE command");
                    }
                    ESP_LOGI(TAG, "Switch turned off, sent IDLE command");
                    // write leds
                    pcf8574_write_LEDs(0x01);
                    // turn off high voltage
                    pca9536_set_outputs(0, 1); // HV off, LV on
                } else {
                    // Switch turned on - send CONFIG command
                    bus_cmd_t cmd = BUS_CMD_WRITE_CONFIG;
                    if (xQueueSend(bus_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) {
                        ESP_LOGE(TAG, "Failed to send WRITE_CONFIG command");
                    }
                    ESP_LOGI(TAG, "Switch turned on, sent CONFIG command");
                }
                last_switch_state = current_switch_state;
            }

            // Handle button press (detect falling edge) only if switch is ON
            if (current_switch_state && !current_button_state && last_button_state) {
                
                if (scanning_active) {
                    ESP_LOGI(TAG, "Scanning stopped!");
                    send_command(CMD_STOP_SCAN << 8);  // Send stop scan command
                    control_send_bus_cmd(BUS_CMD_READ_IDLE);  // Stop reading
                } else {
                    ret = start_ultrasound_scanning(bus_cmd_queue, bus_status_queue);
                    if (ret != ESP_OK) {
                        ESP_LOGE(TAG, "Failed to start ultrasound single scan: %s", esp_err_to_name(ret));
                    } else {
                        ESP_LOGI(TAG, "Scanning started!");
                    }
                }
            }
            
            last_button_state = current_button_state;
            last_gpio_check_time = current_time;
        }

        // Only process other operations if switch is ON
        if (last_switch_state) {
            // Check for bus status updates
            bus_status_t bus_status;
            if (xQueueReceive(bus_status_queue, &bus_status, 0) == pdTRUE) {
                switch (bus_status) {
                    case BUS_STATUS_WRITE_COMPLETE:
                        ESP_LOGI(TAG, "Beamform configuration write completed successfully");
                        send_command(CMD_FINISHED_BF_DATA << 8);  // Send success status to FPGA
                        break;
                    case BUS_STATUS_WRITE_ERROR:
                        ESP_LOGE(TAG, "Beamform configuration write failed");
                        send_command(CMD_UPDATE_BF_DATA << 8);  // Send update command to FPGA
                        break;
                    case BUS_STATUS_READING:
                        if (!scanning_active) {
                            scanning_active = true;
                            scan_start_time = current_time;
                            ESP_LOGI(TAG, "Started scan timeout tracking");
                        }
                        break;
                    case BUS_STATUS_READ_COMPLETE:
                        // ESP_LOGI(TAG, "Echo data read completed");
                        break;
                    case BUS_STATUS_READ_ERROR:
                        ESP_LOGE(TAG, "Echo data read error");
                        scanning_active = false;  // Reset scanning state
                        vTaskDelay(pdMS_TO_TICKS(CANCEL_READ_DELAY_MS));
                        break;
                    default:
                        break;
                }
            }

            // Check if it's time to reset watchdog and send UART command
            if ((current_time - last_watchdog_time) >= pdMS_TO_TICKS(WATCHDOG_UART_INTERVAL_MS)) {
                // esp_task_wdt_reset();
                // printf("Sending UART command\n");
                if (last_switch_state) {
                    send_command(0x6400); // core status
                    send_command(0x6500); // core debug
                }
                last_watchdog_time = current_time;
            }

            // Check if it's time to update LEDs
            if ((current_time - last_led_update_time) >= pdMS_TO_TICKS(LED_UPDATE_INTERVAL_MS)) {
                // Update LEDs
                pcf8574_write_LEDs(led_state);
                // shift leds (0,1,2,3,7,6,5,4)
                led_state = ((led_state & 0x10) >> 4) | ((led_state & 0xE0) >> 1) | ((led_state & 0x07) << 1) | ((led_state & 0x08) << 4);
                last_led_update_time = current_time;
            }
            
        }

        // read out uart data
        uint16_t uart_data;
        while ((uart_data = read_fpga_uart_16()) != 0xFFFF) {
            receive_command(uart_data);
        }
        
        vTaskDelay(1);
    }
}

void control_send_bus_cmd(bus_cmd_t cmd) {
    if (xQueueSend(bus_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to send command: %s", esp_err_to_name(ESP_OK));
    }
    if (cmd == BUS_CMD_READ_IDLE) {
        scanning_active = false;
    }
}