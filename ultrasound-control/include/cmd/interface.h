#ifndef CMD_INTERFACE_H
#define CMD_INTERFACE_H

#include "esp_err.h"

esp_err_t send_cmd(const uint8_t header, const uint8_t data);
esp_err_t handle_cmd (const uint8_t header, const uint8_t data);

#endif
