#ifndef PROGRAM_FPGA_H
#define PROGRAM_FPGA_H

#include "esp_err.h"

/**
 * @brief Prepare the FPGA for programming.
 *
 * Initializes the GPIOs and SPI bus for programming the FPGA.
 *
 * @return
 *  - ESP_OK: FPGA programming is ready.
 *  - ESP_FAIL: An error occurred during initialization.
 */
esp_err_t prepare_program_fpga();

/**
 * @brief Program the FPGA with a bitstream file.
 *
 * Reads a bitstream file from the filesystem and sends it to the FPGA using
 * slave serial mode.
 *
 * @param filename The name of the bitstream file to program.
 *
 * @return
 *  - ESP_OK: FPGA programming was successful.
 *  - ESP_FAIL: An error occurred during programming.
 *  - ESP_ERR_TIMEOUT: Timeout occurred waiting for INIT_B or DONE pins.
 */
esp_err_t program_fpga(char* filename);

#endif // PROGRAM_FPGA_H