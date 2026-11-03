#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
source toolchain.lock
mkdir -p logs build
stage=${1:-php}
case "$stage" in
    platform)
        cmake -S platform/pico -B build/platform -G Ninja \
            -DPICO_BOARD="$PICO_BOARD" -DPICO_PLATFORM="$PICO_PLATFORM" \
            -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
            2>&1 | tee logs/platform-configure.log
        cmake --build build/platform --parallel "${MICROPHP_JOBS:-4}" 2>&1 | tee logs/platform-build.log
        arm-none-eabi-size build/platform/microphp_platform_probe.elf | tee logs/platform-size.log
        printf 'Platform probe only: PHP compilation and execution remain unverified.\n'
        ;;
    prepare-php)
        ./scripts/apply-patches.sh
        (cd build/php-src && ./buildconf --force) 2>&1 | tee logs/php-buildconf.log
        export CC=arm-none-eabi-gcc
        export CXX=arm-none-eabi-g++
        # Matches the validated platform probe ABI (rp2350-arm-s). newlib has no
        # syscalls on bare metal, so --specs=nosys.specs supplies the _exit/_sbrk stubs;
        # it must appear only once or gcc errors on a duplicate spec rename.
        isa_flags='-mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp -mcmse -mfloat-abi=softfp'
        # -Os -ffunction-sections -fdata-sections: compile PHP for size and
        # split every function/data object into its own linker section, so
        # the firmware link's -Wl,--gc-sections (platform/pico/CMakeLists.txt)
        # can actually discard unreachable PHP code and data at
        # per-symbol granularity instead of pulling in whole .o files for one
        # needed symbol. Without this, libphp.a was built entirely at -O0
        # with no section splitting -- see
        # reviews/037-codex-review-fiber-exclusion.md and
        # reviews/038-link-reachability-baseline.md.
        # MICROPHP_DIAG_CFLAGS: an optional, empty-by-default hook for
        # temporary, reversible pre-Core heap diagnostic experiments. The
        # current proven/candidate combination for hardware testing
        # (reviews/124) deliberately OMITS
        # MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS: reviews/104/106/108
        # found that flag's high-volume, already-proven module-startup
        # telemetry was causing later diagnostic writes to truncate
        # on-device before reaching the operation actually under test,
        # even though the flag itself never changes program behavior;
        # reviews/120 confirmed its detailed standard-MINIT telemetry has
        # completed its purpose (Stage 117 used it once more, with the
        # flag added back temporarily, to localize the HTTP URL-wrapper
        # boundary, and reviews/124 then localized the FTP URL-wrapper
        # boundary below from that same evidence without needing to
        # re-enable it).
        # MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1 -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1 -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1 -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1 -DMICROPHP_DIAG_SKIP_SPL_MODULE=1 -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1 -DMICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1 -DMICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1 -DMICROPHP_DIAG_SMALL_COMPILER_ARENA=1 -DMICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS=1 -DMICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1 -DMICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER=1 -DMICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER=1 -DMICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION=1 -DMICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE=1 -DMICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE=1 -DMICROPHP_DIAG_SMALL_VM_STACK=1 -DMICROPHP_DIAG_SMALL_OBJECT_STORE=1 -DMICROPHP_DIAG_SMALL_SYMBOL_TABLE=1 -DMICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES=1 -DMICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS=1 -DMICROPHP_DIAG_MINIMAL_EVAL_SCRIPT=1 -DMICROPHP_DIAG_SMALL_AST_ARENA=1 -DMICROPHP_DIAG_TINY_COMPILER_ARENA=1 -DMICROPHP_DIAG_TINY_VM_STACK=1 -DMICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS=1 -DMICROPHP_DIAG_STMT_COMPILE_MARKERS=1 -DMICROPHP_DIAG_EXPR_COMPILE_MARKERS=1 -DMICROPHP_DIAG_CONDITIONAL_STEP_MARKERS=1 -DMICROPHP_DIAG_OPARRAY_GROWTH_MARKERS=1 -DMICROPHP_DIAG_LITERAL_MARKERS=1 -DMICROPHP_DIAG_STRING_INTERNING_MARKERS=1 -DMICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE=1"
        # (reviews/212-213 removed MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS
        # and MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS from this quiet
        # profile. MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS remains
        # available in Zend/zend.c (patches/033) for a build
        # re-investigating that telemetry.
        # MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS's own patch was
        # retired (reviews/238) -- its #ifdef block no longer applies to
        # main/main.c; see patches/retired/032-request-startup-heap-reports.patch
        # to restore it first if that telemetry is needed again.)
        # (see main/main.c, ext/standard/basic_functions.c,
        # ext/uri/php_uri.c, Zend/zend.c, and Zend/zend_compile.c for
        # the matching #ifdefs; MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS
        # remains available in ext/standard/basic_functions.c and may
        # still be added back for a build specifically re-investigating
        # standard-MINIT internals). Unset or empty reproduces the
        # normal build exactly; never set by this script itself. See
        # reviews/057-codex-review-pre-core-hardware-accounting.md,
        # reviews/058-ini-and-standard-ab-experiments.md,
        # reviews/061-date-omission-and-curated-standard.md,
        # reviews/065-reflection-omission.md,
        # reviews/068-codex-review-stage-065-hardware.md,
        # reviews/072-codex-review-stage-069-hardware.md,
        # reviews/076-codex-review-stage-073-hardware.md,
        # reviews/080-codex-review-stage-077-hardware.md,
        # reviews/084-codex-review-stage-081-hardware.md,
        # reviews/088-codex-review-stage-085-hardware.md,
        # reviews/092-codex-review-stage-089-hardware.md,
        # reviews/096-codex-review-stage-093-hardware.md,
        # reviews/100-codex-review-stage-097-hardware.md,
        # reviews/104-codex-review-stage-101-hardware.md,
        # reviews/108-codex-review-stage-105-hardware.md,
        # reviews/112-codex-review-stage-109-hardware.md,
        # reviews/120-codex-review-stage-117-hardware.md, and
        # reviews/124-codex-review-stage-121-hardware.md.
        : "${MICROPHP_DIAG_CFLAGS:=}"
        export CFLAGS="$isa_flags -Os -ffunction-sections -fdata-sections $MICROPHP_DIAG_CFLAGS"
        export LDFLAGS="$isa_flags --specs=nosys.specs"
        # No standalone SAPI binary will ever run on Pico; embed a static
        # libphp.a into platform/pico's own C main() instead. See
        # reviews/011-codex-direction-review.md and reviews/012-minimal-embed-sapi.md.
        # PCRE JIT needs sys/mman.h and executable-memory support this target
        # doesn't have; the bundled pcre2_jit_compile.c still builds (as an
        # inert stub) but no longer touches mman.h once JIT is off. See
        # reviews/014-exclude-opcache-and-pcre-jit.md.
        # Fiber needs sys/mman.h (guarded native stack + guard pages) and has
        # no use case on this target; disabled as an explicit product
        # decision (not merely inferred from HAVE_SYS_MMAN_H) via the
        # default-enabled --disable-fibers configure switch. See
        # reviews/035-codex-review-system-allocator.md and
        # reviews/036-disable-fibers.md.
        # ext/lexbor (a ~1.6 MB bundled HTML/CSS/DOM engine) is outside the
        # minimum PHP language runtime this target needs; its only
        # consumer in this build is ext/uri's Uri\WhatWg\Url class (the
        # WHATWG-spec URL parser). Disabling it via the default-enabled
        # --disable-lexbor switch excludes lexbor and that one class;
        # ext/uri itself stays enabled, since its Uri\Rfc3986\Uri class and
        # its generic internal URI-parsing API (php_uri_get_parser() and
        # friends) do not need lexbor and are depended on unconditionally
        # by main/streams/streams.c and ext/standard's ftp:// and http://
        # stream wrappers -- discovered only by attempting the real
        # firmware link, not by inspection. See
        # reviews/039-codex-review-link-reachability.md and
        # reviews/040-exclude-uri-lexbor.md.
        # A bare-metal Pico has no operating-system process model, shell,
        # child process, pipes, or sendmail process; exec/system/passthru/
        # shell_exec/proc_nice, proc_open and friends, popen/pclose, and
        # mail()'s sendmail invocation are excluded via the default-enabled
        # --disable-external-process switch rather than linked to
        # pretend-success stubs. See
        # reviews/041-codex-review-lexbor-exclusion.md and
        # reviews/042-exclude-external-process.md.
        (cd build/php-src && ./configure --host=arm-none-eabi --build=$(uname -m)-unknown-linux-gnu --disable-all --without-libxml --enable-embed=static --disable-cli --disable-cgi --disable-phpdbg --without-pcre-jit --disable-fibers --disable-lexbor --disable-external-process) 2>&1 | tee logs/php-configure.log
        ;;
    php)
        if [[ ! -x platform/pico/build-php.sh ]]; then
            echo 'PHP cross-build is not implemented. Next task: tasks/001-php-configure.md' >&2
            exit 2
        fi
        ./platform/pico/build-php.sh 2>&1 | tee logs/php-build.log
        ;;
    *) echo 'Usage: ./scripts/build.sh [platform|prepare-php|php]' >&2; exit 2 ;;
esac
