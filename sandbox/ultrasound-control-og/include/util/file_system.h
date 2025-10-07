#ifndef FILE_SYSTEM_H
#define FILE_SYSTEM_H

#include "esp_err.h"

// Function to initialize littlefs file system
esp_err_t init_filesystem(void);

// Function to print the bitstream file
esp_err_t print_bitstream(void);

#endif // FILE_SYSTEM_H