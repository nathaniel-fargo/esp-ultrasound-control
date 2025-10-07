#include "fpga/bus/bus_utils.h"
#include "fpga/bus/bus_gpio.h"

void bus_toggle_clock(bool high)
{
    gpio_set_level(FPGA_CLK, high ? 1 : 0);
}

void bus_precise_delay_cycles(int cycles) {
    while (cycles-- > 0) {
        asm volatile("nop");
    }
} 