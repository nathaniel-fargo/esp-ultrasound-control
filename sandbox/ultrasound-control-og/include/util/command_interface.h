#ifndef COMMAND_INTERFACE_H
#define COMMAND_INTERFACE_H

#include <stdint.h>

/**
 * @brief Handle incoming command from UART or other sources
 * 
 * @param command 16-bit command (header in upper byte, data in lower byte)
 */
void receive_command(uint16_t command);

/**
 * @brief Send command to FPGA and/or other destinations
 * 
 * @param command 16-bit command to send
 */
void send_command(uint16_t command);

#endif // COMMAND_INTERFACE_H 