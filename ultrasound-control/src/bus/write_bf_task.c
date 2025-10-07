#include "bus/write_bf_task.h"
#include "bus/stream.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_err.h"
#include "cmd/cmds.h"
#include "cmd/interface.h"
#include "control/task.h"
#include "bus/read_echo_task.h"

#define BF_CONFIG_CHUNK_SIZE 128
#define IDLE_CLOCK_CYCLES 8
#define BUS_MUTEX_TIMEOUT_MS 500

static const char *TAG = "write_bf";

static FILE *config_file = NULL;

// Define the queue and instruction variables
QueueHandle_t bf_queue = NULL;
bf_inst_type_t bf_inst;

// Function to convert bf_inst_type_t to string for logging
char *bf_inst_to_str(bf_inst_type_t inst) {
    switch (inst) {
        case BF_INST_REQUEST:
            return "BF_INST_REQUEST";
        case BF_INST_STOP:
            return "BF_INST_STOP";
        case BF_INST_RESET:
            return "BF_INST_RESET";
        default:
            return "UNKNOWN";
    }
}

esp_err_t write_bf_data() {

    // ESP_LOGI(TAG, "Writing BF data");

    esp_err_t ret;

    // grab data from file
    config_file = fopen("/littlefs/pulse_beamform_config.hex", "rb");
    if (config_file == NULL) {
        ESP_LOGE(TAG, "Failed to open pulse_beamform_config.hex");
        return ESP_ERR_NOT_FOUND;
    }
    
    // Get the bus mutex
    SemaphoreHandle_t bus_mutex = get_bus_mutex();
    if (bus_mutex == NULL) {
        ESP_LOGE(TAG, "Bus mutex not initialized");
        return ESP_FAIL;
    }

    // ESP_LOGI(TAG, "Acquiring bus mutex"); 
    
    // Try to take the mutex with timeout
    if (xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(BUS_MUTEX_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to acquire bus mutex for writing BF data");
        return ESP_ERR_TIMEOUT;
    }

    // ESP_LOGI(TAG, "Bus mutex acquired");
    
    // Set bus direction to output if needed
    ret = set_bus_direction(false);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set bus direction to output: %d", ret);
        xSemaphoreGive(bus_mutex);
        return ret;
    }

    // ESP_LOGI(TAG, "Bus direction set to output");

    // start loop
    uint8_t buffer[BF_CONFIG_CHUNK_SIZE];
    size_t bytes_read;
    bool error_occurred = false;

    // ESP_LOGI(TAG, "Reading BF data from file");

    while ((bytes_read = fread(buffer, 1, BF_CONFIG_CHUNK_SIZE, config_file)) > 0) {
        // send data (BF_CONFIG_CHUNK_SIZE bytes) to FPGA
        ret = write_bus_data(buffer, bytes_read);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to write bus data: %d", ret);
            error_occurred = true;
            break;
        }
        
        // check xQueueReceive for any stopping instructions
        if (xQueueReceive(bf_queue, &bf_inst, 0) == pdPASS) {
            if (bf_inst == BF_INST_STOP) {
                ESP_LOGI(TAG, "BF paused...");
                // wait for starting instructions (there shouldn't be a significant delay, if there is it's an issue)
                if (xQueueReceive(bf_queue, &bf_inst, pdMS_TO_TICKS(500)) == pdPASS) {
                    if (bf_inst == BF_INST_REQUEST) {
                        ESP_LOGI(TAG, "BF started...");
                        continue;
                    }
                }
                ESP_LOGE(TAG, "Timeout...");
                error_occurred = true;
                break;
            }
        }
    }

    // Close the file
    fclose(config_file);
    
    // Release the mutex
    xSemaphoreGive(bus_mutex);
    
    if (error_occurred) {
        return ESP_FAIL;
    }

    control_instruction_t ctrl_inst = CTRL_INST_BF_TX_READY;
    xQueueSend(control_instruction_queue, &ctrl_inst, portMAX_DELAY);

    return ESP_OK;
}

void write_bf_task(void *pvParameters) {
    ESP_LOGI(TAG, "Write BF Task started");

    // Initialize the queue
    bf_queue = xQueueCreate(5, sizeof(bf_inst_type_t));
    if (bf_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create queue");
        return;
    }
    
    ESP_LOGI(TAG, "Queue created");

    while (1) {
        // vTaskDelay(1);
        // wait for a command to be sent
        if (xQueueReceive(bf_queue, &bf_inst, portMAX_DELAY) == pdPASS) {
            ESP_LOGI(TAG, "Command received: %s", bf_inst_to_str(bf_inst));
            switch (bf_inst) {
                case BF_INST_REQUEST:
                    esp_err_t ret = write_bf_data();
                    if (ret != ESP_OK) {
                        ESP_LOGE(TAG, "Failed to write BF data: %d", ret);
                        send_cmd(CMD_UPDATE_BF_DATA, 0xFF);
                    } else {
                        ESP_LOGI(TAG, "BF data written successfully");
                        send_cmd(CMD_FINISHED_BF_DATA, 0xFF);
                        send_cmd(CMD_RESET_ERRORS, 0x00);
                    }
                    break;
                case BF_INST_STOP:
                    // ESP_LOGI(TAG, "BF already stopped...");
                    break;
                case BF_INST_RESET:
                    break;
                default:
                    ESP_LOGE(TAG, "Unknown command: %s", bf_inst_to_str(bf_inst));
                    break;
            }
        }
    }
}