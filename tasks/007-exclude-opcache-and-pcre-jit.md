# Stage 007 — Exclude OPcache and PCRE JIT, then re-baseline

Read `PLAN.md`, `AGENTS.md`, `PORTING.md`, `reviews/011-codex-direction-review.md`, `reviews/012-minimal-embed-sapi.md`, and `reviews/013-codex-review-embed-rework.md` before starting.

Work only on this stage.

## Objective

Make the generated static embed build exclude OPcache module sources and registration, disable bundled PCRE JIT through its supported configure option, correct the Stage 006 documentation mismatch, and produce a fresh failure baseline.

This is build-graph reduction. Do not fix any remaining POSIX API compile cause in this stage.

## Required work

1. Add `--without-pcre-jit` to the official `prepare-php` configure invocation.
2. Investigate why configure prints “Opcache will be disabled” after no shared-memory backend is found while still adding OPcache objects and `phpext_opcache_ptr`.
3. Make the smallest reproducible downstream patch or configuration change that prevents OPcache module sources and registration from entering the build when OPcache cannot operate.
4. Keep the official PHP 8.5 submodule clean. Put any permanent php-src change in one focused `patches/*.patch`, add it to `patches/series`, document its exact cause and dependency, and verify clean reapplication.
5. Regenerate through the official command:

   ```sh
   docker compose run --rm builder ./scripts/build.sh prepare-php
   ```

6. Verify the generated Makefile:
   - `PHP_SAPI = embed`
   - `PHP_BINARIES` is empty
   - `OVERALL_TARGET = libphp.la`
   - no `ext/opcache/*.lo` in any build object/module list
   - no PCRE JIT compile object
7. Verify generated `main/internal_functions.c` does not include or register OPcache.
8. Run a fresh serial survey:

   ```sh
   docker compose run --rm builder sh -c "cd build/php-src && make -k -j1"
   ```

9. Record exact failing targets, exit code, and first meaningful error for each category.
10. Correct the OPcache claims in `tasks/006-minimal-embed-sapi.md`, `reviews/012-minimal-embed-sapi.md`, and `PORTING.md` so they accurately describe both the old result and the Stage 007 correction.
11. Record the stage in a new review file and commit only the verified change.

## Acceptance

The stage is complete only when all of the following are evidenced:

- official `prepare-php` exits 0;
- all existing patches plus the new focused patch, if required, apply cleanly from the pinned php-src commit;
- OPcache objects are absent from the generated build graph;
- OPcache is absent from generated internal module registration;
- `pcre2_jit_compile.lo` is absent from the build graph;
- CLI, CGI, phpdbg, and FastCGI remain absent;
- a new full-tree failure list is recorded without claiming link or runtime success;
- working trees are clean after commit.

## Out of scope

- adding mmap emulation;
- fixing `Zend/zend_alloc.c` or `Zend/zend_fibers.c`;
- fixing DIR/dirent remnants;
- fixing `main/streams/xp_socket.c`;
- implementing the Pico SAPI, Pico SDK link, heap, UART execution, or device flashing;
- resolving the `uint32_t` format warnings;
- external RAM or Flash.

Stop after the single verified commit and wait for user/reviewer inspection.
