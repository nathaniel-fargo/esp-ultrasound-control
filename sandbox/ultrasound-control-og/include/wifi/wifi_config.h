#ifndef WIFI_CONFIG_H
#define WIFI_CONFIG_H

#include <stdint.h>
#include "esp_err.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "freertos/event_groups.h"
#include "sdkconfig.h"

// WiFi configuration
#ifndef CONFIG_WIFI_SSID
#define CONFIG_WIFI_SSID "ULink"
#endif

#ifndef CONFIG_WIFI_PASSWORD
#define CONFIG_WIFI_PASSWORD "u146v3q2534752"
#endif

#ifndef CONFIG_TCP_SERVER_IP
#define CONFIG_TCP_SERVER_IP "10.17.4.153"
#endif

#ifndef CONFIG_TCP_SERVER_PORT
#define CONFIG_TCP_SERVER_PORT 5555
#endif

// AP mode configuration
#ifndef CONFIG_AP_SSID
#define CONFIG_AP_SSID "ESP32-UltrasoundAP"
#endif

#ifndef CONFIG_AP_PASSWORD
#define CONFIG_AP_PASSWORD "ultrasound123"
#endif

#ifndef CONFIG_AP_CHANNEL
#define CONFIG_AP_CHANNEL 1
#endif

#ifndef CONFIG_AP_MAX_CONNECTIONS
#define CONFIG_AP_MAX_CONNECTIONS 4
#endif

// Convenience macros for the code
#define WIFI_SSID CONFIG_WIFI_SSID
#define WIFI_PASS CONFIG_WIFI_PASSWORD
#define SERVER_IP CONFIG_TCP_SERVER_IP
#define SERVER_PORT CONFIG_TCP_SERVER_PORT

// AP mode macros
#define AP_SSID CONFIG_AP_SSID
#define AP_PASS CONFIG_AP_PASSWORD
#define AP_CHANNEL CONFIG_AP_CHANNEL
#define AP_MAX_CONN CONFIG_AP_MAX_CONNECTIONS

// Other definitions
#define WIFI_MAXIMUM_RETRY  5
#define WIFI_RETRY_DELAY_MS 1000

// Packet header markers
#define IMAGE_START_MARKER 0x2000
#define SCANLINE_START_MARKER 0x2100
#define IMAGE_END_MARKER 0x2200
#define DATA_MASK 0x8000  // MSB must be 1 for valid data

// Maximum UDP packet size (to avoid fragmentation)
#define MAX_UDP_PACKET_SIZE 1400
#define MAX_DATA_WORDS ((MAX_UDP_PACKET_SIZE - sizeof(ultrasound_packet_t)) / sizeof(uint16_t))

// Packet structure for ultrasound data
typedef struct __attribute__((packed)) {
    uint32_t sequence;           // Packet sequence number
    uint32_t total_image_size;   // Total size of the image in bytes
    uint32_t byte_offset;        // Offset of this packet's data in image
    uint32_t data_size;         // Size of data in bytes
    uint16_t data[];            // Flexible array of 16-bit words
} ultrasound_packet_t;

/**
 * @brief Initialize WiFi station mode and connect to the configured AP
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_init_sta(void);

/**
 * @brief Initialize WiFi access point (AP) mode
 * 
 * This sets up the ESP32 as an access point that other devices can connect to.
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_init_ap(void);

/**
 * @brief Set up UDP socket for data transmission
 * 
 * This function creates and configures a UDP socket for sending data.
 * It should be called after WiFi is initialized and connected.
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t wifi_setup_udp_socket(void);

/**
 * @brief Send echo data over UDP connection
 * 
 * @param data Pointer to the data buffer
 * @param len Length of the data to send
 * @return ESP_OK on success, error code on failure
 */
esp_err_t wifi_send_echo_data(const uint8_t* data, size_t len);

/**
 * @brief Configure WiFi for maximum performance
 * 
 * Sets up WiFi parameters for optimal throughput:
 * - Disables power saving
 * - Sets maximum TX power
 * - Configures for 802.11n and 40MHz bandwidth
 */
void configure_wifi_performance(void);

/**
 * @brief Task that performs WiFi bandwidth testing
 * 
 * @param pvParameters Task parameters (unused)
 */
void wifi_test_task(void *pvParameters);

/**
 * @brief Initialize WiFi in AP mode and set up UDP socket
 * 
 * This function sets up the ESP32 as an access point and configures
 * a UDP socket for data transmission.
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t wifi_init_ap_with_socket(void);

#endif // WIFI_CONFIG_H 