#ifndef SCAN_H
#define SCAN_H

#include "esp_err.h"
#include <stdbool.h>

// Core scan control functions

void fpga_scan_on();
void fpga_scan_off();
bool get_fpga_scanning();
esp_err_t prep_scan(void);
esp_err_t takedown_scan(void);
esp_err_t start_scan_fpga(bool continuous);
esp_err_t start_scan_transfer(void);
esp_err_t stop_scan_transfer(void);
esp_err_t stop_scanning(void);

#endif