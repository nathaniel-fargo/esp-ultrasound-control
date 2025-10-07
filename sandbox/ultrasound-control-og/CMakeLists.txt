cmake_minimum_required(VERSION 3.16.0)

# Include the ESP-IDF project setup
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Set your project name
project(ultrasound-control)

# LittleFS component
get_filename_component(configName "${CMAKE_BINARY_DIR}" NAME)
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_SOURCE_DIR}/.pio/libdeps/${configName}/esp_littlefs")