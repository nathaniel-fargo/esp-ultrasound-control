// bus_cmd.h
#pragma once

typedef enum {
    BUS_CMD_NONE = 0,
    BUS_CMD_WRITE_CONFIG = 0,
    BUS_CMD_WRITE_IDLE = 1,
    BUS_CMD_READ_DATA = 2,
    BUS_CMD_READ_IDLE = 3  // New command type for stopping read operations
    // Add more commands as needed
} bus_cmd_t;