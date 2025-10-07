#ifndef WIFI_INIT_H
#define WIFI_INIT_H

#include "esp_err.h"
#include "stdbool.h"
#include "freertos/event_groups.h"

// Initialize WiFi
esp_err_t wifi_init(void);

// Initialize WiFi in station mode
esp_err_t wifi_init_sta(void);

// Initialize WiFi in AP mode
esp_err_t wifi_init_ap(void);

// Wait for WiFi connection
esp_err_t wifi_wait_for_connection(void);

// Function to get WiFi status
bool get_wifi_status(void);

// Function to log WiFi status
void log_wifi_status(void);

// Function to get the connected client's IP address in AP mode
// Returns a pointer to the IP string or NULL if no client is connected
const char* get_connected_client_ip(void);

// Function to get the WiFi event group handle
EventGroupHandle_t get_wifi_event_group(void);

// test_wifi_connection function has been removed due to compilation issues

#endif
