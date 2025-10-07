#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "util/tx_temp.h"
#include "cmd/cmds.h"  // Include for CMD_GET_TX_CUSTOM_STATUS
#include "cmd/interface.h"
#include <string.h>
#include <math.h>
#include <inttypes.h>

static const char *TAG = "temp";

// Array to store temperature samples
static float temperature_samples[TX_TEMP_MAX_SAMPLES];
// Current position in the circular buffer
static uint16_t current_index = 0;
// Number of valid samples in the buffer
static uint16_t sample_count = 0;

// Constants for temperature calculation
// These values might need adjustment based on the specific sensor characteristics
#define TEMP_MASK           0x1FF0                   // Mask to extract temperature bits
#define TEMP_VALID_MASK     0x2000
#define TEMP_OFFSET         -60.0f + 255.0f / 2.45f  // Offset value for temperature calculation
#define TEMP_SCALE          0.97f / 2.45f            // Scale factor for temperature conversion

float tx_temp_save(uint32_t raw_data) {

    static uint32_t temp_error_count = 0;

    if (!(raw_data & TEMP_VALID_MASK)) {
        ESP_LOGE(TAG, "Invalid temperature data: 0x%08" PRIx32, raw_data);
        temp_error_count++;
        if (temp_error_count > 10) {
            ESP_LOGI(TAG, "Sending reset to the pulser module...");
            send_cmd(CMD_GET_TX_RESET, 1);
            temp_error_count = 0;
        }
        return 0.0f;
    }

    // Extract temperature bits from raw data using the mask, then fix up using 2s complement
    int16_t temp_bits = (int16_t)((raw_data & TEMP_MASK) << 3);
    temp_bits = temp_bits >> 7;
    
    // Convert to temperature in Celsius using the formula
    // This is a simplistic formula; adjust based on the sensor's characteristics
    float temperature = ((float)temp_bits * TEMP_SCALE) + TEMP_OFFSET;
    
    // Store the temperature in the circular buffer
    temperature_samples[current_index] = temperature;
    
    // Update the current index (circular buffer)
    current_index = (current_index + 1) % TX_TEMP_MAX_SAMPLES;
    
    // Update sample count (up to max)
    if (sample_count < TX_TEMP_MAX_SAMPLES) {
        sample_count++;
    }
    
    // ESP_LOGI(TAG, "Saved new temperature: %.1f°C (raw: 0x%08" PRIx32 ", bits: 0x%03x)", 
    //          temperature, raw_data, temp_bits);
    
    return temperature;
}

void tx_temp_print_stats(bool full_details) {
    if (sample_count == 0) {
        // ESP_LOGI(TAG, "No temperature samples available");
        return;
    }
    
    // Calculate statistics
    float sum = 0.0f;
    float min_temp = temperature_samples[0];
    float max_temp = temperature_samples[0];
    
    for (int i = 0; i < sample_count; i++) {
        float temp = temperature_samples[i];
        sum += temp;
        
        if (temp < min_temp) min_temp = temp;
        if (temp > max_temp) max_temp = temp;
    }
    
    float avg_temp = sum / sample_count;

    uint16_t prev_idx = (current_index - 1) % TX_TEMP_MAX_SAMPLES;
    
    // Print statistics - consolidated to one line
    ESP_LOGI(TAG, "(°C) %.1f, avg: %.1f (%.1f to %.1f), samples: %d/%d", 
             temperature_samples[prev_idx], avg_temp, min_temp, max_temp, sample_count, TX_TEMP_MAX_SAMPLES);
    
    // Print all samples if requested
    if (full_details && sample_count > 0) {
        ESP_LOGI(TAG, "----- Temperature Listing -----");
        
        // Determine the starting index for chronological order
        uint16_t start_idx = 0;
        if (sample_count == TX_TEMP_MAX_SAMPLES) {
            // If buffer is full, start from the oldest sample
            start_idx = current_index;
        }
        
        for (int i = 0; i < sample_count; i++) {
            uint16_t idx = (start_idx + i) % TX_TEMP_MAX_SAMPLES;
            ESP_LOGI(TAG, "Sample %d: %.1f°C", i + 1, temperature_samples[idx]);
        }
    }
}

uint16_t tx_temp_get_sample_count(void) {
    return sample_count;
}

float tx_temp_get_average(void) {
    if (sample_count == 0) {
        return 0.0f;
    }
    
    float sum = 0.0f;
    for (int i = 0; i < sample_count; i++) {
        sum += temperature_samples[i];
    }
    
    return sum / sample_count;
}

void tx_temp_get_min_max(float *min_temp, float *max_temp) {
    if (sample_count == 0 || min_temp == NULL || max_temp == NULL) {
        if (min_temp) *min_temp = 0.0f;
        if (max_temp) *max_temp = 0.0f;
        return;
    }
    
    *min_temp = temperature_samples[0];
    *max_temp = temperature_samples[0];
    
    for (int i = 1; i < sample_count; i++) {
        if (temperature_samples[i] < *min_temp) *min_temp = temperature_samples[i];
        if (temperature_samples[i] > *max_temp) *max_temp = temperature_samples[i];
    }
}

esp_err_t tx_temp_get(void) {
    // Send command to request temperature (0x64)
    return send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x64);
}

