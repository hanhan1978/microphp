# Stage 001 — PHP 8.5 cross-configuration baseline

Date: 2026-09-07

Status: ready for user/reviewer inspection. Configure does not yet succeed end to end.

## Result

Established a reproducible PHP 8.5.10 cross-configure entry point in
`scripts/build.sh prepare-php` and resolved the first meaningful configure failure.
A second, independent failure now blocks full configure success; it is recorded
below and left for the next stage.

## First error (before this stage)

```
$ docker compose run --rm builder ./scripts/build.sh prepare-php
...
checking whether the C compiler works... no
configure: error: in `/work/build/php-src':
configure: error: C compiler cannot create executables
```

`build/php-src/config.log` showed the real cause:

```
arm-none-eabi-gcc conftest.c >&5
.../arm-none-eabi/lib/libc.a(lib_a-exit.o): in function `exit':
.../newlib/libc/stdlib/exit.c:64: undefined reference to `_exit'
```

## Root cause

Two separate problems in `scripts/build.sh`, both introduced by an earlier
uncommitted experiment (see commit `08a7697`) and never validated against a real
build:

1. `CC=gcc` / `CXX=g++` pointed configure at the host compiler instead of the
   `arm-none-eabi` cross compiler, even though `--host=arm-none-eabi` was passed.
2. No target ISA flags or C runtime specs were set. Plain `arm-none-eabi-gcc` links
   against newlib, which has no syscalls on bare metal (`_exit`, `_sbrk`, ...) unless
   `--specs=nosys.specs` (or an equivalent) supplies stub implementations.

Separately, `./configure --help` showed that the two feature flags in the previous
draft, `--enable-maintainer-zts` and `--disable-libxml`, are not valid options for
this PHP version — configure silently ignored them with
`WARNING: unrecognized options`. The correct names are `--enable-zts` and
`--without-libxml`.

## Chosen change

`scripts/build.sh` (`prepare-php` stage):

- `CC=arm-none-eabi-gcc`, `CXX=arm-none-eabi-g++`.
- `CFLAGS` set to the same ISA/ABI flags already validated by the platform probe
  (`build/platform/compile_commands.json`, stage 0): `-mcpu=cortex-m33 -mthumb
  -march=armv8-m.main+fp+dsp -mcmse -mfloat-abi=softfp`. Reusing these avoids an ABI
  mismatch between PHP object files and the platform's firmware objects later.
- `LDFLAGS` set to the same ISA/ABI flags plus `--specs=nosys.specs`. The specs flag
  is kept out of `CFLAGS` deliberately: passing it in both `CFLAGS` and `LDFLAGS`
  makes autoconf's link check load `nosys.specs` twice, which gcc rejects
  (`attempt to rename spec 'link_gcc_c_sequence' to already defined spec
  'nosys_link_gcc_c_sequence'`). This was reproduced and confirmed during this stage.
- Replaced the invalid feature flags with `--disable-all --without-libxml`, matching
  PLAN.md's "minimal configuration first" priority and PORTING.md's requirement to
  never leave a guessed/no-op flag in the reproducible command.

Manual verification before touching `configure`:

```
$ arm-none-eabi-gcc conftest.c -o a.out            # fails, undefined reference to _exit
$ arm-none-eabi-gcc <isa flags> conftest.c <isa flags> --specs=nosys.specs -o b.out
# fails: duplicate specs rename
$ arm-none-eabi-gcc <isa flags> conftest.c <isa flags> --specs=nosys.specs -o b.out   # specs once only
# exit 0, produces a real ARM/EABI5 executable
```

## Disabled functionality / shim semantics

- All optional extensions disabled (`--disable-all`).
- libxml support excluded (`--without-libxml`).
- No PHP source was patched. No shims introduced. `patches/` remains empty.

## Patch dependencies

None. This stage only changes `scripts/build.sh`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 77, "C compiler cannot create executables" | exit 1, "Required inet_ntop not found." (configure runs ~230 checks further: build/host/target type, SAPI module selection [cli, phpdbg, cgi], headers, library probes) |

## Remaining failure

```
checking for inet_ntop... no
configure: error: in `/work/build/php-src':
configure: error: Required inet_ntop not found.
```

PHP core's system checks require `inet_ntop` unconditionally on this path. Bare-metal
newlib has no BSD sockets / `arpa/inet.h` implementation, so this is expected and is
an independent, unresolved cause — not fixed in this stage per the "one loop, one
cause" rule. Full cross-configure success remains unverified. Compilation, linking,
and execution are unverified.

## Upgrade risk

The ISA/ABI flags in `scripts/build.sh` are hand-copied from the platform probe's
CMake configuration rather than sourced from one shared definition. If `PICO_BOARD`
/ `PICO_PLATFORM` in `toolchain.lock` change, or the Pico SDK toolchain file changes
its default flags, `scripts/build.sh`'s `isa_flags` must be updated to match or PHP
object code and platform firmware object code will diverge in ABI at link time.

## Next stage

Investigate `inet_ntop` (and any sockets-dependent checks behind it) as the next
single evidenced cause: likely resolved either through configure-level exclusion of
socket-dependent core checks, or a minimal shim, per PORTING.md recording rules.
