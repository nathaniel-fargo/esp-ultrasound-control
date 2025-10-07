#ifndef FPGA_GPIO_H
#define FPGA_GPIO_H

#include "driver/spi_master.h"

#define CCLK_GPIO_PIN           6    // SCLK pin for SPI (CCLK)
#define PROGRAM_B_GPIO_PIN      21
#define INIT_B_GPIO_PIN         7
#define DONE_GPIO_PIN           2
#define SERIAL_OUT_GPIO_PIN     15   // MOSI pin for SPI (DIN)

// Adjust as needed
#define SPI_HOST_USED          SPI2_HOST
#define SPI_CLOCK_SPEED_HZ     50000000 // 50 MHz


#endif // FPGA_GPIO_H
