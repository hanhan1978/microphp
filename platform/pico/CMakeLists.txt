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

# posix_shims.c: the Pico platform compatibility layer for the POSIX/
# newlib symbols the retained PHP runtime still references after
# patches/001-018 (Zend core, ext/standard, ext/spl, ext/date, ext/pcre,
# ext/uri, ext/hash, ext/json, ext/random, TSRM, sapi/embed). None of
# these are scattered into php-src patches -- the boundary belongs here,
# in target-specific platform code, not in PHP source. See
# reviews/043-codex-review-external-process-exclusion.md and
# reviews/044-pico-posix-compat-layer.md.
# heap_probe.c: temporary Core-MINIT heap telemetry (reviews/049's
# captured transcript localized a Pico SDK "Out of memory" allocator
# panic to somewhere inside Core's MINIT; this wraps _sbrk() -- the one
# lower-level primitive not already claimed by pico_malloc's own
# malloc/calloc/realloc/free wraps -- to report heap state between
# Core's registration substeps; reviews/054/Stage 55 extended its use
# to cover every pre-Core php_module_startup() phase and each internal
# extension's registration cost individually, once reviews/054's
# hardware evidence showed most heap consumption happens before Core's
# MINIT is even reached). Remove once the responsible substep is
# identified and fixed. See
# reviews/049-codex-review-module-minit-localization.md,
# reviews/050-core-minit-heap-localization.md, and
# reviews/055-pre-core-heap-accounting.md.
add_executable(microphp main_php.c posix_shims.c heap_probe.c)
target_include_directories(microphp PRIVATE
    "${MICROPHP_PHP_SRC_DIR}"
    "${MICROPHP_PHP_SRC_DIR}/main"
    "${MICROPHP_PHP_SRC_DIR}/Zend"
    "${MICROPHP_PHP_SRC_DIR}/TSRM"
)

# MicroPHP: forward the same MICROPHP_DIAG_CFLAGS environment variable
# scripts/build.sh's "prepare-php" stage already uses to select
# build/php-src's own -DMICROPHP_DIAG_* diagnostic macros (reviews/172).
# Some diagnostics (starting with MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT) live
# entirely in this platform target's own sources (main_php.c), not in
# php-src, so they need those same -D flags applied here too. Reusing one
# variable keeps a single build invocation's flag set consistent across
# both halves of the build rather than requiring two separate settings to
# be kept in sync by hand. Parsed only if set; empty/unset reproduces the
# normal build exactly, matching every existing MICROPHP_DIAG_* flag's
# off-by-default contract. See
# reviews/172-codex-review-stage-169-hardware.md.
if(DEFINED ENV{MICROPHP_DIAG_CFLAGS})
    separate_arguments(MICROPHP_DIAG_CFLAGS_LIST UNIX_COMMAND "$ENV{MICROPHP_DIAG_CFLAGS}")
    target_compile_options(microphp PRIVATE ${MICROPHP_DIAG_CFLAGS_LIST})
endif()
# Match the two preprocessor definitions build/php-src's own compile of
# sapi/embed/php_embed.c uses that actually change what its public headers
# expose or expand to for this translation unit (not warning/optimization
# flags -- see reviews/019-codex-review-execution-heap-evidence.md):
# - _GNU_SOURCE: without it, newlib's <string.h> hides memrchr()/mempcpy(),
#   which Zend/zend_operators.h's inline helpers call, causing implicit
#   declarations (wrong assumed signature) rather than a link error.
# - ZEND_ENABLE_STATIC_TSRMLS_CACHE=1: Zend/zend.h and Zend/zend_API.h key
#   the ZEND_TSRMG/ZEND_TSRMLS_CACHE* macro family on this define. Every
#   object in libphp.a is compiled with it set; leaving it unset here would
#   make this translation unit's inline expansions of those macros disagree
#   with the rest of the library.
target_compile_definitions(microphp PRIVATE
    _GNU_SOURCE
    ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)
# MicroPHP: temporary Core-MINIT allocator telemetry (reviews/051's
# correction to Stage 050's heap_probe.c approach). pico_malloc/malloc.c
# (an INTERFACE source of the pico_malloc component, so it compiles as
# part of THIS target with THESE definitions, not as a separately
# pre-built SDK library) already prints "malloc/calloc/realloc N failed
# to allocate memory" immediately before its own check_alloc() panics on
# a null result -- unconditional on PICO_DEBUG_MALLOC_LOW_WATER below,
# only gated on PICO_DEBUG_MALLOC itself -- so enabling it here is
# sufficient to make the failing allocation's kind and requested byte
# count visible before the "Out of memory" panic, which
# platform/pico/heap_probe.c's own _sbrk-wrap telemetry (kept, see
# below) could not do: execution never returns to print its own
# post-failure static counters once pico_malloc panics.
# PICO_DEBUG_MALLOC_LOW_WATER additionally makes a *successful*
# allocation whose end address crosses this threshold print too,
# covering the "non-null but crosses __StackLimit" panic path
# check_alloc() also has -- it does not gate the failure branch above,
# so the critical failure-path visibility is unconditional regardless of
# this value. reviews/054's captured hardware transcript showed the
# heap already operating within a few tens of KB of __StackLimit
# (0x20080000 on this board) from very early in startup, so the
# previous 32 KB-below threshold (reviews/052) printed a very large
# number of ordinary successful allocations throughout Core's
# registration -- exactly the "obscures the coarse phase results"
# problem reviews/054 asks to avoid now that Stage 55 adds coarser
# pre-Core phase/module checkpoints of its own. Raised to exactly
# __StackLimit itself: the success-branch print (`rc + size >
# LOW_WATER`) now fires only when an allocation's end address reaches or
# exceeds __StackLimit -- i.e. only when it is on the verge of (or past)
# the same boundary check_alloc()'s own second panic condition checks --
# eliminating ordinary-allocation noise while still catching that panic
# path precisely. See reviews/054-codex-review-hardware-core-oom.md and
# reviews/055-pre-core-heap-accounting.md.
target_compile_definitions(microphp PRIVATE
    PICO_DEBUG_MALLOC=1
    PICO_DEBUG_MALLOC_LOW_WATER=0x20080000
)
# --gc-sections discards unreachable code/data sections at link time; it is
# effective here only because build/php-src's own CFLAGS (scripts/build.sh)
# now add -ffunction-sections -fdata-sections, splitting libphp.a's objects
# finely enough for the linker to drop what main_php.c never reaches. See
# reviews/037-codex-review-fiber-exclusion.md and
# reviews/038-link-reachability-baseline.md.
target_link_libraries(microphp pico_stdlib "${MICROPHP_PHP_LIB}" m)
target_link_options(microphp PRIVATE "LINKER:-Map=microphp.map" "LINKER:--gc-sections" "LINKER:--wrap=_sbrk")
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
