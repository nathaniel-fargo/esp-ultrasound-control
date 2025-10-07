#ifndef WIFI_CONFIG_H
#define WIFI_CONFIG_H

#include <stdint.h>
#include "esp_err.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "freertos/event_groups.h"
#include "sdkconfig.h"

// Choose the Wi‑Fi mode by setting WIFI_MODE_CONFIG to one of these values:
#define WIFI_MODE_STA 1
#define WIFI_MODE_AP  2

// Default Wi-Fi mode
#ifndef WIFI_MODE_CONFIG
#define WIFI_MODE_CONFIG WIFI_MODE_STA
#endif

// Select which STA network to use (only applies in STA mode)
#ifndef NETWORK_SEL
#define NETWORK_SEL 1
#endif

// Maximum number of connection retries before switching to AP mode
#define MAX_STA_CONNECTION_RETRIES 2

// UDP configuration
// Default UDP server IP - will be overridden in AP mode with connected client's IP
#define UDP_PORT            5555

// Server IP addresses for different networks (used in STA mode)
#define SERVER_IP_NETWORK_1 "10.17.31.156"  // Server IP for network 1 (ULink)
#define SERVER_IP_NETWORK_2 "192.168.1.100" // Server IP for network 2 (NETGEAR20)
#define SERVER_IP_DEFAULT   SERVER_IP_NETWORK_1 // Default server IP

// STA mode network configurations
#define STA_WIFI_SSID_1     "ULink"
#define STA_WIFI_PASS_1     "u146v3q2534752"
#define STA_WIFI_SSID_2     "NETGEAR20"
#define STA_WIFI_PASS_2     "giftedskates397"

// AP mode configuration
#define AP_WIFI_SSID        "ultrasound-esp32"
#define AP_WIFI_PASS        "ultrasound123"
#define AP_DEFAULT_IP       "192.168.4.2"

// Get selected network configuration
#if NETWORK_SEL == 1
#define STA_WIFI_SSID       STA_WIFI_SSID_1
#define STA_WIFI_PASS       STA_WIFI_PASS_1
#define SERVER_IP           SERVER_IP_NETWORK_1
#elif NETWORK_SEL == 2
#define STA_WIFI_SSID       STA_WIFI_SSID_2
#define STA_WIFI_PASS       STA_WIFI_PASS_2
#define SERVER_IP           SERVER_IP_NETWORK_2
#else
#define STA_WIFI_SSID       STA_WIFI_SSID_1
#define STA_WIFI_PASS       STA_WIFI_PASS_1
#define SERVER_IP           SERVER_IP_DEFAULT
#endif

// Event group bits for WiFi status
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define AP_STARTED_BIT     BIT2
#define AP_CLIENT_CONNECTED_BIT BIT3

#endif // WIFI_CONFIG_H
