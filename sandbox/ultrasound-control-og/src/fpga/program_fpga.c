#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "util/file_system.h"
#include "driver/spi_master.h"
#include "esp_littlefs.h"
#include "fpga/fpga_uart.h"
#include "ultrasound/ultrasound_cmd.h"
#define CCLK_GPIO_PIN           6    // SCLK pin for SPI (CCLK)
#define PROGRAM_B_GPIO_PIN      21
#define INIT_B_GPIO_PIN         7
#define DONE_GPIO_PIN           2
#define SERIAL_OUT_GPIO_PIN     15   // MOSI pin for SPI (DIN)

// Adjust as needed
#define SPI_HOST_USED          SPI2_HOST
#define SPI_CLOCK_SPEED_HZ     50000000 // 50 MHz, can test higher

// Delay macro (adjust for timing)
#define DELAY_US(us) esp_rom_delay_us(us)

// GPIO helper macros
#define GPIO_SET(pin, level) gpio_set_level(pin, level)

static spi_device_handle_t spi_handle;

static bool fpga_initialized = false;

// Initialize the GPIOs for control signals (PROGRAM_B, INIT_B, DONE)
// CCLK and SERIAL_OUT are used by the SPI hardware, but we must ensure
// they are configured properly as well in the SPI bus initialization.
static esp_err_t init_gpio()
{
    esp_err_t ret;
    
    // Output pins: PROGRAM_B (CCLK, MOSI managed by SPI)
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << PROGRAM_B_GPIO_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        printf("[FPGA] gpio_config failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    // Input pins: INIT_B and DONE
    io_conf.pin_bit_mask = (1ULL << INIT_B_GPIO_PIN) | (1ULL << DONE_GPIO_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.intr_type = GPIO_INTR_DISABLE;

    ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        printf("[FPGA] gpio_config failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    return ESP_OK;
}

// Initialize the SPI bus and device
static esp_err_t init_spi()
{
    spi_bus_config_t buscfg = {
        .mosi_io_num = SERIAL_OUT_GPIO_PIN,
        .miso_io_num = -1,         // Not used
        .sclk_io_num = CCLK_GPIO_PIN,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096    // Adjust if needed
    };

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = SPI_CLOCK_SPEED_HZ,
        .mode = 0,                 // CPOL=0, CPHA=0
        .spics_io_num = -1,        // No CS line needed
        .queue_size = 1,
    };

    // error checking
    esp_err_t ret;
    
    // Initialize the SPI bus
    ret = spi_bus_initialize(SPI_HOST_USED, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        printf("[FPGA] spi_bus_initialize failed: %s\n", esp_err_to_name(ret));
        return ret; // Handle error properly
    }

    ret = spi_bus_add_device(SPI_HOST_USED, &devcfg, &spi_handle);
    if (ret != ESP_OK) {
        printf("[FPGA] spi_bus_add_device failed: %s\n", esp_err_to_name(ret));
        return ret; // Handle error properly
    }

    if (spi_handle == NULL) {
        printf("[FPGA] SPI handle is NULL after add_device.\n");
        return ESP_FAIL;
    }

    return ESP_OK;
}

// Send a buffer over SPI
static esp_err_t spi_send_data(const uint8_t *data, size_t length)
{
    spi_transaction_t trans = {
        .length = length * 8,  // bits
        .tx_buffer = data,
    };
    return spi_device_transmit(spi_handle, &trans);
}

esp_err_t prepare_program_fpga() {
    esp_err_t ret;
    ret = init_gpio();
    if (ret != ESP_OK)
    {
        printf("[FPGA] Failed to initialize GPIOs\n");
        return ret;
    }

    ret = init_spi();
    if (ret != ESP_OK)
    {
        printf("[FPGA] Failed to initialize SPI\n");
        return ret;
    }

    printf("[FPGA] Ready to program\n");
    fpga_initialized = true;
    return ESP_OK;

}

esp_err_t program_fpga(char* filename)
{
    // error checking
    esp_err_t ret;

    // check if fpga is already programmed by bouncing UART data
    // if so, skip programming
    // first reset the core
    write_fpga_uart_16((CMD_RESET_CORE << 8) | 0x00);
    // wait a sec for everything to settle
    vTaskDelay(pdMS_TO_TICKS(5));
    // then clear the uart buffer
    while (read_fpga_uart_16() != 0xFFFF) {
        // do nothing
    }
    // send check core command
    write_fpga_uart_16((CMD_GET_CORE_STATUS << 8) | 0x00);
    // attempt to read responses for up to 10ms
    int timeout = 100;
    while (1) {
        uint16_t response = read_fpga_uart_16();
        if (((response >> 8) & 0xFF) == CMD_GET_CORE_STATUS) {
            printf("[FPGA] FPGA already programmed, resetting core\n");
            write_fpga_uart_16((CMD_RESET_CORE << 8) | 0x00);
            // delay 1ms
            vTaskDelay(pdMS_TO_TICKS(5));
            return ESP_OK;
        } else if (response == 0xFFFF) {
            if (--timeout <= 0) {
                printf("[FPGA] FPGA not programmed, continuing\n");
                break;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(0.1));
    }
    
    if (!fpga_initialized) {
        ret = prepare_program_fpga();
        if (ret != ESP_OK) {
            printf("[FPGA] Failed to prepare FPGA\n");
            return ret;
        }
    }

    printf("[FPGA] Starting bitstream programming.\n");

    // Open the bitstream file
    char full_path[128];
    int ret_len = snprintf(full_path, sizeof(full_path), "/littlefs/%s", filename);
    if (ret_len <= 0 || ret_len >= (int)sizeof(full_path)) {
        printf("\n[FPGA] snprintf error\n");
        return ESP_FAIL;
    }

    // printf("[FPGA]Created file path: %s\n", full_path);

    // fflush(stdout);
    FILE *f = fopen(full_path, "rb");
    if (f == NULL)
    {
        printf("\n[FPGA] Failed to open file for reading\n");
        return ESP_FAIL;
    }

    // printf("[FPGA]Opened file: %s\n", full_path);

    // // Reset FPGA using PROGRAM_B
    // GPIO_SET(PROGRAM_B_GPIO_PIN, 0);
    // DELAY_US(100);  // Hold reset low
    // GPIO_SET(PROGRAM_B_GPIO_PIN, 1);
    // DELAY_US(100);  // Hold reset high

    // bool pulsed;
    bool pulsed = false;
    timeout = 100; // time in ms

    while (!pulsed || gpio_get_level(DONE_GPIO_PIN) == 1) {
        if (pulsed) {
            DELAY_US(1600);  // give some time in between pulses
            if (--timeout <= 0) {
                printf("\n[FPGA] DONE did not go high\n");
                return ESP_ERR_TIMEOUT;
            }
        } else {
            pulsed = true;
        }

        // Reset FPGA using PROGRAM_B
        GPIO_SET(PROGRAM_B_GPIO_PIN, 0);
        DELAY_US(100);  // Hold reset low
        GPIO_SET(PROGRAM_B_GPIO_PIN, 1);
        DELAY_US(100);  // Hold reset high
        
    }
    
    // printf("[FPGA] DONE went high\n");

    // Wait for INIT_B to go high
    timeout = 500000;  // Timeout in microseconds
    while (gpio_get_level(INIT_B_GPIO_PIN) == 0)
    {
        DELAY_US(1);
        if (--timeout <= 0)
        {
            printf("\n[FPGA] INIT_B did not go high\n");
            return ESP_ERR_TIMEOUT;
        }
    }

    // printf("[FPGA] INIT_B went high\n");

    // Stream bitstream in chunks
    uint8_t buffer[1024];
    size_t bytes_read;

    while ((bytes_read = fread(buffer, 1, sizeof(buffer), f)) > 0)
    {
        // Send the buffer over SPI
        ret = spi_send_data(buffer, bytes_read);
        if (ret != ESP_OK) {
            printf("\n[FPGA] Error sending data\n");
            return ret;
        }
    }

    fclose(f);

    // printf("[FPGA] Sent all data\n");s
    
    // After sending all data, we may need extra CCLK cycles to ensure FPGA 
    // finalizes configuration. We can send a small dummy buffer of zeros:
    uint8_t dummy[8] = {0};
    // Sending 8 bytes of zeros for additional clock cycles
    spi_send_data(dummy, sizeof(dummy));

    // Ensure DONE pin is high
    timeout = 1000;
    while (gpio_get_level(DONE_GPIO_PIN) == 0)
    {

        // Send additional clock pulses by sending dummy data if necessary
        spi_send_data(dummy, 1);
        DELAY_US(10);
        if (--timeout <= 0)
        {
            printf("[FPGA] DONE did not go high\n");
            return ESP_ERR_TIMEOUT;
        }
    }

    printf("[FPGA] Programming complete!\n");
    return ESP_OK;

}
