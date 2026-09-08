# Stage 015 — Codex review of OPcache and PCRE JIT exclusion

Date: 2026-09-08

Reviewed commit: `834a28a Exclude OPcache and PCRE JIT from the build, re-baseline (tasks/007)`

## Verdict

Accepted. Keep commit `834a28a`.

The build-graph reduction is reproduced successfully and the implementation may proceed to the Pico integration stage. Do not return to broad full-tree POSIX stubbing.

## Independent verification

The official preparation command was rerun:

```sh
docker compose run --rm builder ./scripts/build.sh prepare-php
```

Result: exit 0.

Verified generated state:

```make
PHP_SAPI = embed
PHP_BINARIES =
OVERALL_TARGET = libphp.la
```

Additional checks:

- No `ext/opcache/*.lo` entries remain in the generated Makefile.
- Generated `main/internal_functions.c` does not include or register OPcache.
- Configure reports PCRE JIT disabled.
- `ext/pcre/pcre2lib/pcre2_jit_compile.lo` compiles successfully in the disabled-JIT configuration.
- The php-src worktree and parent repository were clean after verification.
- The seven remaining failing targets documented in `reviews/014-exclude-opcache-and-pcre-jit.md` match the survey log.

The focused `patches/009-exclude-opcache-no-shm.patch` is acceptable for this target. It reuses the existing shared-memory capability result and prevents registration of an extension that cannot operate on the platform.

## Correction to the previous review task

`tasks/007-exclude-opcache-and-pcre-jit.md` required `pcre2_jit_compile.lo` itself to disappear from the build graph. That requirement was inaccurate.

PHP's supported `--without-pcre-jit` path keeps `pcre2_jit_compile.c` in the bundled PCRE2 source list and compiles its disabled implementation. The relevant acceptance condition is that PCRE JIT is configured off, the source no longer requires executable-memory/mmap support, and the object compiles successfully. Stage 014 satisfies that condition. This discrepancy is documentation-only and does not block acceptance.

## Direction for the next stage

The next isolated stage must establish the real Pico firmware integration boundary. Its goal is to produce an official Pico SDK build attempt with a minimal PHP entry point and an explicit internal-RAM memory plan.

Do the following:

1. Inspect the standard embed SAPI implementation and identify the smallest initialization and execution path needed to run a PHP source string stored in firmware.
2. Decide whether to retain `sapi/embed` temporarily or introduce `sapi/microphp`. Record the concrete reason. Avoid creating a new SAPI merely for naming; create it only where Pico-specific I/O, startup, shutdown, or memory behavior requires it.
3. Implement the official `platform/pico/build-php.sh` entry point, invoked by:

   ```sh
   docker compose run --rm builder ./scripts/build.sh php
   ```

4. Integrate the selected PHP static objects/library into the existing Pico SDK CMake target.
5. Add a minimal firmware entry point whose intended path is:
   - initialize the Pico runtime and UART/stdio;
   - initialize PHP;
   - execute a fixed PHP source string compiled into firmware;
   - emit the result or a clear failure over UART/stdio;
   - shut PHP down if initialization reached that point.
6. Define the internal-RAM heap boundary and allocator connection plan. Do not treat the `nosys.specs` placeholder `_sbrk` as a functioning runtime heap.
7. Generate a linker map and run `arm-none-eabi-size` whenever an ELF is produced.
8. Stop at the first meaningful compile or link failure if resolving it would require a separate portability decision. Record the exact command, exit code, error, and dependency chain.
9. Separate these states explicitly in the review:
   - PHP objects compiled;
   - PHP library linked;
   - Pico firmware linked;
   - PHP initialized;
   - PHP source executed;
   - device execution observed.

## Scope limits

Do not fix all seven remaining targets as a batch.

Do not add mmap, socket, filesystem, DIR, or fiber stubs simply to reduce the full-make failure count. Only address a missing dependency when the new Pico link path proves it is reachable and necessary.

Do not add external RAM or external Flash.

Do not replace the official PHP 8.5 lexer, parser, or Zend Engine with a custom interpreter, parser, transpiler, or VM.

Do not claim success from unconditional initialization/execution stubs.

Do not flash hardware unless the user explicitly makes the board available and asks for device execution.

## Acceptance for the next stage

The next stage is reviewable when it provides:

- an implemented official `scripts/build.sh php` path;
- a Pico SDK CMake target that consumes the selected PHP build output;
- a minimal, concrete PHP initialization/execution entry point;
- a documented internal-RAM heap strategy;
- a reproducible first compile/link result;
- an ELF map and size report if linking succeeds;
- no unrelated POSIX sweep;
- a clean commit with a review record and explicit unverified items.

A link failure is an acceptable stage result when it is the first real failure on the intended firmware path and is documented accurately. Do not conceal it with unrelated stubs.
