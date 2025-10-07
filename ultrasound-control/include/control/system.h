#ifndef START_H
#define START_H

#include "esp_err.h"
#include <stdbool.h>

esp_err_t start_system (void);

esp_err_t stop_system (void);

bool get_system_running(void);

#endif // START_H
