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
        (cd build/php-src && ./configure --host=arm-none-eabi --build=$(uname -m)-unknown-linux-gnu --enable-maintainer-zts --disable-libxml) 2>&1 | tee logs/php-configure.log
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
