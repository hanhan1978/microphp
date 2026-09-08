#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
cd "$root"
source toolchain.lock

if [[ ! -f build/php-src/Makefile ]]; then
	echo 'build/php-src is not configured. Run ./scripts/build.sh prepare-php first.' >&2
	exit 2
fi

echo '--- Building PHP (embed SAPI static library) ---'
if ! (cd build/php-src && make) 2>&1 | tee logs/php-build.log; then
	echo 'PHP library build failed. See logs/php-build.log for the first error.' >&2
	echo 'PHP objects compiled: partial. PHP library linked: no.' >&2
	exit 1
fi

php_lib="build/php-src/.libs/libphp.a"
if [[ ! -f "$php_lib" ]]; then
	echo "make succeeded but $php_lib was not produced; libtool layout may have changed." >&2
	exit 1
fi
echo "PHP library linked: $php_lib"

echo '--- Configuring and building the Pico firmware (microphp target) ---'
cmake -S platform/pico -B build/platform -G Ninja \
	-DPICO_BOARD="$PICO_BOARD" -DPICO_PLATFORM="$PICO_PLATFORM" \
	-DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	2>&1 | tee logs/php-firmware-configure.log

if ! cmake --build build/platform --target microphp --parallel "${MICROPHP_JOBS:-4}" 2>&1 | tee logs/php-firmware-build.log; then
	echo 'Pico firmware link failed. See logs/php-firmware-build.log for the first error.' >&2
	echo 'PHP library linked: yes. Pico firmware linked: no.' >&2
	exit 1
fi

elf="build/platform/microphp.elf"
if [[ ! -f "$elf" ]]; then
	echo "cmake build reported success but $elf was not produced." >&2
	exit 1
fi

echo '--- Pico firmware linked; recording size and map ---'
arm-none-eabi-size "$elf" | tee logs/php-firmware-size.log
printf 'PHP objects compiled: yes. PHP library linked: yes. Pico firmware linked: yes.\n'
printf 'PHP initialization, PHP execution, and device execution remain unverified.\n'
