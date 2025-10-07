#ifndef CMDS_H
#define CMDS_H

#include <stdint.h>

// System Commands (0x01-0x05)
#define CMD_RESET_SYSTEM            0x01    // Reset system
#define CMD_START_SCAN              0x02    // Start ultrasound scan
#define CMD_STOP_SCAN               0x03    // Stop ultrasound scan (finishes image first)
#define CMD_SINGLE_SCAN             0x04    // Perform one scan image
#define CMD_SET_MAX_FPS             0x05    // Set maximum scan fps (1-120 fps)

// Scan Configuration Commands (0x06-0x0F)
#define CMD_SET_SCAN_DEPTH          0x06    // Set scan depth (1-255, (x+1)*32 samples)
#define CMD_GET_SCAN_DEPTH          0x07    // Get scan depth
#define CMD_SET_SCAN_FOV            0x08    // Set scan field of view (6-90°)
#define CMD_GET_SCAN_FOV            0x09    // Get scan field of view
#define CMD_SET_SCAN_RESOLUTION     0x0A    // Set scan resolution (1-255, 2-256 scanlines)
#define CMD_GET_SCAN_RESOLUTION     0x0B    // Get scan resolution
#define CMD_SET_SAMPLE_RATE         0x0C    // Set sample rate (6-12, rate = x*25/9 MSps)
#define CMD_GET_SAMPLE_RATE         0x0D    // Get sample rate
#define CMD_SET_IMAGE_PROCESSING    0x0E    // Set image processing options
#define CMD_GET_IMAGE_PROCESSING    0x0F    // Get image processing options

// ADC commands (0x10-0x1F)
#define CMD_GET_ADC_SPI_STATUS      0x10    // Get ADC SPI status

// Image Status Commands (0x20-0x22)
#define CMD_IMAGE_SCAN_START        0x20    // Image scan started
#define CMD_IMAGE_SCANLINE_START    0x21    // Image scanline started
#define CMD_IMAGE_SCAN_END          0x22    // Image scan ended

// TX Configuration Commands (0x30-0x39)
#define CMD_SET_TX_CONFIG           0x30    // Set TX configuration
#define CMD_GET_TX_CONFIG           0x31    // Get TX configuration
#define CMD_SET_TX_BF_CONFIG        0x32    // Set TX beamform config (8'h{fov/6}{resolution/16})
#define CMD_GET_TX_BF_CONFIG        0x33    // Get TX beamform config
#define CMD_REQUEST_BF_DATA         0x34    // Request beamform data (0x11=request, 0x10=pause)
#define CMD_FINISHED_BF_DATA        0x35    // Finished sending beamform data
#define CMD_UPDATE_BF_DATA          0x36    // Update beamform data
#define CMD_SET_TX_RESET            0x37    // Set TX reset (0x11=on, 0x10=off)
#define CMD_GET_TX_RESET            0x38    // Get TX reset status
#define CMD_GET_TX_SPI_STATUS       0x39    // Get TX SPI status
#define CMD_GET_TX_CUSTOM_STATUS    0x3A    // Get TX custom status
#define CMD_SET_WAKE_UP             0x3B    // Set wake up (0x11=on, 0x10=off)
#define CMD_DISABLE_BF_SYNC         0x3C    // Disable beamform sync
#define CMD_RESET_ERRORS            0x3D    // Reset errors

// Data Routing Commands (0x40-0x42)
#define CMD_SET_BUS_CONFIG          0x40    // Set ultrasound data recipient
#define CMD_GET_USB_STATUS          0x41    // Get USB status
#define CMD_GET_WIRELESS_STATUS     0x42    // Get wireless status
#define CMD_DISABLE_ECHO            0x43    // Disable echo 
#define CMD_DISABLE_PULSER          0x44    // Disable pulser

// Power/Voltage Commands (0x60-0x66)
#define CMD_SET_VOLTAGE             0x60    // Set voltage (0-127)
#define CMD_GET_VOLTAGE             0x61    // Get voltage
#define CMD_POWER_DOWN_CORE         0x62    // Power down core (0x01=off, 0x10=soft pdn)
#define CMD_POWER_UP_CORE           0x63    // Power up core
#define CMD_GET_CORE_STATUS         0x64    // Get core status
#define CMD_CORE_DEBUG              0x65    // Core debug
#define CMD_RESET_CORE              0x66    // Reset core (uC only)
#define CMD_RESET                   0x6F    // Reset everything

// Error Commands (0x70-0x7F)
#define CMD_ERROR_GENERIC           0x70    // Generic error
#define CMD_INIT                    0x71    // Command initialization
#define CMD_ERROR_FRAME_OFF         0x72    // Command frame off by one
#define CMD_ERROR_FRAME_NOT_INIT    0x73    // Command frame not initialized
#define CMD_ERROR_BUS_TIMEOUT       0x74    // Data bus timeout
#define CMD_ERROR_BEAMFORMER        0x75    // Pulsing beamformer error
#define CMD_ERROR_ECHO              0x76    // Echo module error
#define CMD_ERROR_STATE_TIMEOUT     0x77    // State machine timeout
#define CMD_ERROR_CMD_INTERFACE     0x7F    // Command interface error

// Status Values
#define USB_STATUS_NOT_CONFIGURED   0x01
#define USB_STATUS_DEBUG_CONNECTED  0x11
#define USB_STATUS_XCODE_CONNECTED  0x12

#define WIRELESS_STATUS_NOT_CONFIGURED 0x01

// Power Control Values
#define POWER_OFF                  0x01
#define POWER_SOFT_PDN            0x10

// Beamform Control Values
#define BF_DATA_REQUEST           0x11
#define BF_DATA_PAUSE            0x10

#endif // CMDS_H