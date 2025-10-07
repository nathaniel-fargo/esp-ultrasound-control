#ifndef SETUP_H
#define SETUP_H

#include <stdbool.h>
#include "esp_err.h"

/**
 * @brief Configuration structure for system initialization
 */
typedef struct {
    bool init_shutdown;      // Initialize shutdown handler
    bool init_gpio;          // Initialize GPIO pins
    bool init_i2c;           // Initialize I2C interface
    bool init_hv;            // Initialize HV supplies
    bool init_wifi;          // Initialize WiFi interface
    bool enforce_wifi;       // Enforce WiFi connectivity (require device connection)
    bool init_uart;          // Initialize UART interface
    bool init_bus_stream;    // Initialize bus stream
    bool init_filesystem;    // Initialize filesystem
    bool init_fpga;          // Initialize FPGA interface
    bool init_ctrl;          // Initialize control task
} init_config_t;


esp_err_t init_fpga();
esp_err_t init_system(init_config_t *config);
bool get_system_initialized();

#endif // SETUP_H
