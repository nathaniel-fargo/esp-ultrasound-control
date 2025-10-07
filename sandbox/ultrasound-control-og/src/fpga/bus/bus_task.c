#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/dedic_gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "fpga/bus/bus_gpio.h"
#include "fpga/bus/bus_cmd.h"
#include "fpga/bus/bus_write_bf_config.h"
#include "fpga/bus/bus_read_echo.h"
#include "fpga/bus/bus_queue.h"
#include "fpga/bus/bus_status.h"
#include "fpga/bus/bus_utils.h"

// B[0..7] -> D[0..7]
// B[8] -> SEN
// A[0] -> CLK
// A[1] -> OE
// A[2..3] -> UART

// Tag for logging
static const char *TAG_BUS = "BUS_TASK";

// Handles for GPIO bundles
dedic_gpio_bundle_handle_t data_bundle = NULL;

// Masks for data and clock bundles
static uint8_t data_out_mask = 0xFF;
static uint8_t data_in_mask = 0xFF;

// Function Prototypes
static void gpio_bundle_init(void);
static void gpio_bundle_deinit(void);
static void gpio_set_input_mode(bool input_mode);

// false = output enabled, true = input enabled
static bool bus_oe_b_state = false;
static bool bus_gpio_init_done = false;

typedef enum {
    BUS_TASK_IDLE = 0,
    BUS_TASK_WRITE_START,    // Initial state when starting write operation
    BUS_TASK_WRITE_CONFIG,   // Active writing state
    BUS_TASK_WRITE_IDLE,     // Paused writing state
    BUS_TASK_READ_DATA       // Reading echo data
} bus_task_state_t;

static bus_task_state_t bus_task_state = BUS_TASK_IDLE;

// Define buffer for echo data - increase size for better throughput
#define ECHO_BUFFER_SIZE (4096 * 32)  // Increased to 128KB for better buffering
static uint8_t echo_buffer[ECHO_BUFFER_SIZE] __attribute__((aligned(32)));  // Align to cache line for better performance

// Maximum retries before going to IDLE state
#define MAX_READ_RETRIES 32 // Changed from 32 to 8
static uint8_t read_retry_count = 0;

#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define INITIAL_RETRY_DELAY_MS 10
#define MAX_RETRY_BACKOFF 6  // 2^6 * 10ms = 640ms max delay

// take in command and switch state, with input for timeout delay
void bus_task_check_cmd(TickType_t timeout_delay) {
    bus_cmd_t cmd;

    // Check for any commands from the control_task
    if (xQueueReceive(bus_cmd_queue, &cmd, timeout_delay)) {

        bus_task_state_t old_bus_task_state = bus_task_state;
        
        switch (cmd) {
            case BUS_CMD_WRITE_CONFIG:
                if (bus_task_state == BUS_TASK_IDLE) {
                    ESP_LOGI(TAG_BUS, "Handling WRITE_CONFIG command");
                    bus_task_state = BUS_TASK_WRITE_START;
                } else {
                    ESP_LOGI(TAG_BUS, "Handling WRITE_CONFIG command in non-IDLE state");
                    bus_task_state = BUS_TASK_WRITE_CONFIG;
                }
                break;
            case BUS_CMD_WRITE_IDLE:
                if (bus_task_state != BUS_TASK_IDLE) {
                    ESP_LOGI(TAG_BUS, "Handling WRITE_IDLE command");
                    bus_task_state = BUS_TASK_IDLE;
                }
                break;
            case BUS_CMD_READ_IDLE:
                // Only stop if we're in a read state
                if (bus_task_state == BUS_TASK_READ_DATA) {
                    ESP_LOGI(TAG_BUS, "Handling READ_IDLE command");
                    bus_task_state = BUS_TASK_IDLE;
                }
                break;
            case BUS_CMD_READ_DATA:
                if (bus_task_state == BUS_TASK_IDLE) {
                    ESP_LOGI(TAG_BUS, "Handling READ_DATA command");
                    bus_task_state = BUS_TASK_READ_DATA;
                }
                break;
            default:
                ESP_LOGW(TAG_BUS, "Received unknown command: %d", cmd);
                break;
        }
        if (old_bus_task_state != bus_task_state) {
            ESP_LOGI(TAG_BUS, "New state after command: %d", bus_task_state);
        }
    }
}

void bus_task(void *pvParams)
{
    // Initialize GPIO bundles
    gpio_bundle_init();
    ESP_LOGI(TAG_BUS, "Bus task started, entering main loop");

    while (1) {
        // Handle states
        switch (bus_task_state) {
            case BUS_TASK_IDLE:
                // do nothing, check for commands every 100ms
                bus_task_check_cmd(pdMS_TO_TICKS(100));
                break;
            case BUS_TASK_WRITE_START:
                // initialize beamform config
                if (bus_write_bf_config_init() != ESP_OK) {
                    ESP_LOGE(TAG_BUS, "Failed to initialize beamform config");
                    bus_task_state = BUS_TASK_IDLE;
                } else {
                    ESP_LOGI(TAG_BUS, "Beamform config initialized successfully");
                    bus_task_state = BUS_TASK_WRITE_CONFIG;
                    gpio_set_input_mode(false);
                }
                break;
            case BUS_TASK_WRITE_CONFIG:
                // check for commands
                bus_task_check_cmd(0);
                gpio_set_input_mode(false);
                
                // ESP_LOGI(TAG_BUS, "Writing beamform config");

                bf_config_status_t bf_config_status = bus_write_bf_config(data_bundle, data_out_mask);
                bus_status_t bus_status;
                switch (bf_config_status) {
                    case BF_CONFIG_SUCCESS:
                        ESP_LOGI(TAG_BUS, "Beamform configuration completed successfully");
                        bus_status = BUS_STATUS_WRITE_COMPLETE;
                        xQueueSend(bus_status_queue, &bus_status, 0);
                        bus_task_state = BUS_TASK_IDLE;
                        break;
                    case BF_CONFIG_IN_PROGRESS:
                        // Stay in current state
                        break;
                    default:
                        ESP_LOGE(TAG_BUS, "Error writing beamform config: %d", bf_config_status);
                        bus_status = BUS_STATUS_WRITE_ERROR;
                        xQueueSend(bus_status_queue, &bus_status, 0);
                        bus_write_bf_config_reset();
                        bus_task_state = BUS_TASK_IDLE;
                        break;
                }
                break;
            case BUS_TASK_WRITE_IDLE:
                // check for commands
                bus_task_check_cmd(pdMS_TO_TICKS(100));
                break;
            case BUS_TASK_READ_DATA: {
                
                // Typically we want zero or short delay for high throughput
                bus_task_check_cmd(pdMS_TO_TICKS(0));
                gpio_set_input_mode(true);

                bus_status_t bus_status = BUS_STATUS_READING;
                xQueueSend(bus_status_queue, &bus_status, 0);

                size_t bytes_read = 0;
                esp_err_t read_status = bus_read_echo_data(/*data_bundle,
                                                         data_in_mask,*/
                                                         echo_buffer,
                                                         ECHO_BUFFER_SIZE,
                                                         &bytes_read);
                if (read_status == ESP_OK || read_status == ESP_ERR_INVALID_ARG) {
                    // Either we read some data or hit an end marker
                    if (bytes_read > 0) {
                        bus_status_t bus_status = BUS_STATUS_READ_COMPLETE;
                        xQueueSend(bus_status_queue, &bus_status, 0);
                        read_retry_count = 0;
                    } else if (read_status == ESP_ERR_INVALID_ARG) {
                        // This might be due to end marker - don't treat as error
                        read_retry_count = 0;
                        taskYIELD();
                    }
                }
                else if (read_status == ESP_ERR_TIMEOUT ||
                         read_status == ESP_ERR_NO_MEM ||
                         read_status == ESP_FAIL) {
                    // More forgiving backoff strategy
                    uint32_t delay_ms = (1 << (read_retry_count > 5 ? 5 : read_retry_count)) * 5; // Reduced delays
                    /*ESP_LOGW(TAG_BUS, "Read error (%s), backoff %" PRIu32 " /ms, retry %lu/%lu",
                             esp_err_to_name(read_status), delay_ms,
                             (unsigned long)(read_retry_count+1), (unsigned long)MAX_READ_RETRIES);*/
                    
                    if (read_status == ESP_ERR_NO_MEM) {
                        // For memory errors, give more time to recover
                        vTaskDelay(pdMS_TO_TICKS(delay_ms * 2));
                    } else {
                        vTaskDelay(pdMS_TO_TICKS(delay_ms));
                    }

                    if (++read_retry_count >= MAX_READ_RETRIES) {
                        ESP_LOGW(TAG_BUS, "Too many read retries, resetting state");
                        bus_status_t bus_status = BUS_STATUS_READ_ERROR;
                        xQueueSend(bus_status_queue, &bus_status, 0);
                        
                        // Don't go to IDLE, just reset counters and continue
                        read_retry_count = 0;
                        vTaskDelay(pdMS_TO_TICKS(100));  // Shorter recovery delay
                    }
                }
                else {
                    ESP_LOGE(TAG_BUS, "Critical read error: %s", esp_err_to_name(read_status));
                    bus_status_t bus_status = BUS_STATUS_READ_ERROR;
                    xQueueSend(bus_status_queue, &bus_status, 0);
                    bus_task_state = BUS_TASK_IDLE;
                    read_retry_count = 0;
                }
                break;
            }
        }
    }
    taskYIELD();
    // Cleanup (never reached in this example)
    gpio_bundle_deinit();
}

// Initialize GPIO Bundles for Data and Clock
static void gpio_bundle_init(void)
{

    // Configure OE pin
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << FPGA_OE_B),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
    gpio_set_level(FPGA_OE_B, 0); // Initially output mode


    // Configure clock pin as regular GPIO
    io_conf.pin_bit_mask = (1ULL << FPGA_CLK);
    gpio_config(&io_conf);
    gpio_set_level(FPGA_CLK, 0);  // Initialize clock low

    // generate SEN and data bundle as output
    gpio_set_input_mode(false);

    bus_gpio_init_done = true;

}

static void gpio_bundle_deinit(void)
{
    if (data_bundle) {
        dedic_gpio_del_bundle(data_bundle);
    }
}

static void gpio_set_input_mode(bool input_mode)
{

    if (input_mode == bus_oe_b_state && bus_gpio_init_done) {
        return;
    }

    ESP_LOGI(TAG_BUS, "Setting input mode: %d", input_mode);

    // For turning into output, set OE_B first
    if (!input_mode) {
        gpio_set_level(FPGA_OE_B, 0);
    }

    // Configure SEN pin first
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << FPGA_SEN),
        .mode = input_mode ? GPIO_MODE_INPUT : GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);

    if (!input_mode) {
        gpio_set_level(FPGA_SEN, 1); // Initially high
    }

    // For turning into input, set OE_B last
    gpio_set_level(FPGA_OE_B, input_mode);

    // update state
    bus_oe_b_state = input_mode;

    /* dedic version */
    /*
    dedic_gpio_bundle_config_t data_bundle_config = {
        .gpio_array = data_pins,
        .array_size = sizeof(data_pins) / sizeof(data_pins[0]),
        .flags = {
            .in_en = input_mode,
            .out_en = !input_mode,
            .in_invert = 0,
            .out_invert = 0
        },
    };

    if (data_bundle) {
        gpio_bundle_deinit();
    }
    dedic_gpio_new_bundle(&data_bundle_config, &data_bundle);
    // */

    /* dedic out, bit bang in version */
    if (!input_mode) {
        dedic_gpio_bundle_config_t data_bundle_config = {
            .gpio_array = data_pins,
            .array_size = sizeof(data_pins) / sizeof(data_pins[0]),
            .flags = {
                .in_en = 0,
                .out_en = 1,
                .in_invert = 0,
                .out_invert = 0
            },
        };
        dedic_gpio_new_bundle(&data_bundle_config, &data_bundle);
    } else {
        // Build a bitmask that includes all eight data pins
        uint64_t pin_bit_mask = 0;
        for (int i = 0; i < 8; i++) {
            pin_bit_mask |= (1ULL << data_pins[i]);
        }
        
        gpio_config_t io_conf = {
            .pin_bit_mask = pin_bit_mask,
            .mode = GPIO_MODE_INPUT,              // Configure as inputs for reading data
            .pull_up_en = GPIO_PULLUP_DISABLE,      // Adjust pull settings as needed
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE
        };
        gpio_config(&io_conf);
    }

}

