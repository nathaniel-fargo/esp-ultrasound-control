#ifndef FPGA_BUS_GPIO_H
#define FPGA_BUS_GPIO_H

#define FPGA_DATA_0 12
#define FPGA_DATA_1 13
#define FPGA_DATA_2 14
#define FPGA_DATA_3 10
#define FPGA_DATA_4 11
#define FPGA_DATA_5 17
#define FPGA_DATA_6 9
#define FPGA_DATA_7 16

#define FPGA_CLK 18
#define FPGA_OE_B 8   // High: FPGA drives bus; Low: MCU drives bus
#define FPGA_SEN 1  // Active high transaction signal

// Array of Data GPIOs
extern const int data_pins[8];

#endif // FPGA_BUS_GPIO_H