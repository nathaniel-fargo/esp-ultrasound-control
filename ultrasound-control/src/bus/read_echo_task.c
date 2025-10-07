#include "bus/read_echo_task.h"
#include "bus/stream.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "wifi/socket.h"
#include "wifi/init.h"
#include "cmd/config.h"
#include "gpio/bus.h"
#include "util/gpio_intr.h"
#include "driver/gpio.h"
#include <math.h>
#include "freertos/semphr.h"
#include "control/task.h"
#include "control/scan.h"
#include <string.h>
#include <stdatomic.h>  // Add this for atomic operations

// #define USE_DUMMY_DATA

static const char *TAG = "echo";

/**
 * @brief Convert an echo instruction to its string representation
 * 
 * @param inst The instruction to convert
 * @return const char* String representation of the instruction
 */
const char *echo_instruction_to_string(echo_instruction_t inst) {
    switch (inst) {
        case ECHO_INST_START:
            return "START";
        case ECHO_INST_STOP:
            return "STOP";
        default:
            return "UNKNOWN";
    }
}

// Create the queue handle
QueueHandle_t echo_instruction_queue = NULL;

// Define mutex timeout in milliseconds
#define BUS_MUTEX_TIMEOUT_MS 1000

static uint32_t frame_counter = 0;
static uint32_t packet_counter = 0;
static uint32_t byte_counter = 0;

/**
 * @brief Send a notification that scan transfer is finished
 * 
 * This function should be called when all ultrasound data has been processed
 * @return ESP_OK if successful, ESP_FAIL otherwise
 */
esp_err_t send_scan_complete_notification(void) {
    // ESP_LOGI(TAG, "Sending scan complete notification");
    control_instruction_t inst = CTRL_INST_SCAN_TRANSFER_FINISHED;
    if (xQueueSend(control_instruction_queue, &inst, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to send scan complete notification");
        return ESP_FAIL;
    }
    return ESP_OK;
}

static uint16_t read_failed_counter = 0;
static uint16_t wifi_buffer_full_counter = 0;

esp_err_t read_echo_data() {

    // Check if there's room in the WiFi buffer before reading data
    if (!wifi_buffer_has_room()) {
        // No room in buffer, wait a bit and try again
        // ESP_LOGW(TAG, "WiFi buffer full, waiting before reading more data");
        wifi_buffer_full_counter++;
        vTaskDelay(30);
        if (!wifi_buffer_has_room()) {
            // ESP_LOGE(TAG, "WiFi buffer full, waiting for buffer to empty");
            return ESP_FAIL;
        }
    } else {
        wifi_buffer_full_counter = 0;
    }

    // Get a packet from the pool first - so we can write directly to it
    ultrasound_packet_t *packet = NULL;
    if (get_wifi_stream_status()) {
        packet = get_packet_from_pool();
        if (packet == NULL) {
            ESP_LOGE(TAG, "Failed to get packet from pool");
            return ESP_FAIL;
        }
    } else {
        ESP_LOGE(TAG, "WiFi not initialized");
        return ESP_FAIL;
    }

    size_t words_read = 0;
    esp_err_t ret;
    
    // Get the bus mutex
    SemaphoreHandle_t bus_mutex = get_bus_mutex();
    if (bus_mutex == NULL) {
        ESP_LOGE(TAG, "Bus mutex not initialized");
        return_packet_to_pool(packet);
        return ESP_FAIL;
    }

    dedic_gpio_bundle_handle_t data_bundle = get_data_bundle();
    
    // Set bus direction to input - this will only change the direction if needed
    ret = set_bus_direction(true);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set bus direction to input: %d", ret);
        return_packet_to_pool(packet);
        return ret;
    }
    
    // Try to take the mutex with timeout
    if (xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(BUS_MUTEX_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to acquire bus mutex for reading echo data");
        return_packet_to_pool(packet);
        return ESP_ERR_TIMEOUT;
    }

    bool is_last_chunk = false;
    
    uint16_t sen_timeout = 1000;
    // Define max words we can read (convert bytes to words)
    const size_t max_words = (ULTRASOUND_BUFFER_SIZE / sizeof(uint16_t));

    update_sen_state();
    
    while (words_read < max_words) {
        
        gpio_set_level(FPGA_CLK, 0);

        if (!get_sen_state()) {
            update_sen_state();
            if (!get_sen_state()) {
                gpio_set_level(FPGA_CLK, 1);
                sen_timeout--;
                if (sen_timeout == 0) {
                    sen_timeout = 1000;
                    read_failed_counter++;
                    if (read_failed_counter >= 100) {
                        ESP_LOGE(TAG, "Read failed %d times", read_failed_counter);
                        read_failed_counter = 0;
                        vTaskDelay(pdMS_TO_TICKS(10));
                        break;
                    }
                }
                continue;
            }
        }

        uint16_t word = dedic_gpio_bundle_read_in(data_bundle) << 8;

        gpio_set_level(FPGA_CLK, 1);

        if (!get_sen_state()) {
            ESP_LOGE(TAG, "SEN timeout mid word");
            continue;
        }

        gpio_set_level(FPGA_CLK, 0);

        word |= dedic_gpio_bundle_read_in(data_bundle);

        gpio_set_level(FPGA_CLK, 1);
        
        if ((word & 0x8000) == 0x0000) {
            if ((word & 0x7F00) == 0x2000) {
                // start new image
                packet_counter = 0;
                byte_counter = 0;
                frame_counter++;
                // ESP_LOGI(TAG, "start new image");
            } else if ((word & 0x7F00) == 0x2100) {
                // scanline header
                // scanline_counter = (word & 0x00FF);
            } else if ((word & 0x7F00) == 0x2200) {
                // image done--go ahead and send things out
                is_last_chunk = true;
                break;
            } else {
                // we might be off by a byte, let's reset the bus directions to get back on track
                ESP_LOGW(TAG, "Unknown header word: %d, resetting bus.", word);
                set_bus_direction(false);
                set_bus_direction(true);
                update_sen_state();
                sen_timeout --;
                if (sen_timeout == 0) {
                    ESP_LOGE(TAG, "empty words...");
                    break;
                }
            }
            continue;
        }
        
        #ifdef USE_DUMMY_DATA
        sample_counter ++;
        value = 0x8000 | (uint16_t)(sample_counter * sinf((sample_counter + frame_counter) * 0.1f));
        #endif

        int16_t signed_value = (int16_t)(word << 1) >> 1;

        if (signed_value > 1000 || signed_value < -1000) {
            ESP_LOGW(TAG, "Out of range value: %d, scanline: %d, image: %lu", signed_value, words_read, frame_counter);
        }
        
        // Write data word directly to packet buffer
        packet->data[words_read] = word;
        words_read++;
    }
    
    // Release the mutex
    xSemaphoreGive(bus_mutex);
    
    if (words_read == 0) {
        // No data available, return packet to pool
        return_packet_to_pool(packet);
        vTaskDelay(pdMS_TO_TICKS(10));
        return ESP_OK;
    } else {
        // reset read failed counter
        read_failed_counter = 0;
    }

    // ESP_LOGI(TAG, "First couple of words: %d, %d, %d, %d", (packet->data)[0], (packet->data)[1], (packet->data)[2], (packet->data)[3]);
    
    uint32_t bytes_read = words_read * 2;
    uint32_t total_size = config_get_image_size();

    // Check if we're going beyond the image size
    if (byte_counter + bytes_read > total_size) {
        ESP_LOGW(TAG, "Image chunk exceeds total image size, truncating from %lu to %lu", 
                bytes_read, total_size - byte_counter);
        bytes_read = total_size - byte_counter;
    }
    
    // Fill in packet header with valid values
    packet->sequence = packet_counter++;  // Assign current value, then increment
    packet->total_image_size = total_size;
    packet->byte_offset = byte_counter;
    packet->data_size = bytes_read;

    // Update the current position in the image
    byte_counter += bytes_read;
    
    // Queue packet for sending directly
    ret = queue_data_for_sending(packet, sizeof(ultrasound_packet_t), is_last_chunk);
    
    // If queueing failed, we return the packet to the pool
    if (ret != ESP_OK) {
        return_packet_to_pool(packet);
        ESP_LOGE(TAG, "Failed to queue image chunk: %s", esp_err_to_name(ret));
    }

    // If this was the last chunk, start a new image
    if (is_last_chunk || byte_counter >= total_size) {
        packet_counter = 0;
        byte_counter = 0;
        send_scan_complete_notification();
    }
    
    return ESP_OK;
}

void read_echo_task(void *pvParameters) {
    ESP_LOGI(TAG, "Read echo task started");

    // Initialize state
    echo_state_t current_state = ECHO_STATE_OFF;
    
    // Create instruction queue with size of 10 instructions
    echo_instruction_queue = xQueueCreate(5, sizeof(echo_instruction_t));
    if (echo_instruction_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create instruction queue");
        current_state = ECHO_STATE_ERROR;
        return;
    }

    ESP_LOGI(TAG, "Instruction queue created");

    vTaskDelay(1);

    echo_instruction_t received_instruction;

    while (1) {
        // determine yield time
        TickType_t yield_time = (current_state == ECHO_STATE_ACTIVE) ? 0 : portMAX_DELAY;
        
        // Check for new instructions
        if (xQueueReceive(echo_instruction_queue, &received_instruction, yield_time) == pdTRUE) {
            ESP_LOGI(TAG, "Instruction: %s", echo_instruction_to_string(received_instruction));
            // Handle state transitions based on current state and received instruction
            switch (current_state) {
                case ECHO_STATE_OFF:
                    if (received_instruction == ECHO_INST_START) {
                        current_state = ECHO_STATE_ACTIVE;
                        ESP_LOGI(TAG, "State changed to ACTIVE");
                    }
                    break;

                case ECHO_STATE_ACTIVE:
                    if (received_instruction == ECHO_INST_STOP) {
                        current_state = ECHO_STATE_OFF;
                        ESP_LOGI(TAG, "State changed to OFF");
                    }
                    break;

                case ECHO_STATE_ERROR:
                    if (received_instruction == ECHO_INST_STOP) {
                        current_state = ECHO_STATE_OFF;
                        ESP_LOGI(TAG, "Recovering from ERROR state to OFF");
                    }
                    break;
            }
        }

        // Handle active state operations
        if (current_state == ECHO_STATE_ACTIVE) {
            read_echo_data();
            // vTaskDelay(5);
        }
    }
}


