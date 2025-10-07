// this module should take in buffers of data and stream them over UDP to
// a host computer.

#include <string.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <fcntl.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_wifi.h"
#include "esp_netif.h"  // Add this for the newer networking API
#include "esp_heap_caps.h"  // For heap allocation functions

#include "wifi/socket.h"
#include "wifi/config.h"
#include "wifi/init.h"
#include "cmd/config.h"
#include "control/task.h"  // Include for control task notification

static const char *TAG = "wifi_socket";

bool wifi_stream_initialized = false;
// Flag to control whether data transfer is enabled
static bool wifi_transfer_enabled = false;

// Flag to control whether to enforce WiFi connectivity checks
static bool wifi_enforce_connectivity = true;

// Flag to cache the device connection status
static bool wifi_device_connected = false;

// Define the maximum size of data buffer to send
#define DATA_QUEUE_SIZE 50   // Increased to handle more packets in flight
#define PACKET_POOL_SIZE DATA_QUEUE_SIZE

// Socket handle
static int sock = -1;
static struct sockaddr_in dest_addr;

// Static pool for ultrasound packets
static ultrasound_packet_t packet_pool[PACKET_POOL_SIZE] __attribute__((aligned(32)));
static bool packet_in_use[PACKET_POOL_SIZE] = {0};
static StaticSemaphore_t packet_pool_mutex_buffer;
static SemaphoreHandle_t packet_pool_mutex = NULL;

// Queue for ultrasound packet pointers
static StaticQueue_t data_queue_buffer;
static uint8_t data_queue_storage[DATA_QUEUE_SIZE * sizeof(ultrasound_packet_t*)];
static QueueHandle_t data_queue = NULL;

// Define a new command queue and command types
typedef enum {
    WIFI_CMD_ENABLE,     // Enable data transfer
    WIFI_CMD_DISABLE,    // Disable data transfer
    WIFI_CMD_CLEAR       // Clear all pending data
} wifi_cmd_type_t;

typedef struct {
    wifi_cmd_type_t type;
} wifi_cmd_t;

// Queue for control commands - STATICALLY ALLOCATED
#define CMD_QUEUE_SIZE 10
static StaticQueue_t cmd_queue_buffer;
static uint8_t cmd_queue_storage[CMD_QUEUE_SIZE * sizeof(wifi_cmd_t)];
static QueueHandle_t cmd_queue = NULL;

// Add declaration for the event group handle from init.c
extern EventGroupHandle_t get_wifi_event_group(void);
#define AP_CLIENT_CONNECTED_BIT BIT3

// Pre-allocated socket options
static int max_socket_send_buffer = 256000;  // Increased to 512KB socket buffer

// Add flow control variables
static uint32_t last_send_time = 0;
static uint32_t send_interval = 0;  // Dynamic send interval in ticks
static const uint32_t MIN_SEND_INTERVAL = 0;  // Minimum ticks between sends
static const uint32_t MAX_SEND_INTERVAL = 3; // Maximum ticks between sends
static const uint32_t BACKOFF_FACTOR = 2;     // How much to increase interval on error
static const uint32_t RECOVERY_FACTOR = 1;    // How much to decrease interval on success

// Function prototypes
bool update_device_connection_status(void);

/**
 * @brief Initialize the packet pool
 */
static void init_packet_pool(void) {
    // Create mutex for the packet pool if it doesn't exist
    if (packet_pool_mutex == NULL) {
        packet_pool_mutex = xSemaphoreCreateMutexStatic(&packet_pool_mutex_buffer);
        if (packet_pool_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create packet pool mutex");
            return;
        }
    }

    // Initialize all pool items as not in use
    if (xSemaphoreTake(packet_pool_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        for (int i = 0; i < PACKET_POOL_SIZE; i++) {
            packet_in_use[i] = false;
        }
        xSemaphoreGive(packet_pool_mutex);
    }
    
    ESP_LOGI(TAG, "Initialized packet pool with %d slots of %d bytes each", 
             PACKET_POOL_SIZE, (int)sizeof(ultrasound_packet_t));
}

/**
 * @brief Get a packet from the pool
 * 
 * @return Pointer to an ultrasound_packet_t or NULL if pool is full
 */
ultrasound_packet_t* get_packet_from_pool(void) {
    if (packet_pool_mutex == NULL) {
        init_packet_pool();
    }

    ultrasound_packet_t* result = NULL;

    if (xSemaphoreTake(packet_pool_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        for (int i = 0; i < PACKET_POOL_SIZE; i++) {
            if (!packet_in_use[i]) {
                packet_in_use[i] = true;
                result = &packet_pool[i];
                break;
            }
        }
        xSemaphoreGive(packet_pool_mutex);
    }

    if (result == NULL) {
        ESP_LOGE(TAG, "Failed to get packet from pool - all packets in use");
    }

    return result;
}

/**
 * @brief Return a packet to the pool
 * 
 * @param packet Packet to return to the pool
 * @return ESP_OK if successful, ESP_FAIL otherwise
 */
esp_err_t return_packet_to_pool(ultrasound_packet_t* packet) {
    if (packet == NULL || packet_pool_mutex == NULL) {
        return ESP_FAIL;
    }

    esp_err_t result = ESP_FAIL;

    if (xSemaphoreTake(packet_pool_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        const uintptr_t packet_addr = (uintptr_t)packet;
        const uintptr_t pool_start = (uintptr_t)packet_pool;
        const uintptr_t pool_end = pool_start + (PACKET_POOL_SIZE * sizeof(ultrasound_packet_t));
        
        if (packet_addr >= pool_start && packet_addr < pool_end) {
            size_t index = (packet_addr - pool_start) / sizeof(ultrasound_packet_t);
            if (index < PACKET_POOL_SIZE) {
                packet_in_use[index] = false;
                result = ESP_OK;
            }
        }
        
        xSemaphoreGive(packet_pool_mutex);
    }

    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Failed to return packet to pool - not found in pool");
    }

    return result;
}

/**
 * @brief Initialize UDP socket for streaming
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
static esp_err_t init_udp_socket(void) {
    // Log available memory before socket creation
    ESP_LOGI(TAG, "Free heap before socket init: %lu bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "Free DMA-capable memory: %u bytes", 
             heap_caps_get_free_size(MALLOC_CAP_DMA));

    // Create socket
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d (%s)", errno, strerror(errno));
        return ESP_FAIL;
    }
    
    // Set up destination address
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(UDP_PORT);
    
    // Determine the destination IP address based on WiFi mode
    const char* target_ip = NULL;
    
    // Get current WiFi mode
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get WiFi mode");
        close(sock);
        return ESP_FAIL;
    }
    
    if (mode == WIFI_MODE_AP) {
        // In AP mode, try to get the connected client's IP
        const char* client_ip = get_connected_client_ip();
        if (client_ip != NULL && strlen(client_ip) > 0) {
            // Use the dynamically detected client IP
            target_ip = client_ip;
            ESP_LOGI(TAG, "Using connected client's IP: %s", target_ip);
        } else {
            // No client connected yet, use default AP client IP
            target_ip = AP_DEFAULT_IP;
            ESP_LOGI(TAG, "No client connected yet, using default AP client IP: %s", target_ip);
        }
    } else {
        // In STA mode, use the configured server IP from config.h
        target_ip = SERVER_IP;
        ESP_LOGI(TAG, "Using server IP for STA mode: %s", target_ip);
    }
    
    // Convert IP address string to binary
    if (inet_aton(target_ip, &dest_addr.sin_addr) == 0) {
        ESP_LOGE(TAG, "Invalid destination IP address: %s", target_ip);
        close(sock);
        return ESP_FAIL;
    }
    
    // Set socket options for better performance
    int opt_val = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt_val, sizeof(opt_val));
    
    // Set larger send buffer size
    setsockopt(sock, SOL_SOCKET, SO_SNDBUF, &max_socket_send_buffer, sizeof(max_socket_send_buffer));
    
    // Verify the buffer size was set
    int actual_size = 0;
    socklen_t size_len = sizeof(actual_size);
    if (getsockopt(sock, SOL_SOCKET, SO_SNDBUF, &actual_size, &size_len) == 0) {
        ESP_LOGI(TAG, "Socket send buffer size: requested=%d, actual=%d bytes", 
                 max_socket_send_buffer, actual_size);
    }
    
    // Set non-blocking mode
    // fcntl(sock, F_SETFL, O_NONBLOCK);
    
    // Disable Nagle's algorithm (not needed for UDP, but good practice)
    // opt_val = 1;
    // setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &opt_val, sizeof(opt_val));
    
    // Set high priority for our traffic
    // int tos = 0x10;  // IPTOS_LOWDELAY
    // setsockopt(sock, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
    
    // Log memory after socket creation
    ESP_LOGI(TAG, "Free heap after socket init: %lu bytes", esp_get_free_heap_size());
    
    // Update the device connection status after socket initialization
    update_device_connection_status();
    
    return ESP_OK;
}

/**
 * @brief Initialize WiFi streaming subsystem
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_stream_init(void) {

    if (!get_wifi_status()) {
        ESP_LOGE(TAG, "WiFi configuration not initialized, initializing WiFi...");
        esp_err_t ret = wifi_init();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize WiFi");
            return ret;
        }
    } else if (get_wifi_stream_status()) {
        return ESP_OK;
    }

    // Initialize the packet pool
    init_packet_pool();

    // Create statically allocated queue for ultrasound packets
    data_queue = xQueueCreateStatic(DATA_QUEUE_SIZE, sizeof(ultrasound_packet_t*),
                                    data_queue_storage, &data_queue_buffer);
    if (data_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create data queue");
        return ESP_FAIL;
    } else {
        ESP_LOGI(TAG, "Data queue created with size %d and each having a size of %d bytes", DATA_QUEUE_SIZE, sizeof(ultrasound_packet_t*));
    }
    
    cmd_queue = xQueueCreateStatic(CMD_QUEUE_SIZE, sizeof(wifi_cmd_t),
                                   cmd_queue_storage, &cmd_queue_buffer);
    if (cmd_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create command queue");
        return ESP_FAIL;
    }

    // Initialize UDP socket
    esp_err_t result = init_udp_socket();
    if (result != ESP_OK) {
        ESP_LOGI(TAG, "Failed to initialize UDP socket");
        return result;
    }
    
    // Set the initialized flag before creating the task
    wifi_stream_initialized = true;
    
    // Log current heap state before creating task
    ESP_LOGI(TAG, "Free heap before task creation: %lu bytes", esp_get_free_heap_size());
    
    // Create WiFi task with increased stack size
    static StaticTask_t wifi_task_buffer;
    static StackType_t wifi_task_stack[4096];
    TaskHandle_t task_handle = xTaskCreateStatic(
        wifi_task,
        "wifi_task",
        4096,
        NULL,
        10,
        wifi_task_stack,
        &wifi_task_buffer);
    
    if (task_handle == NULL) {
        ESP_LOGE(TAG, "Failed to create WiFi task");
        vQueueDelete(cmd_queue);
        cmd_queue = NULL;
        vQueueDelete(data_queue);
        data_queue = NULL;
        close(sock);
        wifi_stream_initialized = false;  // Reset the flag on failure
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "WiFi streaming initialized successfully");
    ESP_LOGI(TAG, "Free heap after initialization: %lu bytes", esp_get_free_heap_size());
    
    return ESP_OK;
}

bool get_wifi_stream_status(void) {
    return wifi_stream_initialized && get_wifi_status();
}

/**
 * @brief Send data buffer over UDP
 * 
 * @param data Pointer to data buffer
 * @param len Length of data in bytes
 * @return Number of bytes sent, or -1 on error
 */
static int send_udp_data(const void *data, size_t len) {
    static uint16_t packets_sent = 0;
    static uint16_t consecutive_successes = 0;
    static uint16_t consecutive_failures = 0;

    if (sock < 0) {
        ESP_LOGE(TAG, "Socket not initialized");
        return -1;
    }

    // Implement flow control
    uint32_t current_time = xTaskGetTickCount();
    if (current_time - last_send_time < send_interval) {
        vTaskDelay(send_interval - (current_time - last_send_time));
    }

    // Try to send with minimal retries
    int max_retries = 3;  // Reduced further to minimize delays
    int retry_delay_ticks = 10;  // Minimal delay between retries
    
    for (int retry = 0; retry < max_retries; retry++) {
        int err = sendto(sock, data, len, 0, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
        
        if (err >= 0) {

            // ESP_LOGI(TAG, "Successfully sent %d packets (interval: %lu ticks)", 
            //         packets_sent, send_interval);

            packets_sent++;
            consecutive_successes++;
            consecutive_failures = 0;
            
            // Gradually decrease send interval on success
            if (consecutive_successes >= 10) {
                if (send_interval > MIN_SEND_INTERVAL) {
                    send_interval = send_interval > RECOVERY_FACTOR ? 
                                  send_interval - RECOVERY_FACTOR : MIN_SEND_INTERVAL;
                }
                consecutive_successes = 0;
            }
            
            if (packets_sent % 100 == 0) {
                ESP_LOGI(TAG, "Successfully sent %d packets (interval: %lu ticks)", 
                        packets_sent, send_interval);
            }
            
            last_send_time = xTaskGetTickCount();
            return err;
        }
        
        // Check specific error conditions
        if (errno == ENOBUFS || errno == ENOMEM) {
            
            consecutive_failures++;
            consecutive_successes = 0;
            
            // Increase send interval on failure
            if (send_interval < MAX_SEND_INTERVAL) {
                send_interval = send_interval + BACKOFF_FACTOR;
                if (send_interval > MAX_SEND_INTERVAL) {
                    send_interval = MAX_SEND_INTERVAL;
                }
            }
            
            // Log buffer status periodically
            if (consecutive_failures % 10 == 0) {
                ESP_LOGW(TAG, "Buffer full - increasing send interval to %lu ticks", send_interval);
            }
            
            vTaskDelay(retry_delay_ticks);
            continue;
        } else if (errno == ENETUNREACH || errno == EHOSTUNREACH) {
            char ip_str[16];
            inet_ntop(AF_INET, &dest_addr.sin_addr, ip_str, sizeof(ip_str));
            ESP_LOGE(TAG, "Destination unreachable: %s:%d (errno %d - %s)", 
                    ip_str, UDP_PORT, errno, strerror(errno));
            return -1;
        } else {
            ESP_LOGE(TAG, "Error sending data: errno %d - %s", errno, strerror(errno));
            return -1;
        }
    }
    
    // ESP_LOGE(TAG, "Dropping packet after %d retries: errno %d - %s", max_retries, errno, strerror(errno));
    return -1;
}

/**
 * @brief Checks if there's room in the WiFi send buffer
 * 
 * @return true if there's room, false if buffer is too full
 */
bool wifi_buffer_has_room(void) {
    if (data_queue == NULL) {
        return false;
    }
    
    UBaseType_t queue_spaces = uxQueueSpacesAvailable(data_queue);
    // Consider buffer to have room if it's at least 20% empty
    return queue_spaces >= (DATA_QUEUE_SIZE / 5);
}

/**
 * @brief Queue data for sending over UDP
 * 
 * @param packet Pointer to ultrasound packet (ownership is transferred to the queue)
 * @param len Length of data in bytes (header + data)
 * @param is_last_chunk Whether this is the last chunk of the image
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t queue_data_for_sending(ultrasound_packet_t *packet, size_t len, bool is_last_chunk) {
    if (!wifi_enforce_connectivity && !wifi_is_device_connected()) {
        // don't process data when connectivity is not enforced and there isn't a device connected
        return_packet_to_pool(packet);  // Return the packet to the pool
        return ESP_OK;
    }

    if (len > MAX_BUFFER_SIZE) {
        ESP_LOGE(TAG, "Data too large for buffer (max %d bytes)", MAX_BUFFER_SIZE);
        // Return the ultrasound packet to its pool
        return_packet_to_pool(packet);
        return ESP_FAIL;
    }

    // Check if queue is initialized
    if (data_queue == NULL) {
        ESP_LOGE(TAG, "Queue not initialized");
        return_packet_to_pool(packet);
        return ESP_FAIL;
    }

    // Check if queue is getting too full
    UBaseType_t queue_spaces = uxQueueSpacesAvailable(data_queue);
    if (queue_spaces < DATA_QUEUE_SIZE / 4) {  // Less than 25% space left
        // ESP_LOGW(TAG, "Queue is getting full (%u/%u spaces left), throttling", 
        //         queue_spaces, DATA_QUEUE_SIZE);
        // Add a small delay to allow the consumer to catch up
        vTaskDelay(50);
    }
    
    // ESP_LOGI(TAG, "First couple of words: %d, %d, %d, %d", ((uint16_t*)packet->data)[0], ((uint16_t*)packet->data)[1], ((uint16_t*)packet->data)[2], ((uint16_t*)packet->data)[3]);
    
    // Send ultrasound packet directly to queue with timeout
  // Send packet pointer to queue with timeout
    BaseType_t result = xQueueSend(data_queue, &packet, pdMS_TO_TICKS(100));   
    if (result != pdTRUE) {
        ESP_LOGE(TAG, "Queue send failed with error code: %d", result);
        // Return the ultrasound packet to its pool
        return_packet_to_pool(packet);
        return ESP_FAIL;
    }
    
    // Success - ownership of packet has been transferred to the queue
    return ESP_OK;
}

/**
 * @brief Enable or disable WiFi data transfer
 * 
 * @param enabled True to enable data transfer, false to disable
 * @return ESP_OK on success
 */
esp_err_t wifi_set_transfer_enabled(bool enabled) {
    
    // Update the flag to maintain consistency with the command sent
    wifi_transfer_enabled = enabled;

    // Only proceed if the system is initialized
    if (!wifi_stream_initialized || cmd_queue == NULL) {
        return ESP_OK;
    }
    
    // Create a command message
    wifi_cmd_t cmd = {
        .type = enabled ? WIFI_CMD_ENABLE : WIFI_CMD_DISABLE
    };
    
    // Send command to the queue with timeout
    if (xQueueSend(cmd_queue, &cmd, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to send %s command to queue", enabled ? "enable" : "disable");
        return ESP_FAIL;
    }
    
    // ESP_LOGI(TAG, "WiFi data transfer %s command sent", enabled ? "enable" : "disable");
    return ESP_OK;
}

/**
 * @brief Clear all pending data in the WiFi queue
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_clear_all_data(void) {
    // Only proceed if the system is initialized
    if (!wifi_stream_initialized || cmd_queue == NULL) {
        return ESP_FAIL;
    }
    
    // Create a clear command
    wifi_cmd_t cmd = {
        .type = WIFI_CMD_CLEAR
    };
    
    // Send command to the queue with timeout
    if (xQueueSend(cmd_queue, &cmd, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to send clear command to queue");
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "WiFi clear all data command sent");
    return ESP_OK;
}

/**
 * @brief Check if WiFi data transfer is enabled
 * 
 * @return True if data transfer is enabled, false otherwise
 */
bool wifi_get_transfer_enabled(void) {
    return wifi_transfer_enabled;
}

/**
 * @brief Update the cached connection status
 * 
 * @return true if a device is connected, false otherwise
 */
bool update_device_connection_status(void) {
    // If WiFi is not initialized or socket is invalid, device is not connected
    if (!get_wifi_stream_status() || sock < 0) {
        wifi_device_connected = false;
        return false;
    }
    
    // In AP mode, check if we have a client
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_OK && mode == WIFI_MODE_AP) {
        const char* client_ip = get_connected_client_ip();
        
        // First check if we have the client IP stored
        if (client_ip != NULL && strlen(client_ip) > 0) {
            wifi_device_connected = true;
            return true;
        }
        
        // If no client IP is stored, check the event group flag
        EventGroupHandle_t wifi_event_group = get_wifi_event_group();
        if (wifi_event_group != NULL) {
            EventBits_t bits = xEventGroupGetBits(wifi_event_group);
            if (bits & AP_CLIENT_CONNECTED_BIT) {
                wifi_device_connected = true;
                return true;
            }
        }
        
        wifi_device_connected = false;
        return false;
    }
    
    // In STA mode, check if we're connected to WiFi
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        // Get the default network interface
        esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if (netif != NULL) {
            esp_netif_ip_info_t ip_info;
            if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
                wifi_device_connected = (ip_info.ip.addr != 0);
                return wifi_device_connected;
            }
        }
    }
    
    wifi_device_connected = false;
    return false;
}

/**
 * @brief Check if a device is connected to receive UDP data
 * 
 * @return true if a device is connected, false otherwise
 */
bool wifi_is_device_connected(void) {
    return wifi_device_connected;
}

/**
 * @brief Enable or disable WiFi connectivity enforcement
 * 
 * @param enforce True to enforce WiFi connectivity, false to bypass
 * @return ESP_OK on success
 */
esp_err_t wifi_set_enforce_connectivity(bool enforce) {
    wifi_enforce_connectivity = enforce;
    ESP_LOGI(TAG, "WiFi connectivity enforcement %s", enforce ? "enabled" : "disabled");
    return ESP_OK;
}

/**
 * @brief Get the current enforcement status
 * 
 * @return True if WiFi connectivity is being enforced, false if bypassed
 */
bool wifi_get_enforce_connectivity(void) {
    return wifi_enforce_connectivity;
}

/**
 * @brief Process a command from the command queue
 * 
 * @param cmd The command to process
 */
static void process_command(wifi_cmd_t *cmd) {
    if (cmd == NULL) {
        return;
    }
    
    switch (cmd->type) {
        case WIFI_CMD_ENABLE:
            // ESP_LOGI(TAG, "Processing enable command");
            wifi_transfer_enabled = true;
            break;
            
        case WIFI_CMD_DISABLE:
            // ESP_LOGI(TAG, "Processing disable command");
            wifi_transfer_enabled = false;
            break;
            
        case WIFI_CMD_CLEAR:
            // ESP_LOGI(TAG, "Processing clear command");
            // Empty the data queue
            ultrasound_packet_t *packet;
            while (xQueueReceive(data_queue, &packet, 0) == pdTRUE) {
                // Return the ultrasound packet to its pool
                return_packet_to_pool(packet);
            }
            break;
            
        default:
            ESP_LOGW(TAG, "Unknown command type: %d", cmd->type);
            break;
    }
}

esp_err_t wifi_send_all_data(void) {
    if (!wifi_transfer_enabled) {
        ESP_LOGW(TAG, "Data transfer is disabled, skipping send");
        return ESP_OK;
    }

    ultrasound_packet_t *packet = NULL;

    // ultrasound_packet_t *packet = NULL;
    while (xQueueReceive(data_queue, &packet, 0) == pdTRUE) {
        // Send the data over UDP
        int sent = send_udp_data(packet, packet->data_size + ULTRASOUND_PACKET_HEADER_SIZE);
        // Return the ultrasound packet to its pool
        return_packet_to_pool(packet);
        if (sent < 0) {
            ESP_LOGE(TAG, "Failed to send data");
            return ESP_FAIL;
        }
    }
    ESP_LOGI(TAG, "Successfully sent all data");
    return ESP_OK;
}

/**
 * @brief WiFi streaming task
 * 
 * @param pvParameters Task parameters (not used)
 */
void wifi_task(void *pvParameters) {
    // Initialize WiFi streaming
    if (!get_wifi_stream_status()) {
        ESP_LOGE(TAG, "WiFi stream not initialized");
        vTaskDelete(NULL);
        return;
    }
    
    // Set task priority to high
    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 2);
    
    wifi_cmd_t cmd;
    int consecutive_failures = 0;
    const int max_consecutive_failures = 10;  // Reduced from 20
    TickType_t last_status_check = 0;
    const TickType_t CONNECTION_CHECK_INTERVAL = pdMS_TO_TICKS(5000); // Check every 5 seconds
    
    // Initial connection status check
    update_device_connection_status();
    
    // Task main loop
    while (1) {
        // Periodically check connection status
        TickType_t now = xTaskGetTickCount();
        if ((now - last_status_check) >= CONNECTION_CHECK_INTERVAL) {
            update_device_connection_status();
            last_status_check = now;
        }
        
        // Check for commands first, regardless of transfer state
        if (xQueueReceive(cmd_queue, &cmd, 0) == pdTRUE) {
            process_command(&cmd);
        }
        
        // Process data only when transfers are enabled
        if (wifi_transfer_enabled) {
            // Check for data packets
            ultrasound_packet_t *packet;
            if (xQueueReceive(data_queue, &packet, pdMS_TO_TICKS(10)) == pdTRUE) {
                // Calculate total data size from the packet header and data size
                size_t total_data_size = ULTRASOUND_PACKET_HEADER_SIZE + packet->data_size;
                
                // Send the data over UDP
                int sent = send_udp_data(packet, total_data_size);
                
                if (sent > 0) {
                    consecutive_failures = 0;  // Reset failure counter on success
                } else {
                    consecutive_failures++;
                    
                    if (consecutive_failures >= max_consecutive_failures) {
                        // Log memory status after consecutive failures
                        // ESP_LOGW(TAG, "Memory state after %d failures: free heap=%lu", 
                                // consecutive_failures,
                                // esp_get_free_heap_size());
                        
                        // Add a minimal delay to allow system to recover
                        vTaskDelay(pdMS_TO_TICKS(100));

                        // Check if we should try to reinitialize the socket
                        if (consecutive_failures >= max_consecutive_failures * 2) {
                            ESP_LOGW(TAG, "UDP send failed %d times, trying to reinitialize socket", consecutive_failures);
                            close(sock);
                            if (init_udp_socket() == ESP_OK) {
                                consecutive_failures = 0;
                            }
                        }
                    }
                }
                
                // Return the ultrasound packet to its pool
                return_packet_to_pool(packet);
            }
        } else {
            // When transfers are disabled, wait for commands
            if (xQueueReceive(cmd_queue, &cmd, pdMS_TO_TICKS(500)) == pdTRUE) {
                process_command(&cmd);
            }
        }
    }
    
    // This point should never be reached
    close(sock);
    vTaskDelete(NULL);
}

/**
 * @brief Test function to verify queue functionality
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t wifi_test_queue(void) {
    ESP_LOGI(TAG, "Testing queue functionality");
    
    if (!get_wifi_stream_status()) {
        ESP_LOGE(TAG, "WiFi stream not initialized");
        return ESP_FAIL;
    }
    
    // Get an ultrasound packet from the pool
    ultrasound_packet_t *test_data = get_packet_from_pool();
    if (test_data == NULL) {
        ESP_LOGE(TAG, "Failed to get packet from pool for test");
        return ESP_FAIL;
    }
    
    // Fill with simple pattern
    test_data->sequence = 0;
    test_data->total_image_size = 4;
    test_data->byte_offset = 0;
    test_data->data_size = 4;
    
    for (int i = 0; i < 4; i++) {
        test_data->data[i] = i;
    }
    
    // Queue data for sending
    esp_err_t result = queue_data_for_sending(test_data, sizeof(ultrasound_packet_t) + 4, false);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Failed to queue test packet");
        return_packet_to_pool(test_data);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "Successfully sent packet to queue");
    return ESP_OK;
}

/**
 * @brief Update the destination IP address for UDP communication
 * 
 * This function should be called when a client connects or disconnects in AP mode
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t update_udp_destination(void) {
    if (sock < 0) {
        ESP_LOGE(TAG, "Socket not initialized");
        return ESP_FAIL;
    }
    
    // Determine the destination IP address based on WiFi mode
    const char* target_ip = NULL;
    
    // Get current WiFi mode
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get WiFi mode");
        return ESP_FAIL;
    }
    
    if (mode == WIFI_MODE_AP) {
        // In AP mode, try to get the connected client's IP
        const char* client_ip = get_connected_client_ip();
        if (client_ip != NULL && strlen(client_ip) > 0) {
            // Use the dynamically detected client IP
            target_ip = client_ip;
            ESP_LOGI(TAG, "Updating UDP destination to connected client's IP: %s", target_ip);
        } else {
            // No client connected yet, use default AP client IP
            target_ip = AP_DEFAULT_IP;
            ESP_LOGI(TAG, "No client connected yet, using default AP client IP: %s", target_ip);
        }
    } else {
        // In STA mode, use the configured server IP from config.h
        target_ip = SERVER_IP;
        ESP_LOGI(TAG, "Using server IP for STA mode: %s", target_ip);
    }
    
    // Update the destination address
    if (inet_aton(target_ip, &dest_addr.sin_addr) == 0) {
        ESP_LOGE(TAG, "Invalid destination IP address: %s", target_ip);
        return ESP_FAIL;
    }
    
    // Update connection status after changing destination
    update_device_connection_status();
    
    return ESP_OK;
}

