#ifndef READ_ECHO_TASK_H
#define READ_ECHO_TASK_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "wifi/socket.h"  // Include for ultrasound_packet_t and packet pool functions

// Current state of the echo reader
typedef enum {
    ECHO_STATE_OFF,         // Not actively reading
    ECHO_STATE_ACTIVE,      // Actively reading echo signals
    ECHO_STATE_ERROR        // Error state
} echo_state_t;

// Instructions that can be sent to change the echo reader state
typedef enum {
    ECHO_INST_START,        // Start reading and sending data
    ECHO_INST_STOP         // Stop reading and sending data
} echo_instruction_t;

// Maximum time to wait for buffer space (in milliseconds)
#define ECHO_BUFFER_TIMEOUT_MS 5000

// Queue handle for receiving state change instructions
extern QueueHandle_t echo_instruction_queue;

/**
 * @brief Send a notification that scan transfer is finished
 * 
 * This function should be called when all ultrasound data has been processed
 * @return ESP_OK if successful, ESP_FAIL otherwise
 */
esp_err_t send_scan_complete_notification(void);

/**
 * @brief Convert an echo instruction to its string representation
 * 
 * @param inst The instruction to convert
 * @return const char* String representation of the instruction
 */
const char *echo_instruction_to_string(echo_instruction_t inst);

/**
 * @brief Task function for reading echo data
 * 
 * @param pvParameters Task parameters (not used)
 */
void read_echo_task(void *pvParameters);

#endif

