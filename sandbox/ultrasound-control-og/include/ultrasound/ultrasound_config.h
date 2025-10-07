#ifndef ULTRASOUND_CONFIG_H
#define ULTRASOUND_CONFIG_H

#include <stdint.h>
#include "esp_err.h"
#include "ultrasound/ultrasound_gpio.h"

// Parameter Ranges
#define MIN_FRAME_RATE             1
#define MAX_FRAME_RATE             120
#define MAX_SCAN_DEPTH            255     // ((x+1)*32 samples)
#define MIN_SCAN_DEPTH            1
#define MAX_SCAN_FOV             90      // degrees
#define MIN_SCAN_FOV             6       // degrees
#define MAX_SCAN_RESOLUTION      255     // (2-256 scanlines)
#define MIN_SCAN_RESOLUTION      1
#define MAX_SAMPLE_RATE          12      // (x*25/9 MSps)
#define MIN_SAMPLE_RATE          6

// Configuration structure
typedef struct {
    uint8_t scan_depth;              // Depth setting (1-255)
    uint8_t scan_fov;               // Field of view in degrees (6-90)
    uint8_t scan_resolution;        // Number of scanlines (1-255)
    uint8_t scanline_sample_rate;   // Sample rate setting (6-12)
    uint8_t image_processing_options; // Image processing flags
    uint8_t tx_config;             // Transmit configuration
    uint8_t tx_bf_config;          // Transmit beamforming configuration
    uint8_t tx_reset;              // Transmit reset state
    uint8_t uc_bus_status;         // UC echo bus status    
    uint8_t scan_without_sources;  // Scan without sources
    uint8_t ft_bus_status;         // FT bus status
} ultrasound_config_t;

// Initialization
esp_err_t init_ultrasound_config(void);

// Scan depth functions
void ultrasound_tx_set_scan_depth(void);
void ultrasound_rx_set_scan_depth(uint8_t depth);
void ultrasound_rx_get_scan_depth(void);

// Scan FOV functions
void ultrasound_tx_set_scan_fov(void);
void ultrasound_rx_set_scan_fov(uint8_t fov);
void ultrasound_rx_get_scan_fov(void);

// Scan resolution functions
void ultrasound_tx_set_scan_resolution(void);
void ultrasound_rx_set_scan_resolution(uint8_t resolution);
void ultrasound_rx_get_scan_resolution(void);

// Sample rate functions
void ultrasound_tx_set_scanline_sample_rate(void);
void ultrasound_rx_set_scanline_sample_rate(uint8_t sample_rate);
void ultrasound_rx_get_scanline_sample_rate(void);

// Image processing functions
void ultrasound_tx_set_image_processing_options(void);
void ultrasound_rx_set_image_processing_options(uint8_t options);
void ultrasound_rx_get_image_processing_options(void);

// TX configuration functions
void ultrasound_tx_set_tx_config(void);
void ultrasound_rx_set_tx_config(uint8_t config);
void ultrasound_rx_get_tx_config(void);

// TX beamforming functions
void ultrasound_tx_set_tx_bf_config(void);
void ultrasound_rx_set_tx_bf_config(uint8_t config);
void ultrasound_rx_get_tx_bf_config(void);

// TX reset functions
void ultrasound_rx_set_tx_reset(uint8_t reset);
void ultrasound_rx_get_tx_reset(void);

#endif // ULTRASOUND_CONFIG_H