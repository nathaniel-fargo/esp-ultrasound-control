#ifndef TX_TEMP_H
#define TX_TEMP_H

#include "freertos/FreeRTOS.h"
#include "esp_log.h"

// Maximum number of temperature samples to store
#define TX_TEMP_MAX_SAMPLES 64

/**
 * @brief Save a new temperature reading from raw 32-bit data
 * 
 * @param raw_data 32-bit integer containing temperature data
 * @return float The calculated temperature in Celsius
 */
float tx_temp_save(uint32_t raw_data);

/**
 * @brief Print statistics about the stored temperature data
 * 
 * @param full_details If true, prints all stored temperatures in addition to statistics
 */
void tx_temp_print_stats(bool full_details);

/**
 * @brief Get the current number of stored temperature samples
 * 
 * @return uint16_t Number of samples stored
 */
uint16_t tx_temp_get_sample_count(void);

/**
 * @brief Get the average temperature from all stored samples
 * 
 * @return float Average temperature in Celsius
 */
float tx_temp_get_average(void);

/**
 * @brief Get the minimum and maximum temperatures from stored samples
 * 
 * @param min_temp Pointer to store the minimum temperature
 * @param max_temp Pointer to store the maximum temperature
 */
void tx_temp_get_min_max(float *min_temp, float *max_temp);

/**
 * @brief Request a new temperature reading from the hardware
 * 
 * @return esp_err_t ESP_OK if the request was sent successfully
 */
esp_err_t tx_temp_get(void);

#endif // TX_TEMP_H 