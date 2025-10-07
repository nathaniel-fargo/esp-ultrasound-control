#ifndef UART_H
#define UART_H

#include "esp_err.h"
#include "stdbool.h"

esp_err_t init_uart();
bool get_uart_status();
void clear_uart_status();
esp_err_t send_uart_cmd(const uint16_t cmd);

#endif