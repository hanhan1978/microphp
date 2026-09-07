cmake_minimum_required(VERSION 3.25)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(microphp_platform_probe C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# Stage 0 proves the toolchain only. This target does not contain PHP.
add_executable(microphp_platform_probe main.c)
target_link_libraries(microphp_platform_probe pico_stdlib)
pico_enable_stdio_usb(microphp_platform_probe 1)
pico_enable_stdio_uart(microphp_platform_probe 0)
pico_add_extra_outputs(microphp_platform_probe)
