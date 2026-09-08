# Stage 014 (tasks/007) — Exclude OPcache and PCRE JIT, re-baseline

Date: 2026-09-08

Status: ready for user/reviewer inspection. Build-graph reduction and
documentation correction only, per the task's explicit scope limit — no
POSIX API compile cause was fixed in this stage. Full compilation, linking,
initialization, execution, and on-device success all remain unverified.

## Result

Added `patches/009-exclude-opcache-no-shm.patch` and `--without-pcre-jit` to
`scripts/build.sh`'s `prepare-php` configure invocation. Verified via the
official pipeline:

- `PHP_SAPI = embed`, `PHP_BINARIES = ` (empty), `OVERALL_TARGET = libphp.la`
  (unchanged from Stage 012).
- `ext/opcache/*.lo` is **absent** from the generated Makefile (zero matches
  for `grep -o 'ext/opcache/[a-zA-Z0-9_/]*\.lo' Makefile`).
- Generated `main/internal_functions.c` **no longer** includes or registers
  OPcache (zero matches for `grep -n opcache main/internal_functions.c`).
- `ext/pcre/pcre2lib/pcre2_jit_compile.lo` now **compiles cleanly** (exit 0)
  — it remains structurally part of PCRE2's bundled source list (compiled as
  an inert stub when JIT is disabled) but is no longer a failing target and
  no longer touches `sys/mman.h`.
- All 9 patches (the 8 prior plus this stage's new one) apply cleanly from
  the pinned php-src commit via `scripts/apply-patches.sh`.
- CLI, CGI, phpdbg, and FastCGI remain absent, unaffected by this stage.
- A fresh full-tree `make -k -j1` survey now shows **7 failing targets**,
  down from 9 in `reviews/012-minimal-embed-sapi.md`.
- Working tree is clean after commit.

## Starting point

`reviews/013-codex-review-embed-rework.md` (an independent review of the
Stage 012 commit) found that `tasks/006-minimal-embed-sapi.md` and
`reviews/012-minimal-embed-sapi.md` both claimed `ext/opcache/*` had
disappeared from the object list — but the generated Makefile actually
still contained 15 OPcache object files and `main/internal_functions.c`
still registered `phpext_opcache_ptr`. This task
(`tasks/007-exclude-opcache-and-pcre-jit.md`) was written to fix both the
build-graph reality and the documentation mismatch, explicitly scoped to
exclude any other compile-cause fixing.

## First error / root cause

**OPcache**: `ext/opcache/config.m4` has no `PHP_ARG_ENABLE([opcache], ...)`
at all — unlike every other bundled extension, it exposes no
`--enable-opcache`/`--disable-opcache` flag. `PHP_NEW_EXTENSION([opcache],
...)` runs unconditionally near the end of the file, registering all of
OPcache's sources and module entry regardless of `--disable-all` or SAPI
selection. A few lines later, the file checks
`php_cv_shm_ipc`/`php_cv_shm_mmap_posix`/`php_cv_shm_mmap_anon` (all
correctly "no" on this target — confirmed by those same checks, which use
`AC_RUN_IFELSE`/cross-compile fallback logic already present and unmodified)
and prints `AC_MSG_WARN("No supported shared memory caching support was
found... Opcache will be disabled.")` — but this warning is purely
informational. It documents what OPcache will do to *itself* at PHP
*startup* (detect no usable shared memory backend and disable its own
runtime behavior); it does not, and was never wired to, prevent the
extension's objects or module registration from entering the *build*.

**PCRE JIT**: `ext/pcre/pcre2lib/pcre2_jit_compile.c` requires `sys/mman.h`
for its JIT code generation (allocating executable memory pages) and
`PTHREAD_MUTEX_INITIALIZER` for internal locking, both absent on this
target. `ext/pcre/config0.m4` already exposes `--without-pcre-jit`
(`PHP_ARG_WITH([pcre-jit], ..., [yes], [no])`, ⇒ default enabled), a
supported, standard configure option — no patch was needed for this half.

## Chosen change

1. **`patches/009-exclude-opcache-no-shm.patch`** (`ext/opcache/config.m4`):
   moved the `PHP_NEW_EXTENSION([opcache], ...)` call — along with its
   dependent `PHP_ADD_EXTENSION_DEP` calls, the JIT build-directory
   registration, and the header install — into the `else` branch of the
   existing `if test "$php_cv_shm_ipc" != "yes" && ...` check, so they only
   run when a real shared memory backend was actually found. When none is
   found, only the pre-existing warning fires now — matching what it always
   claimed to do. No new detection logic was invented; the exact same,
   already-correct condition is reused for both the message and the actual
   build decision.
2. **`scripts/build.sh`**: added `--without-pcre-jit` to `prepare-php`'s
   `./configure` invocation.
3. **Documentation correction**: added a correction note to
   `tasks/006-minimal-embed-sapi.md` (the claim that `ext/opcache/*`
   disappeared in Stage 012 was based on a truncated terminal dump during
   manual testing and was never actually verified by grepping for
   `ext/opcache`) and to `reviews/012-minimal-embed-sapi.md` (which had
   already correctly tracked OPcache as a remaining, not-yet-excluded
   cause — added a closing note pointing to this stage's fix). Updated
   `PORTING.md`'s Current state with Stage 13 (the review) and Stage 14
   (this fix).

## Disabled functionality / shim semantics

OPcache (bytecode caching) is now genuinely excluded from the build on this
target, matching what its own configure-time warning already claimed. This
is not a new disable decision — it enforces the outcome the existing,
unmodified detection logic already determined was correct; no new
assumptions were introduced. PCRE2's regular expression matching is
unaffected; only its JIT-compiled fast path is disabled, falling back to
PCRE2's normal (non-JIT) interpreter, which remains fully built and
functional.

## Patch dependencies

None. Independent of `patches/001`–`008`.

## Before / after commands and exit codes

| Command | Before (Stage 012) | After (Stage 014) |
|---|---|---|
| `grep -o 'ext/opcache/[a-zA-Z0-9_/]*\.lo' Makefile` | 15 matches | 0 matches |
| `grep -n opcache main/internal_functions.c` | matches (`zend_accelerator_module.h` include, `phpext_opcache_ptr` registration) | 0 matches |
| `make ext/pcre/pcre2lib/pcre2_jit_compile.lo` | exit 2, `fatal error: sys/mman.h: No such file or directory` | exit 0 |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 8 patches applied | 9 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0, `PHP_SAPI = embed`, `PHP_BINARIES` empty | exit 0, unchanged `PHP_SAPI`/`PHP_BINARIES`/`OVERALL_TARGET` |
| Full-tree `make -k -j1` failing target count | 9 | 7 |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

Seven targets across three already-known, independent categories (first
meaningful error for each, captured individually to avoid `-j`
parallel-output misattribution):

| Target | First error |
|---|---|
| `Zend/zend_alloc.lo` | `fatal error: sys/mman.h: No such file or directory` |
| `Zend/zend_fibers.lo` | `fatal error: sys/mman.h: No such file or directory` |
| `ext/spl/spl_directory.lo` | `error: 'DT_DIR' undeclared (first use in this function)` |
| `main/php_ini.lo` | `error: invalid use of undefined type 'struct dirent'` |
| `main/streams/glob_wrapper.lo` | `error: 'DT_UNKNOWN' undeclared (first use in this function)` |
| `main/streams/userspace.lo` | `error: 'DT_UNKNOWN' undeclared (first use in this function)` |
| `main/streams/xp_socket.lo` | `error: 'MSG_OOB' undeclared (first use in this function)` |

None fixed in this stage, per the task's explicit out-of-scope list (mmap
emulation, `zend_alloc.c`/`zend_fibers.c`, DIR/dirent remnants,
`xp_socket.c`, Pico SAPI/link/heap/UART/flashing, `uint32_t` format
warnings, external RAM/flash).

## Upgrade risk

Low for both changes. `--without-pcre-jit` is a stable, long-standing PHP
configure option. The `config.m4` patch restructures control flow around an
`if`/`else` without changing any of the existing shared-memory detection
logic itself — a future PHP version's `ext/opcache/config.m4` would need
re-deriving only if it restructures this specific section, same class of
risk as the other `config.m4`/`.ac` patches already accepted.

## Next stage

Per `reviews/011`'s original next-stage list (still the larger remaining
work): define `sapi/microphp` or equivalent, select only the sources needed
for the first execution target, build a real `platform/pico/build-php.sh`
entry point, and decide the `_sbrk`/heap strategy. The `sys/mman.h`,
`DIR`/`dirent`, and `xp_socket.c` causes remain open and unfixed,
deliberately, pending that larger architectural work — per `reviews/013`'s
tracked risk, the `uint32_t` format-specifier mismatches noted in the
survey warnings also remain unaddressed and should get a dedicated ABI
review before runtime testing, not an opportunistic fix.
