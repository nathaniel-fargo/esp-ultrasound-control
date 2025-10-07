#ifndef ULTRASOUND_MAIN_H
#define ULTRASOUND_MAIN_H

#include "esp_err.h"

/**
 * @brief Start the main ultrasound operation mode
 * 
 * This function:
 * 1. Performs full system initialization
 * 2. Creates command and status queues
 * 3. Creates and starts control task on CPU 0
 * 4. Creates and starts bus task on CPU 1
 * 
 * The control task handles high-level ultrasound control operations,
 * while the bus task handles low-level FPGA communication.
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t start_ultrasound_main(void);

/**
 * @brief Initialize WiFi in AP mode for ultrasound system
 * 
 * This function sets up the ESP32 as a WiFi Access Point that other devices
 * (like a MacBook) can connect to. This allows direct communication with
 * the ultrasound system without requiring an external WiFi network.
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t ultrasound_init_wifi_ap(void);

#endif // ULTRASOUND_MAIN_H 