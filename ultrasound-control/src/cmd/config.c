#include <stdbool.h>
#include <stdint.h>
#include "cmd/config.h"
#include "cmd/cmds.h"
#include "cmd/interface.h"
#include "esp_err.h"
#include "esp_log.h"
#include "gpio/pulser.h"
#include "driver/gpio.h"
#include "friends/lm3488.h"

static const char *TAG = "config";

static ultrasound_config_t ultrasound_config = {
    .scan_depth = 31,            // 1024
    
    // (15 + 1) * 32 = 512 samples
    .scan_fov = 90,             // 90 degrees
    .scan_resolution = 63,      // 64 scanlines
    .sample_rate = 6,           // 6 * 25/9 MSps
    .max_fps = 60,              // 60 Hz
    .image_processing = 0x80,   // 0x80
    .tx_config = 0x80,          // 0x80 (not used)
    .tx_bf_config = 0x28,       // 2 * 2 + 1 = 0x05 (mem_start), 8 * 2 = 0x10 (del_start)
    .tx_reset = 0,              // 0 = off, 1 = on
    .bus_config = 0x20,          // FPGA -> uC Bus, sources required
    .voltage = 30
};

void set_config(const ultrasound_config_t *config) {
    ultrasound_config = *config;

    config_set_voltage(config->voltage);

}

esp_err_t cmd_set_scan_depth(uint8_t depth) {
    // Set scan depth
    ultrasound_config.scan_depth = depth;
    return send_cmd(CMD_SET_SCAN_DEPTH, depth);
}

esp_err_t cmd_get_scan_depth() {
    return send_cmd(CMD_GET_SCAN_DEPTH, ultrasound_config.scan_depth);
}

uint32_t config_get_scan_depth() {
    return ((uint32_t)(ultrasound_config.scan_depth) + 1) * 32;
}

esp_err_t cmd_set_scan_fov(uint8_t fov) {
    // Set scan fov
    if (fov < MIN_SCAN_FOV || fov > MAX_SCAN_FOV) {
        return ESP_ERR_INVALID_ARG;
    }
    ultrasound_config.scan_fov = fov;
    return send_cmd(CMD_SET_SCAN_FOV, fov);
}

esp_err_t cmd_get_scan_fov() {
    return send_cmd(CMD_GET_SCAN_FOV, ultrasound_config.scan_fov);
}

uint8_t config_get_scan_fov() {
    return ultrasound_config.scan_fov;
}

esp_err_t cmd_set_scan_resolution(uint8_t resolution) {
    // Set scan resolution
    if (resolution < MIN_SCAN_RESOLUTION || resolution > MAX_SCAN_RESOLUTION) {
        return ESP_ERR_INVALID_ARG;
    }
    ultrasound_config.scan_resolution = resolution;
    return send_cmd(CMD_SET_SCAN_RESOLUTION, resolution);
}

esp_err_t cmd_get_scan_resolution() {
    // Get scan resolution
    return send_cmd(CMD_GET_SCAN_RESOLUTION, ultrasound_config.scan_resolution);
}

uint16_t config_get_scan_resolution() {
    return ultrasound_config.scan_resolution + 1;
}

esp_err_t cmd_set_sample_rate(uint8_t sample_rate) {
    // Set sample rate
    if (sample_rate < MIN_SAMPLE_RATE || sample_rate > MAX_SAMPLE_RATE) {
        return ESP_ERR_INVALID_ARG;
    }
    ultrasound_config.sample_rate = sample_rate;
    return send_cmd(CMD_SET_SAMPLE_RATE, sample_rate);
}

esp_err_t cmd_get_sample_rate() {
    // Get sample rate
    return send_cmd(CMD_GET_SAMPLE_RATE, ultrasound_config.sample_rate);
}

float config_get_sample_rate() {
    return (float)(ultrasound_config.sample_rate) * 25.0f / 9.0f;
}

esp_err_t cmd_set_max_fps(uint8_t max_fps) {
    // Set max fps
    if (max_fps > MAX_FRAME_RATE) {
        return ESP_ERR_INVALID_ARG;
    }
    ultrasound_config.max_fps = max_fps;
    return send_cmd(CMD_SET_MAX_FPS, max_fps);
}

uint8_t config_get_max_fps() {
    return ultrasound_config.max_fps;
}

esp_err_t cmd_set_image_processing(uint8_t image_processing) {
    // Set image processing
    ultrasound_config.image_processing = image_processing;
    return send_cmd(CMD_SET_IMAGE_PROCESSING, image_processing);
}

esp_err_t cmd_get_image_processing() {
    // Get image processing
    return send_cmd(CMD_GET_IMAGE_PROCESSING, ultrasound_config.image_processing);
}

esp_err_t cmd_set_tx_config(uint8_t tx_config) {
    // Set tx config
    ultrasound_config.tx_config = tx_config;
    return send_cmd(CMD_SET_TX_CONFIG, tx_config);
}

esp_err_t cmd_get_tx_config() {
    // Get tx config
    return send_cmd(CMD_GET_TX_CONFIG, ultrasound_config.tx_config);
}

esp_err_t cmd_get_tx_bf_config() {
    // Get tx bf config
    return send_cmd(CMD_GET_TX_BF_CONFIG, ultrasound_config.tx_bf_config);
}

esp_err_t cmd_set_tx_bf_config_override(uint8_t tx_bf_config) {
    // Set tx bf config
    ultrasound_config.tx_bf_config = tx_bf_config;
    return send_cmd(CMD_SET_TX_BF_CONFIG, tx_bf_config);
}

esp_err_t cmd_set_tx_bf_config(uint8_t tx_bf_config) {
    // Set tx bf config
    ESP_LOGW(TAG, "TX BF settings were attempted to be changed. Attempted change: %d", tx_bf_config);
    return ESP_FAIL;
}

esp_err_t cmd_get_tx_reset() {
    // Get tx reset
    return send_cmd(CMD_GET_TX_RESET, ultrasound_config.tx_reset);
}

esp_err_t cmd_set_tx_reset(uint8_t tx_reset) {
    // Set tx reset
    ultrasound_config.tx_reset = tx_reset;
    // modify gpio
    uint8_t tx_reset_enable = tx_reset & 0x01;
    gpio_set_level(GPIO_PULSE_RESET, tx_reset_enable);
    // send out status
    return cmd_get_tx_reset();
}

esp_err_t cmd_set_bus_config(uint8_t bus_config) {
    // Set bus config
    ultrasound_config.bus_config = bus_config;
    return send_cmd(CMD_SET_BUS_CONFIG, bus_config);
}

esp_err_t cmd_set_voltage(uint8_t voltage) {
    // Set voltage
    if (voltage < MIN_VOLTAGE || voltage > MAX_VOLTAGE) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t ret = config_set_voltage((float)voltage);
    if (ret != ESP_OK) {
        return ret;
    }
    return send_cmd(CMD_SET_VOLTAGE, voltage);
}

esp_err_t config_set_voltage(float voltage) {
    // Set voltage
    if (voltage < MIN_VOLTAGE || voltage > MAX_VOLTAGE) {
        return ESP_ERR_INVALID_ARG;
    }
    ultrasound_config.voltage = (uint8_t)voltage;
    return lm3488_set_output_voltage(voltage);
}

esp_err_t cmd_get_voltage() {
    // Get voltage
    return send_cmd(CMD_GET_VOLTAGE, ultrasound_config.voltage);
}

float config_get_voltage() {
    // Get voltage
    float voltage = lm3488_get_output_voltage();
    // ESP_LOGI(TAG, "Voltage: %f", voltage);
    if (voltage < MIN_VOLTAGE || voltage > MAX_VOLTAGE) {
        return ESP_ERR_INVALID_ARG;
    }
    ultrasound_config.voltage = (uint8_t)voltage;
    return ultrasound_config.voltage;
}

esp_err_t config_fpga() {
    // Send all config to FPGA
    
    // Get the currently set values - don't override with defaults
    ESP_LOGI(TAG, "Initializing ultrasound configuration with current values");
    ESP_LOGI(TAG, "Scan depth: %u, FOV: %u, Resolution: %u, Sample rate: %u, Voltage: %u",
             ultrasound_config.scan_depth, ultrasound_config.scan_fov, 
             ultrasound_config.scan_resolution, ultrasound_config.sample_rate,
             ultrasound_config.voltage);
    
    // Set all config values
    cmd_set_scan_depth(ultrasound_config.scan_depth);
    cmd_set_scan_fov(ultrasound_config.scan_fov);
    cmd_set_scan_resolution(ultrasound_config.scan_resolution);
    cmd_set_sample_rate(ultrasound_config.sample_rate);
    cmd_set_max_fps(ultrasound_config.max_fps);
    cmd_set_image_processing(ultrasound_config.image_processing);
    cmd_set_tx_config(ultrasound_config.tx_config);
    cmd_set_tx_bf_config_override(ultrasound_config.tx_bf_config);
    cmd_set_tx_reset(ultrasound_config.tx_reset);
    cmd_set_voltage(ultrasound_config.voltage);
    cmd_set_bus_config(ultrasound_config.bus_config);

    return ESP_OK;
}

/**
 * @brief Calculate the total image size based on current configuration
 * 
 * @return Total image size in bytes
 */
uint32_t config_get_image_size(void) {
    // Calculate total size (each sample is 2 bytes)
    return config_get_scan_depth() * config_get_scan_resolution() * 2;
}
