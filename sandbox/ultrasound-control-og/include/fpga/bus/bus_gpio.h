// fpga_bus_gpio.h
#pragma once

#include "driver/dedic_gpio.h"  // Add this for dedic_gpio_bundle_handle_t

#define FPGA_DATA_0 12
#define FPGA_DATA_1 13
#define FPGA_DATA_2 14
#define FPGA_DATA_3 10
#define FPGA_DATA_4 11
#define FPGA_DATA_5 17
#define FPGA_DATA_6 9
#define FPGA_DATA_7 16

#define FPGA_CLK 18
#define FPGA_OE_B 8   // High: FPGA drives bus; Low: MCU drives bus
#define FPGA_SEN 1  // Active high transaction signal

// Array of Data GPIOs
static const int data_pins[8] = {
    FPGA_DATA_0, FPGA_DATA_1, FPGA_DATA_2, FPGA_DATA_3,
    FPGA_DATA_4, FPGA_DATA_5, FPGA_DATA_6, FPGA_DATA_7
};

extern dedic_gpio_bundle_handle_t data_bundle;  // Will handle both data and clock