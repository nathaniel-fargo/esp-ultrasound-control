#ifndef BUS_WRITE_BF_CONFIG_H
#define BUS_WRITE_BF_CONFIG_H

#include <stdint.h>
#include <stddef.h>
#include "driver/dedic_gpio.h"
#include "esp_err.h"

// Status codes for beamform config operations
typedef enum {
    BF_CONFIG_SUCCESS = 0,
    BF_CONFIG_IN_PROGRESS = 1,
    BF_CONFIG_FILE_ERROR = -1,
    BF_CONFIG_READ_ERROR = -2,
    BF_CONFIG_NOT_INITIALIZED = -3
} bf_config_status_t;

// Initialize the beamform configuration system
esp_err_t bus_write_bf_config_init(void);

// Reset the beamform configuration state
void bus_write_bf_config_reset(void);

// Write next chunk of beamform configuration data
// Returns:
// - BF_CONFIG_SUCCESS when file is completely written
// - BF_CONFIG_IN_PROGRESS when more data needs to be written
// - Error codes for various failure conditions
bf_config_status_t bus_write_bf_config(dedic_gpio_bundle_handle_t data_bundle, 
                                     uint32_t data_out_mask);

#endif // BUS_WRITE_BF_CONFIG_H