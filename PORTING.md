# MicroPHP porting notes

## Current state

- Target: Raspberry Pi Pico 2 W, RP2350 Arm Cortex-M33, core 0.
- Budget: onboard 520 KB SRAM / 4 MB flash; external memory is forbidden.
- PHP: 8.5.10, commit `34308a6666b2d489c509541ea9befea9e2b42348`.
- Stage 0 validated the compiler, SDK, ELF/UF2 generation, and PHP buildconf only.
  See `reviews/000-bootstrap.md` for measured results and limitations.
- Stage 1 established a reproducible cross-configure command (`scripts/build.sh
  prepare-php`: `arm-none-eabi-gcc`/`g++`, the platform probe's ISA/ABI flags,
  `--specs=nosys.specs`, `--disable-all --without-libxml`) and resolved the first
  configure failure (missing newlib syscall stubs). See `reviews/001-php-configure.md`.
- Stage 2 accepted the first porting patch,
  `patches/001-configure-optional-inet-functions.patch`: `configure.ac` no longer
  hard-fails when `inet_ntop`/`inet_pton` are absent. This target has no BSD
  sockets at all (no `sys/socket.h`, `netinet/in.h`, `arpa/inet.h`), and
  `main/network.c` (PHP core, always built) unconditionally assumes the full
  BSD sockets API with no guards around the calls. Decision: disable the
  network-dependent core code via patches rather than build a BSD-sockets
  compat shim, since networking is out of scope until Milestone 5. This patch
  only removes the configure-time abort; `main/network.c` itself is not yet
  disabled and remains a known, separate, not-yet-reached failure. Configure
  now fails later on `sigsetjmp` (Zend fiber support, unrelated to
  networking), an independent, unresolved cause. See
  `reviews/002-disable-network-configure-requirement.md`.
- Stage 3 accepted a second patch, `patches/002-zend-optional-sigsetjmp.patch`:
  `Zend/Zend.m4` no longer hard-fails when `sigsetjmp` is absent; it defines
  `HAVE_SIGSETJMP` on success instead, and `Zend/zend_portability.h`'s
  `SETJMP`/`LONGJMP`/`JMP_BUF` selection now checks that define rather than
  assuming every non-Windows target has `sigsetjmp`. Safe because the call
  site uses `sigsetjmp(a, 0)` (no signal mask save/restore), making it already
  functionally identical to plain `setjmp`/`longjmp` — the same fallback Zend
  already uses on `ZEND_WIN32`, just generalized. **`docker compose run --rm
  builder ./scripts/build.sh prepare-php` now exits 0**: cross-configure is
  fully reproducible and green. See `reviews/003-zend-optional-sigsetjmp.md`.
- Configure success is not compilation, linking, or execution success. Actual
  compilation (`make`) has not been attempted. `main/network.c`'s unconditional
  BSD sockets usage (stage 2) is expected to surface as the first compile
  error once that is attempted; it is not yet disabled.
- PHP compilation, linking, startup, and execution remain unverified.
- 2 porting patches accepted: `patches/001-configure-optional-inet-functions.patch`,
  `patches/002-zend-optional-sigsetjmp.patch`. No optional PHP features are
  promised yet.
- Wireless and filesystem integration are deferred.
- Agent execution uses OpenCode with the local Ollama model. Its configuration lives in
  `opencode.json`; `scripts/local-agent.sh` runs one bounded stage for review.
  End-to-end local stage completion is not validated yet: three integration probes
  stopped incomplete. See `reviews/000-opencode-runner.md` before starting PHP stage 001.

## Records for every porting decision

Record: stage / upstream file and symbol / first error / root cause / chosen change /
disabled functionality or shim semantics / patch dependencies / before and after commands
and exit codes / remaining failure / upgrade risk.

Unsupported operations must return a documented failure when reached. They must not
pretend to succeed. Any required PHP semantic change needs an explicit review record.

## Build reproducibility

The Docker base digest, ARM GCC, newlib, CMake, Ninja, Autoconf, Bison, re2c,
Pico SDK and picotool are pinned. Supporting Debian packages and transitive dependencies
are resolved from Debian repositories; `/opt/build-packages.lock` captures all installed
versions. This is not yet a complete historical package mirror. Preserve the validated
image with `docker image save` if exact later reconstruction is required.

## Sources

- https://github.com/php/php-src/tree/php-8.5.10
- https://github.com/raspberrypi/pico-sdk/releases/tag/2.3.1
- https://github.com/raspberrypi/picotool/releases/tag/2.3.1
- https://datasheets.raspberrypi.com/picow/pico-2-w-datasheet.pdf
