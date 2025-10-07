#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

#include "driver/dedic_gpio.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "ultrasound/ultrasound_config.h"
#include "fpga/bus/bus_gpio.h"
#include "fpga/bus/bus_write_bf_config.h"
#include "fpga/bus/bus_utils.h"

#define BF_CONFIG_CHUNK_SIZE 256
#define IDLE_CLOCK_CYCLES 8

static const char *TAG = "BF_CONFIG";
static FILE *config_file = NULL;
static bool initialization_complete = false;
static size_t total_bytes_written = 0;

void bus_write_bf_config_reset(void) {
    if (config_file != NULL) {
        fclose(config_file);
        config_file = NULL;
    }
    initialization_complete = false;
    total_bytes_written = 0;
}

esp_err_t bus_write_bf_config_init(void) {

    bus_write_bf_config_reset();
    
    config_file = fopen("/littlefs/pulse_beamform_config.hex", "rb");
    if (config_file == NULL) {
        ESP_LOGE(TAG, "Failed to open pulse_beamform_config.hex");
        return ESP_ERR_NOT_FOUND;
    }

    initialization_complete = true;
    
    return ESP_OK;
}

bf_config_status_t bus_write_bf_config(dedic_gpio_bundle_handle_t data_bundle, 
                                     uint32_t data_out_mask) 
{
    if (!initialization_complete || config_file == NULL) {
        ESP_LOGE(TAG, "Configuration not initialized");
        return BF_CONFIG_NOT_INITIALIZED;
    }

    uint8_t buffer[BF_CONFIG_CHUNK_SIZE];
    size_t bytes_read = fread(buffer, 1, BF_CONFIG_CHUNK_SIZE, config_file);
    
    if (bytes_read == 0) {
        if (feof(config_file)) {
            gpio_set_level(FPGA_SEN, 1);  // Set SEN high at end of transmission
            return BF_CONFIG_SUCCESS;
        }
        return BF_CONFIG_READ_ERROR;
    }

    // Write chunk of data
    gpio_set_level(FPGA_SEN, 0);  // Set SEN low before data transmission
    for (size_t i = 0; i < bytes_read; i++) {
        dedic_gpio_bundle_write(data_bundle, data_out_mask, buffer[i]);

        // ESP_LOGI(TAG, "Wrote byte %d of %x: %02x", i, bytes_read, buffer[i]);
        
        // Use regular GPIO for clock
        bus_precise_delay_cycles(10);
        gpio_set_level(FPGA_CLK, 0);
        bus_precise_delay_cycles(20);
        gpio_set_level(FPGA_CLK, 1);
        bus_precise_delay_cycles(10);

        // read data back
        // uint8_t data =dedic_gpio_bundle_read_in(data_bundle);
        // print the data in hex with 2 digit hex
        // ESP_LOGI(TAG, "Read byte %d of %d: %02x", i, bytes_read, data);
        
    }
    gpio_set_level(FPGA_SEN, 1);  // Set SEN high after data transmission

    return BF_CONFIG_IN_PROGRESS;
}