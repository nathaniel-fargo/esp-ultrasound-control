#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>
#include "esp_err.h"
#include "control/init.h" // Include init.h for init_config_t

// Parameter Ranges
#define MAX_FRAME_RATE          60      // 60 Hz
#define MAX_SCAN_FOV            120     // degrees
#define MIN_SCAN_FOV            6       // degrees
#define MAX_SCAN_RESOLUTION     192     // (1-192 scanlines)
#define MIN_SCAN_RESOLUTION     1
#define MAX_SAMPLE_RATE         12      // (x*25/9 MSps)
#define MIN_SAMPLE_RATE         6
#define MAX_VOLTAGE             80      // 80V
#define MIN_VOLTAGE             30      // 30V

// Scan depth values
#define SCAN_DEPTH_2CM 0
#define SCAN_DEPTH_4CM 1
#define SCAN_DEPTH_6CM 2
#define SCAN_DEPTH_8CM 3
#define SCAN_DEPTH_10CM 4
#define SCAN_DEPTH_12CM 5
#define SCAN_DEPTH_14CM 6
#define SCAN_DEPTH_16CM 7

// Scan resolution values
#define SCAN_RESOLUTION_32 0
#define SCAN_RESOLUTION_64 1
#define SCAN_RESOLUTION_128 2
#define SCAN_RESOLUTION_256 3
#define SCAN_RESOLUTION_512 4

typedef struct {
    uint8_t scan_depth;
    uint8_t scan_fov;
    uint8_t scan_resolution;
    uint8_t sample_rate;
    uint8_t max_fps;
    uint8_t image_processing;
    uint8_t tx_config;
    uint8_t tx_bf_config;
    uint8_t tx_reset;
    uint8_t bus_config;
    uint8_t voltage;
} ultrasound_config_t;

// Configuration Functions
void set_config(const ultrasound_config_t *config);
esp_err_t cmd_set_scan_depth(uint8_t depth);
esp_err_t cmd_get_scan_depth();
uint32_t config_get_scan_depth();
esp_err_t cmd_set_scan_fov(uint8_t fov);
esp_err_t cmd_get_scan_fov();
uint8_t config_get_scan_fov();
esp_err_t cmd_set_scan_resolution(uint8_t resolution);
esp_err_t cmd_get_scan_resolution();
uint16_t config_get_scan_resolution();
esp_err_t cmd_set_sample_rate(uint8_t sample_rate);
esp_err_t cmd_get_sample_rate();
float config_get_sample_rate();
esp_err_t cmd_set_max_fps(uint8_t max_fps);
uint8_t config_get_max_fps();
esp_err_t cmd_set_image_processing(uint8_t image_processing);
esp_err_t cmd_get_image_processing();
esp_err_t cmd_set_tx_config(uint8_t tx_config);
esp_err_t cmd_get_tx_config();
esp_err_t cmd_set_tx_bf_config(uint8_t tx_bf_config);
esp_err_t cmd_set_tx_bf_config_override(uint8_t tx_bf_config);
esp_err_t cmd_get_tx_bf_config();
esp_err_t cmd_set_tx_reset(uint8_t tx_reset);
esp_err_t cmd_get_tx_reset();
esp_err_t cmd_set_bus_config(uint8_t bus_config);
esp_err_t cmd_set_voltage(uint8_t voltage);
esp_err_t config_set_voltage(float voltage);
esp_err_t cmd_get_voltage();
float config_get_voltage();
uint32_t config_get_image_size(void);
esp_err_t config_fpga();

#endif // CONFIG_H
