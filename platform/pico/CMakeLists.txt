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

# Milestone 1: link the embed-SAPI PHP static library built separately by
# scripts/build.sh's "php" stage from build/php-src's own Makefile
# (arm-none-eabi cross toolchain, --enable-embed=static). Linking against
# pico_stdlib (with USB stdio enabled, the same as the stage 0 probe above)
# retargets the standard C library's write()/fwrite() calls, which is why
# sapi/embed is reused unmodified here instead of a new Pico-specific SAPI
# -- see reviews/016-pico-embed-integration.md for the full reasoning.
# libphp.a does not exist until build/php-src's own build succeeds; as of
# reviews/016 that build stops earlier (a known, separate DIR/dirent cause),
# so this target is written but not yet verified to configure or link.
set(MICROPHP_PHP_SRC_DIR "${CMAKE_SOURCE_DIR}/../../build/php-src")
set(MICROPHP_PHP_LIB "${MICROPHP_PHP_SRC_DIR}/.libs/libphp.a")

add_executable(microphp main_php.c)
target_include_directories(microphp PRIVATE
    "${MICROPHP_PHP_SRC_DIR}"
    "${MICROPHP_PHP_SRC_DIR}/main"
    "${MICROPHP_PHP_SRC_DIR}/Zend"
    "${MICROPHP_PHP_SRC_DIR}/TSRM"
)
target_link_libraries(microphp pico_stdlib "${MICROPHP_PHP_LIB}" m)
target_link_options(microphp PRIVATE "LINKER:-Map=microphp.map")
pico_enable_stdio_usb(microphp 1)
pico_enable_stdio_uart(microphp 0)
pico_add_extra_outputs(microphp)

# Allocator link probe (reviews/017 correction 2 /
# reviews/018-execution-status-and-heap-probe.md): a small, isolated target
# with no PHP dependency, so it can build and link today. It answers only
# which _sbrk implementation a heap-using program selects on this target at
# build/link time -- no --specs=nosys.specs is used here (that flag is only
# ever applied to build/php-src's own compile-time checks, never to a Pico
# firmware link). This is compile/link evidence only, not proof that
# allocation works: nothing here has been run on real hardware.
add_executable(microphp_allocator_probe allocator_probe.c)
target_link_libraries(microphp_allocator_probe pico_stdlib)
target_link_options(microphp_allocator_probe PRIVATE "LINKER:-Map=microphp_allocator_probe.map")
pico_enable_stdio_usb(microphp_allocator_probe 1)
pico_enable_stdio_uart(microphp_allocator_probe 0)
pico_add_extra_outputs(microphp_allocator_probe)
