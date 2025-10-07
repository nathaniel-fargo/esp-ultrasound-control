#ifndef ULTRASOUND_START_H
#define ULTRASOUND_START_H

#include "esp_err.h"
#include "freertos/queue.h"

/**
 * @brief Start a single ultrasound scan with proper power sequencing
 * 
 * This function:
 * 1. Turns on the low voltage power supply
 * 2. Sets the high voltage to 25V
 * 3. Turns on the high voltage power supply
 * 4. Sends the single scan command
 * 
 * @return ESP_OK if successful, appropriate error code otherwise
 */
esp_err_t start_ultrasound_single_scan(QueueHandle_t bus_cmd_queue, QueueHandle_t bus_status_queue);

/**
 * @brief Start continuous ultrasound scanning with proper power sequencing
 * 
 * This function:
 * 1. Turns on the low voltage power supply
 * 2. Sets the high voltage to 25V
 * 3. Turns on the high voltage power supply
 * 4. Sends the start scanning command
 * 
 * @return ESP_OK if successful, appropriate error code otherwise
 */
esp_err_t start_ultrasound_scanning(QueueHandle_t bus_cmd_queue, QueueHandle_t bus_status_queue);


#endif // ULTRASOUND_START_H 