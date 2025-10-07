#ifndef WIFI_SOCKET_H
#define WIFI_SOCKET_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

// Default buffer size for ultrasound data
#define ULTRASOUND_BUFFER_SIZE 800
#define ULTRASOUND_BUFFER_SIZE_WORDS (ULTRASOUND_BUFFER_SIZE / 2)

// Packet structure for ultrasound data
typedef struct {
    uint32_t sequence;           // Packet sequence number
    uint32_t total_image_size;   // Total size of the image in bytes
    uint32_t byte_offset;        // Offset of this packet's data in image
    uint32_t data_size;          // Size of data in bytes
    uint16_t data[ULTRASOUND_BUFFER_SIZE_WORDS];               // Pointer to data buffer (not a flexible array)
} ultrasound_packet_t;

#define ULTRASOUND_PACKET_HEADER_SIZE sizeof(uint32_t) * 4

#define MAX_BUFFER_SIZE sizeof(ultrasound_packet_t) + 32

/**
 * @brief Initialize the packet pool and WiFi streaming subsystem
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_stream_init(void);

/**
 * @brief Get an ultrasound packet from the pool
 * 
 * @return Pointer to an ultrasound_packet_t or NULL if pool is full
 */
ultrasound_packet_t* get_packet_from_pool(void);

/**
 * @brief Return a packet to the pool
 * 
 * @param packet Packet to return to the pool
 * @return ESP_OK if successful, ESP_FAIL otherwise
 */
esp_err_t return_packet_to_pool(ultrasound_packet_t* packet);

/**
 * @brief Queue data for sending over UDP
 * 
 * @param packet Pointer to ultrasound packet (ownership is transferred to the queue)
 * @param len Length of data in bytes (header + data)
 * @param is_last_chunk Whether this is the last chunk of the image
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t queue_data_for_sending(ultrasound_packet_t *packet, size_t len, bool is_last_chunk);

/**
 * @brief WiFi streaming task
 * 
 * @param pvParameters Task parameters (not used)
 */
void wifi_task(void *pvParameters);

/**
 * @brief Get the WiFi stream status
 * 
 * @return true if WiFi stream is initialized, false otherwise
 */
bool get_wifi_stream_status(void);

/**
 * @brief Test function to verify queue functionality
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_test_queue(void);

/**
 * @brief Update the destination IP address for UDP communication
 * 
 * This function should be called when a client connects or disconnects in AP mode
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t update_udp_destination(void);

/**
 * @brief Enable or disable WiFi data transfer
 * 
 * @param enabled True to enable data transfer, false to disable
 * @return ESP_OK on success
 */
esp_err_t wifi_set_transfer_enabled(bool enabled);

/**
 * @brief Clear all pending data in the WiFi queue
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_clear_all_data(void);

/**
 * @brief Check if WiFi data transfer is enabled
 * 
 * @return True if data transfer is enabled, false otherwise
 */
bool wifi_get_transfer_enabled(void);

/**
 * @brief Checks if there's room in the WiFi send buffer
 * 
 * @return true if there's room, false if buffer is too full
 */
bool wifi_buffer_has_room(void);

/**
 * @brief Reset transfer completion status
 * 
 * Should be called when starting a new image or scan
 */
esp_err_t wifi_reset_transfer_status(void);

/**
 * @brief Check if all data has been processed
 * 
 * @return true if all data, including the last chunk, has been processed
 */
bool wifi_transfer_complete(void);

/**
 * @brief Check if a device is connected to receive UDP data
 * 
 * @return true if a device is connected, false otherwise
 */
bool wifi_is_device_connected(void);

/**
 * @brief Enable or disable WiFi connectivity enforcement
 * 
 * When enforcement is enabled, functions will check for actual connectivity
 * When disabled, functions will bypass connectivity checks and always return success
 *
 * @param enforce True to enforce WiFi connectivity, false to bypass
 * @return ESP_OK on success
 */
esp_err_t wifi_set_enforce_connectivity(bool enforce);

/**
 * @brief Get the current enforcement status
 * 
 * @return True if WiFi connectivity is being enforced, false if bypassed
 */
bool wifi_get_enforce_connectivity(void);

/**
 * @brief Send all data in the queue
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_send_all_data(void);

#endif // WIFI_SOCKET_H
