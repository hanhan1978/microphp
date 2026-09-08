# Stage 016 — Pico firmware integration boundary: build-php.sh, embed SAPI, first link attempt

Date: 2026-09-08

Status: ready for user/reviewer inspection. The official `scripts/build.sh
php` path now exists and runs, stopping at the first real, already-known
failure on the intended firmware path. PHP compilation as a whole, the PHP
static library, the Pico firmware link, PHP initialization, PHP execution,
and device execution all remain unverified — see "State separation" below.

## Result

- Implemented the official `platform/pico/build-php.sh`, invoked by
  `docker compose run --rm builder ./scripts/build.sh php`.
- Added `platform/pico/main_php.c`, the firmware entry point.
- Extended `platform/pico/CMakeLists.txt` with a new `microphp` executable
  target (the existing `microphp_platform_probe` target from Stage 0 is
  untouched).
- Ran the real command. It builds most of PHP, then stops explicitly and
  cleanly at `ext/spl/spl_directory.c`'s `DT_DIR`/`DT_REG` — the same,
  already-known DIR/dirent cause from `reviews/007` and `reviews/014` — with
  a clear failure message and non-zero exit. The CMake/Pico link step was
  never reached.

## Decision: reuse `sapi/embed`, do not create `sapi/microphp`

Per the task's explicit instruction to decide this concretely rather than
create a new SAPI merely for naming: `sapi/embed/php_embed.c` was read in
full. Its I/O is entirely standard-C-library based:
`php_embed_ub_write()` calls `write(STDOUT_FILENO, ...)` (when
`PHP_WRITE_STDOUT` is defined) or `fwrite(..., stdout)` otherwise;
`php_embed_log_message()` calls `fprintf(stderr, ...)`. None of this is
POSIX-specific beyond the standard C library's own I/O layer.

The Stage 0 platform probe already validated
(`reviews/000-bootstrap.md`) that linking `pico_stdlib` with
`pico_enable_stdio_usb(target, 1)` retargets the standard C library's
output so that `printf`/`puts` route to USB CDC serial. Since this
retargeting happens at the C library / Pico SDK runtime layer, not the SAPI
layer, `sapi/embed`'s existing `write()`/`fwrite()`/`fprintf(stderr, ...)`
calls should route to the same USB serial transparently once linked against
the same `pico_stdlib` component — no PHP-side code changes needed for
output.

The other `php_embed_init()` behaviors — `signal(SIGPIPE, SIG_IGN)` (already
conditionally compiled only `#if defined(SIGPIPE) && defined(SIG_IGN)`),
`zend_signal_startup()` (already compiling cleanly on this target per every
prior stage's survey — `Zend/zend_signal.lo` has never appeared in any
failing-target list), and `php_import_environment_variables()` (a no-op
when there is no environment to import) — are all either already
conditionally absent or harmless no-ops on this target. None of them
require Pico-specific handling for the "execute one fixed embedded script"
Milestone 1 target.

**Conclusion**: no Pico-specific I/O, startup, shutdown, or memory behavior
currently requires diverging from `sapi/embed` as shipped. Reused it
unmodified. This decision should be revisited only if/when a concrete,
demonstrated need appears (e.g. a custom allocator hook, a "read script
from flash" input path, or hardware-specific functions) — not before.

## `platform/pico/main_php.c`

Explicit (not macro-based) init/execute/shutdown sequence, so that
"shut PHP down if initialization reached that point" is enforced by an
actual `if` on `php_embed_init()`'s return value rather than the
`PHP_EMBED_START_BLOCK`/`END_BLOCK` macros' unconditional shutdown call:

```c
int embed_status = php_embed_init(0, NULL);
if (embed_status != SUCCESS) {
    printf("MicroPHP: php_embed_init failed; PHP is not initialized.\n");
} else {
    zend_first_try {
        zend_eval_string(MICROPHP_SCRIPT, NULL, "MicroPHP main.php");
    } zend_end_try();
    php_embed_shutdown();
}
```

`MICROPHP_SCRIPT` is a fixed, compiled-in string
(`echo "Hello MicroPHP\n";`) per PLAN.md's Milestone 1 — no filesystem
exists yet (Milestone 3), so `/app/main.php` is not read from disk.
`stdio_init_all()` + a 2-second `sleep_ms` before the first output matches
the already-validated Stage 0 probe, so USB serial has time to enumerate.
The firmware then loops printing a halted/status message forever (there is
no OS to return to).

## `platform/pico/CMakeLists.txt`

Added a new `microphp` executable target, alongside the untouched
`microphp_platform_probe`:

- `target_include_directories`: the same `main/`, `Zend/`, `TSRM/`, and
  build-root include paths every other PHP compile unit already uses, so
  `sapi/embed/php_embed.h`'s transitive includes (`main/php.h`,
  `main/SAPI.h`, etc.) resolve.
- `target_link_libraries`: `pico_stdlib`, the PHP static library path
  (`build/php-src/.libs/libphp.a` — libtool's real archive location for a
  `.la` target), and `m` (libm, since PHP's math functions need it).
- `target_link_options`: `LINKER:-Map=microphp.map`, since
  `pico_add_extra_outputs` does not produce a linker map on its own and the
  task requires one whenever an ELF is produced.
- `pico_enable_stdio_usb(microphp 1)` / `pico_enable_stdio_uart(microphp 0)`
  — matching the probe's already-validated choice.

**This target is written but not yet exercised**: `libphp.a` does not exist
(the PHP library build stops earlier — see below), so CMake configuration
and linking for `microphp` were never attempted in this stage. Its
correctness is unverified.

## `platform/pico/build-php.sh`

The official entry point for `scripts/build.sh php`. Sequence:

1. Verify `build/php-src/Makefile` exists (i.e. `prepare-php` has run);
   exit 2 with a clear message otherwise.
2. Run `make` in `build/php-src` (building toward `libphp.la`, the
   `OVERALL_TARGET`). On failure, print an explicit state summary ("PHP
   objects compiled: partial. PHP library linked: no.") and exit 1 — this
   is the branch actually taken in this stage's real run.
3. If `make` succeeds, confirm `build/php-src/.libs/libphp.a` exists.
4. Configure and build the Pico firmware's `microphp` CMake target via
   `cmake -S platform/pico -B build/platform` (the same invocation shape as
   the existing `platform` stage) then
   `cmake --build build/platform --target microphp`. On failure, print
   "PHP library linked: yes. Pico firmware linked: no." and exit 1.
5. If the ELF is produced, run `arm-none-eabi-size` and save its output to
   `logs/php-firmware-size.log`, then print the final state summary.

Every stage transition prints an explicit, accurate state sentence rather
than a bare exit code, so a failure at any point is unambiguous about what
did and did not succeed — matching the "no unconditional success stub"
requirement.

## Internal-RAM heap strategy (decision, not yet implemented or verified)

**Correction (reviews/017-codex-review-pico-integration-boundary.md):** the
original text below overstated what Stage 0 actually proved. The Stage 0
probe (`platform/pico/main.c`) only calls `puts()` and `sleep_ms()`; it
never calls `malloc()`, `free()`, or `_sbrk()`, and its linked ELF contains
none of those symbols because they were never needed. It did **not**
validate a working heap path — that claim was wrong. Source inspection
(confirmed during the reviews/017 review) shows Pico SDK 2.3.1 provides a
weak newlib `_sbrk(int incr)` in
`pico_clib_interface/newlib_interface.c`, starting at linker symbol `end`
and checking growth against `__StackLimit`, with the standard linker script
defining that heap region in internal RAM — this supports the design below,
but as of this writing it was source evidence, not a completed MicroPHP
link or runtime test. **`reviews/018-execution-status-and-heap-probe.md`
now provides that link-time evidence** (a dedicated allocator probe,
confirmed via the generated map file to link `_sbrk` from exactly that
`newlib_interface.c.o`, with no `--specs=nosys.specs`) — but allocation
success and usable headroom remain unverified on real hardware regardless,
since nothing here has run on a board.

`--specs=nosys.specs`'s `_sbrk` stub (used so far only to satisfy
`build/php-src`'s own configure-time trivial-link checks and individual
object compiles — see `reviews/001-php-configure.md`) must **not** be what
backs the actual firmware's heap. Decision: do **not** pass
`--specs=nosys.specs` at the final Pico executable link. Because object
files only contain unresolved references to syscalls like `_sbrk`,
whichever implementation is actually present at final link time is the one
used — the `.o` files compiled with `--specs=nosys.specs` earlier do not
lock in the nosys stub permanently.

This is a decision and a plan. `reviews/018` confirms the *symbol selection*
half of it at build/link time; it has not been exercised on `libphp.a`
itself, because the full firmware link step was never reached in this
stage or the next. It must be confirmed empirically for the actual
`microphp` target once the DIR/dirent causes blocking `libphp.a` are
resolved and a real link is attempted — at that point, watch
specifically for `_sbrk`/`_write`/`_exit` symbol resolution and confirm
which implementation (Pico SDK's or a leftover nosys reference) actually
gets linked in.

## First real result

```sh
docker compose run --rm builder ./scripts/build.sh php
```

Output (relevant excerpt):

```
--- Building PHP (embed SAPI static library) ---
...
/work/build/php-src/ext/spl/spl_directory.c: In function 'zim_RecursiveDirectoryIterator_hasChildren':
/work/build/php-src/ext/spl/spl_directory.c:1468:51: error: 'DT_DIR' undeclared (first use in this function)
/work/build/php-src/ext/spl/spl_directory.c:1470:58: error: 'DT_REG' undeclared (first use in this function)
make: *** [Makefile:1150: ext/spl/spl_directory.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

Exit code: 1.

Dependency chain: `scripts/build.sh php` → `platform/pico/build-php.sh` →
`make` (default target, `libphp.la`) → `$(PHP_GLOBAL_OBJS)` →
`ext/spl/spl_directory.lo` → `intern->u.dir.entry.d_type == DT_DIR` /
`== DT_REG`, both undeclared (no `dirent.h` on this target, same class of
cause already tracked in `reviews/006-disable-dir-family.md` and
`reviews/014-exclude-opcache-and-pcre-jit.md`'s remaining-failure table —
not fixed here, per this stage's explicit scope limit).

`build/platform/` contains only the pre-existing Stage 0 probe artifacts;
the CMake configure/build steps for the new `microphp` target were never
reached.

## State separation

| State | Status |
|---|---|
| PHP objects compiled | Partial — most of `PHP_GLOBAL_OBJS` compiles (confirmed across Stages 4–14); `ext/spl/spl_directory.c` and the other 6 already-known targets from `reviews/014` do not. |
| PHP library linked | No — `make` stops before producing `libphp.la`/`.libs/libphp.a`. |
| Pico firmware linked | No — never attempted; `build-php.sh` exits before reaching the CMake step. |
| PHP initialized | No — `php_embed_init()` is never executed (no firmware built to run it). |
| PHP source executed | No. |
| Device execution observed | No — no hardware was flashed or connected in this stage. |

## Disabled functionality / shim semantics

None. No PHP source or configure files were patched in this stage — only
new build orchestration (`build-php.sh`), a new firmware entry point
(`main_php.c`), and a new CMake target were added. `php-src` remains a
clean, pinned submodule; `git -C php-src status --porcelain` was empty
before and after.

## Patch dependencies

None — this stage added no `patches/*.patch` file.

## Scope limits observed

Per the task's explicit prohibitions: no mmap/socket/filesystem/DIR/fiber
stubs were added; none of the seven remaining `reviews/014` targets were
fixed (including the one this stage's real attempt reached,
`ext/spl/spl_directory.c` — its fix is deliberately deferred, even though
this run demonstrates it is genuinely reachable from the real firmware
build path); no external RAM/Flash was assumed; the official PHP lexer,
parser, and Zend Engine are untouched and unreplaced; no hardware was
flashed.

## Upgrade risk

`build-php.sh`'s hardcoded `build/php-src/.libs/libphp.a` path depends on
libtool's static-archive naming convention for the configured
`--enable-embed=static` target; if a future PHP version or libtool version
changes this layout, the path would need updating — flagged clearly with an
explicit existence check and error message rather than a silent failure.
The CMake `microphp` target's include-path list was chosen by pattern-
matching every other PHP compile unit's `-I` flags; if `main_php.c` or a
future firmware entry point needs an extension-specific header not covered
by `main/`/`Zend/`/`TSRM/`, that would surface as a compile error once the
DIR/dirent blocker is cleared and this target is actually exercised.

## Next stage

The immediate next reachable cause on the real firmware path is
`ext/spl/spl_directory.c`'s `DT_DIR`/`DT_REG` (this stage's run proves it is
genuinely reachable and necessary, per the task's own criterion for when a
missing dependency should be addressed — but fixing it was explicitly out
of this stage's scope). Fixing it, then re-running
`scripts/build.sh php`, will surface the next of the six remaining known
causes (or a new one) in turn — most likely `main/php_ini.c`,
`main/streams/glob_wrapper.c`, and `main/streams/userspace.c` (the rest of
the DIR/dirent family), then `main/streams/xp_socket.c` (sockets), then
`Zend/zend_alloc.c`/`Zend/zend_fibers.c` (`sys/mman.h`) — each one now
confirmed on the real path rather than only in the full-tree survey. Once
`libphp.a` actually builds, the CMake/Pico link step (untested in this
stage) becomes the next real unknown, including the `_sbrk`/heap strategy
verification noted above.
