#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "lwip/netdb.h"
#include "lwip/dns.h"
#include "wifi/wifi_config.h"
#include "sdkconfig.h"
#include "esp_mac.h"

static const char *TAG = "WIFI_CONFIG";

/* Function prototypes */
static void event_handler(void* arg, esp_event_base_t event_base,
                         int32_t event_id, void* event_data);

/* FreeRTOS event group to signal when we are connected */
static EventGroupHandle_t s_wifi_event_group;

/* The event group allows multiple bits for each event, but we only care about two events:
 * - we are connected to the AP with an IP
 * - we failed to connect after the maximum amount of retries */
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define AP_STARTED_BIT     BIT2
#define AP_CLIENT_CONNECTED_BIT BIT3

static int s_retry_num = 0;
static int s_socket_fd = -1;
static struct sockaddr_in dest_addr;

static void event_handler(void* arg, esp_event_base_t event_base,
                         int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi station started, attempting to connect to SSID: %s", CONFIG_WIFI_SSID);
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t* event = (wifi_event_sta_disconnected_t*) event_data;
        
        // Add more detailed error reporting
        const char* reason_str;
        switch (event->reason) {
            case WIFI_REASON_NO_AP_FOUND:
                reason_str = "AP not found";
                break;
            case WIFI_REASON_AUTH_FAIL:
                reason_str = "Authentication failed";
                break;
            case WIFI_REASON_ASSOC_FAIL:
                reason_str = "Association failed";
                break;
            case WIFI_REASON_CONNECTION_FAIL:
                reason_str = "Connection failed";
                break;
            default:
                reason_str = "Unknown reason";
        }
        
        ESP_LOGW(TAG, "Disconnected from AP. Reason: %d (%s)", event->reason, reason_str);
        
        if (s_retry_num < WIFI_MAXIMUM_RETRY) {
            ESP_LOGI(TAG, "Retrying connection to AP (attempt %d/%d)", s_retry_num + 1, WIFI_MAXIMUM_RETRY);
            // Scan for networks before retrying
            wifi_scan_config_t scan_config = {
                .ssid = NULL,
                .bssid = NULL,
                .channel = 0,
                .show_hidden = true
            };
            ESP_ERROR_CHECK(esp_wifi_scan_start(&scan_config, true));
            
            uint16_t ap_count = 0;
            esp_wifi_scan_get_ap_num(&ap_count);
            if (ap_count > 0) {
                wifi_ap_record_t ap_records[ap_count];
                ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_records));
                
                // Check if our target AP is visible
                bool found_ap = false;
                for (int i = 0; i < ap_count; i++) {
                    if (strcmp((char*)ap_records[i].ssid, CONFIG_WIFI_SSID) == 0) {
                        ESP_LOGI(TAG, "Target AP found! RSSI: %d, Channel: %d", 
                                ap_records[i].rssi, ap_records[i].primary);
                        found_ap = true;
                        break;
                    } else {
                        ESP_LOGI(TAG, "Found target AP: %s", (char*)ap_records[i].ssid);
                    }
                }
                
                if (!found_ap) {
                    ESP_LOGW(TAG, "Target AP '%s' not found in scan results!", CONFIG_WIFI_SSID);
                }
            }
            
            vTaskDelay(pdMS_TO_TICKS(WIFI_RETRY_DELAY_MS));
            esp_wifi_connect();
            s_retry_num++;
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            ESP_LOGE(TAG, "Failed to connect after %d attempts. Please check SSID and password.", 
                    WIFI_MAXIMUM_RETRY);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_START) {
        ESP_LOGI(TAG, "WiFi AP started with SSID: %s", CONFIG_AP_SSID);
        xEventGroupSetBits(s_wifi_event_group, AP_STARTED_BIT);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "Station connected to AP - MAC: " MACSTR ", AID: %d", 
                 MAC2STR(event->mac), event->aid);
        xEventGroupSetBits(s_wifi_event_group, AP_CLIENT_CONNECTED_BIT);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "Station disconnected from AP - MAC: " MACSTR ", AID: %d", 
                 MAC2STR(event->mac), event->aid);
    }
}

esp_err_t wifi_init_sta(void)
{
    esp_err_t ret;
    
    // Print WiFi configuration for debugging
    ESP_LOGI(TAG, "Attempting to connect to SSID: %s", CONFIG_WIFI_SSID);
    
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    s_wifi_event_group = xEventGroupCreate();

    ESP_LOGI(TAG, "Initializing TCP/IP adapter...");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    ESP_LOGI(TAG, "Initializing WiFi...");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                      ESP_EVENT_ANY_ID,
                                                      &event_handler,
                                                      NULL,
                                                      &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                      IP_EVENT_STA_GOT_IP,
                                                      &event_handler,
                                                      NULL,
                                                      &instance_got_ip));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = CONFIG_WIFI_SSID,
            .password = CONFIG_WIFI_PASSWORD,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    ESP_LOGI(TAG, "Setting WiFi configuration...");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "wifi_init_sta finished. Waiting for connection...");

    /* Waiting until either the connection is established (WIFI_CONNECTED_BIT) or connection failed for the maximum
     * number of re-tries (WIFI_FAIL_BIT). The bits are set by event_handler() */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected to AP successfully");
        // Set up UDP socket right after successful WiFi connection
        esp_err_t socket_err = wifi_setup_udp_socket();
        if (socket_err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to setup UDP socket");
            return socket_err;
        }
        return ESP_OK;
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGE(TAG, "Failed to connect to AP");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t wifi_send_echo_data(const uint8_t* data, size_t len)
{
    if (!data || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // Check WiFi connection status before proceeding - for both STA and AP modes
    EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
    if (!(bits & (WIFI_CONNECTED_BIT | AP_STARTED_BIT))) {
        ESP_LOGW(TAG, "WiFi not connected or AP not started, cannot send data");
        return ESP_ERR_WIFI_NOT_CONNECT;
    }

    // Check if we're in AP mode and if any clients are connected
    wifi_mode_t mode;
    ESP_ERROR_CHECK(esp_wifi_get_mode(&mode));
    
    // In AP mode, check if clients are connected before attempting to send
    if ((mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) && 
        !(bits & AP_CLIENT_CONNECTED_BIT)) {
        return ESP_OK;  // Silently skip if no clients connected
    }

    // Socket should already be set up, but check just in case
    if (s_socket_fd < 0) {
        esp_err_t err = wifi_setup_udp_socket();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize UDP socket");
            return err;
        }
    }

    // More aggressive retry strategy with exponential backoff
    const int MAX_RETRIES = 3;
    const int64_t BASE_DELAY_US = 100;
    size_t bytes_sent = 0;
    int retry_count = 0;

    while (bytes_sent < len && retry_count < MAX_RETRIES) {
        ssize_t sent = sendto(s_socket_fd, data + bytes_sent, len - bytes_sent, 0,
                            (struct sockaddr *)&dest_addr, sizeof(dest_addr));
        
        if (sent > 0) {
            bytes_sent += sent;
            retry_count = 0;  // Reset retry count on successful send
        } else {
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
                // Socket buffer full - wait a bit and try again
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            
            // Only log non-buffer-full errors
            if (errno != ENOBUFS) {
                // ESP_LOGW(TAG, "Send error: %s", strerror(errno));
            }
            
            // Exponential backoff
            int64_t delay_us = BASE_DELAY_US * (1 << retry_count);
            vTaskDelay(pdMS_TO_TICKS(delay_us / 1000));
            retry_count++;
            
            // If we've hit max retries, try to reinitialize the socket
            if (retry_count >= MAX_RETRIES) {
                close(s_socket_fd);
                s_socket_fd = -1;
                esp_err_t err = wifi_setup_udp_socket();
                if (err != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to reinitialize UDP socket");
                    return err;
                }
                retry_count = 0;
            }
        }
    }

    if (bytes_sent < len) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

void configure_wifi_performance(void) {
    // Get current WiFi mode
    wifi_mode_t mode;
    ESP_ERROR_CHECK(esp_wifi_get_mode(&mode));
    
    // Disable power saving for maximum responsiveness
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    
    // Set WiFi to maximum TX power (20dBm)
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(84));
    
    // Configure based on current mode
    if (mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA) {
        // STA mode settings
        ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_STA, 
            WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N));
        
        // Set minimum listen interval for better responsiveness
        wifi_config_t wifi_config;
        ESP_ERROR_CHECK(esp_wifi_get_config(WIFI_IF_STA, &wifi_config));
        wifi_config.sta.listen_interval = 1;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
        
        // Set WiFi bandwidth to 40MHz
        ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT40));
    }
    
    if (mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) {
        // AP mode settings
        ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_AP, 
            WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N));
        
        // Set WiFi bandwidth to 40MHz for AP
        ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT40));
    }
    
    // Set Country Info for maximum power (applies to both modes)
    wifi_country_t country = {
        .cc = "US",
        .schan = 1,
        .nchan = 11,
        .max_tx_power = 84,  // 20dBm
        .policy = WIFI_COUNTRY_POLICY_AUTO
    };
    ESP_ERROR_CHECK(esp_wifi_set_country(&country));
    
    ESP_LOGI(TAG, "WiFi configured for maximum performance in %s mode", 
             mode == WIFI_MODE_AP ? "AP" : 
             mode == WIFI_MODE_STA ? "STA" : 
             mode == WIFI_MODE_APSTA ? "AP+STA" : "unknown");
}

esp_err_t wifi_init_ap(void)
{
    esp_err_t ret;
    
    // Print WiFi configuration for debugging
    ESP_LOGI(TAG, "Setting up ESP32 as Access Point with SSID: %s", CONFIG_AP_SSID);
    
    // Initialize NVS
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Create event group if it doesn't exist
    if (s_wifi_event_group == NULL) {
        s_wifi_event_group = xEventGroupCreate();
    }

    ESP_LOGI(TAG, "Initializing TCP/IP adapter...");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // Create default AP netif
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    
    // Configure IP address for the AP
    esp_netif_ip_info_t ip_info;
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_dhcps_stop(ap_netif);
    esp_netif_set_ip_info(ap_netif, &ip_info);
    esp_netif_dhcps_start(ap_netif);

    ESP_LOGI(TAG, "Initializing WiFi...");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Register event handlers
    esp_event_handler_instance_t instance_any_id;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                      ESP_EVENT_ANY_ID,
                                                      &event_handler,
                                                      NULL,
                                                      &instance_any_id));

    // Configure AP
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = CONFIG_AP_SSID,
            .ssid_len = strlen(CONFIG_AP_SSID),
            .channel = CONFIG_AP_CHANNEL,
            .password = CONFIG_AP_PASSWORD,
            .max_connection = CONFIG_AP_MAX_CONNECTIONS,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK
        },
    };
    
    // If no password is set, use open authentication
    if (strlen(CONFIG_AP_PASSWORD) == 0) {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_LOGI(TAG, "Setting WiFi configuration...");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    
    // Start WiFi
    ESP_ERROR_CHECK(esp_wifi_start());
    
    // Configure WiFi for maximum performance AFTER starting WiFi
    configure_wifi_performance();

    ESP_LOGI(TAG, "wifi_init_ap finished. SSID: %s, Password: %s, Channel: %d",
             CONFIG_AP_SSID, CONFIG_AP_PASSWORD, CONFIG_AP_CHANNEL);
    
    // Wait for AP to start
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                          AP_STARTED_BIT,
                                          pdFALSE,
                                          pdFALSE,
                                          pdMS_TO_TICKS(10000));
                                          
    if (bits & AP_STARTED_BIT) {
        ESP_LOGI(TAG, "AP started successfully");
        return ESP_OK;
    } else {
        ESP_LOGE(TAG, "Failed to start AP");
        return ESP_FAIL;
    }
}

esp_err_t wifi_setup_udp_socket(void)
{
    if (s_socket_fd >= 0) {
        return ESP_OK;  // Already set up
    }

    // Wait briefly to ensure WiFi is ready
    vTaskDelay(pdMS_TO_TICKS(100));

    s_socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (s_socket_fd < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        return ESP_FAIL;
    }

    // Check current WiFi mode to determine appropriate destination address
    wifi_mode_t mode;
    ESP_ERROR_CHECK(esp_wifi_get_mode(&mode));
    
    // Set up destination address based on mode
    if (mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) {
        // In AP mode, we'll use a broadcast address on the AP subnet
        dest_addr.sin_addr.s_addr = inet_addr("192.168.4.255"); // Broadcast to all clients
        ESP_LOGI(TAG, "AP mode: Setting destination to broadcast address 192.168.4.255");
    } else {
        // In STA mode, use the configured server IP
        dest_addr.sin_addr.s_addr = inet_addr(CONFIG_TCP_SERVER_IP);
        ESP_LOGI(TAG, "STA mode: Setting destination to %s", CONFIG_TCP_SERVER_IP);
    }
    
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(CONFIG_TCP_SERVER_PORT);

    // Set socket to non-blocking mode
    int flags = fcntl(s_socket_fd, F_GETFL, 0);
    fcntl(s_socket_fd, F_SETFL, flags | O_NONBLOCK);

    // Enable broadcast for AP mode
    if (mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) {
        int broadcast = 1;
        if (setsockopt(s_socket_fd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) != 0) {
            ESP_LOGW(TAG, "Failed to set SO_BROADCAST");
        }
    }

    // Try progressively smaller buffer sizes until one works
    int sendbuf_sizes[] = {262144, 131072, 65536, 32768, 16384, 8192};
    bool buffer_set = false;
    for (int i = 0; i < sizeof(sendbuf_sizes)/sizeof(sendbuf_sizes[0]); i++) {
        if (setsockopt(s_socket_fd, SOL_SOCKET, SO_SNDBUF, &sendbuf_sizes[i], sizeof(sendbuf_sizes[i])) == 0) {
            ESP_LOGI(TAG, "Successfully set SO_SNDBUF to %d bytes", sendbuf_sizes[i]);
            buffer_set = true;
            break;
        }
    }
    if (!buffer_set) {
        ESP_LOGW(TAG, "Using system default UDP send buffer size");
    }

    // Set high priority for our traffic
    int tos = 0x10;  // IPTOS_LOWDELAY
    if (setsockopt(s_socket_fd, IPPROTO_IP, IP_TOS, &tos, sizeof(tos)) != 0) {
        ESP_LOGW(TAG, "Failed to set IP_TOS");
    }

    return ESP_OK;
}

esp_err_t wifi_init_ap_with_socket(void) {
    ESP_LOGI(TAG, "Initializing WiFi in AP mode with UDP socket");
    
    // Initialize WiFi in AP mode
    esp_err_t ret = wifi_init_ap();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize WiFi AP: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Set up UDP socket for data transmission
    ret = wifi_setup_udp_socket();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set up UDP socket: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "WiFi AP mode with UDP socket initialized successfully");
    ESP_LOGI(TAG, "SSID: %s, Password: %s", CONFIG_AP_SSID, CONFIG_AP_PASSWORD);
    ESP_LOGI(TAG, "AP IP address: 192.168.4.1");
    ESP_LOGI(TAG, "Note: Data transmission will be skipped until a client connects to the AP");
    
    return ESP_OK;
} 