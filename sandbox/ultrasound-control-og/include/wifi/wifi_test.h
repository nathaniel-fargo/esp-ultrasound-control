#ifndef WIFI_TEST_H
#define WIFI_TEST_H

#include "esp_err.h"

// Task stack size and priority
#define WIFI_TEST_TASK_STACK 4096
#define WIFI_TEST_TASK_PRIO  1

/**
 * @brief Initialize and start the WiFi test
 * 
 * This function:
 * 1. Performs minimal initialization
 * 2. Initializes WiFi in station mode
 * 3. Configures WiFi for maximum performance
 * 4. Creates and starts the WiFi test task
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t start_wifi_test(void);

/**
 * @brief Task that periodically sends test data over WiFi
 * 
 * This task sends a structured packet containing:
 * - Sequence number (increments with each packet)
 * - Timestamp (current FreeRTOS tick count)
 * - Test data (32 bytes, filled with sequence number)
 * 
 * @param pvParameters FreeRTOS task parameters (unused)
 */
void wifi_test_task(void *pvParameters);

#endif // WIFI_TEST_H 