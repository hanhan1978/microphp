# Stage 026 (reviews/025 next stage) — Exclude the glob:// directory stream wrapper without dirent.h

Date: 2026-09-08

Status: ready for user/reviewer inspection. `main/streams/glob_wrapper.c` is
excluded and the real build advances past it, then stops at a different,
already-known, out-of-scope cause. PHP library linking, Pico firmware
linking, and device execution all remain unverified.

**Correction (Stage 028, see `reviews/027-codex-review-glob-wrapper-exclusion.md`
and `reviews/028-correct-glob-wrapper-windows-guard.md`):** the first version
of `patches/012-exclude-glob-wrapper.patch` guarded
`ext/standard/basic_functions.c`'s registration and
`main/streams/php_stream_glob_wrapper.h`'s declarations with a bare `#ifdef
HAVE_DIRENT_H`, which would also have hidden the wrapper on Windows — a
supported upstream platform that compiles `glob_wrapper.c` unconditionally
via `win32/build/config.w32` and never sets `HAVE_DIRENT_H`. This document
has been updated in place to describe the corrected, accepted three-way
boundary (Windows / Unix-with-dirent / no-dirent-non-Windows); see the
"Chosen change" section below for the corrected guards.

## Result

Added `patches/012-exclude-glob-wrapper.patch`. With all twelve accepted
patches applied:

- `main/streams/glob_wrapper.lo` is **absent** from the generated Makefile;
  the other nine `main/streams` objects (`cast.lo`, `filter.lo`, `memory.lo`,
  `mmap.lo`, `plain_wrapper.lo`, `streams.lo`, `transports.lo`,
  `userspace.lo`, `xp_socket.lo`) remain.
- `ext/standard/basic_functions.lo` and `main/streams/plain_wrapper.lo`
  compile cleanly with no reference to the excluded wrapper.
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances **past** `main/streams/glob_wrapper.c` — before
  stopping at `main/streams/userspace.c`'s `DT_UNKNOWN` usage, a different,
  already-known, out-of-scope cause (one of the causes tracked since
  `reviews/007`'s original survey and restated in Stage 024's remaining
  list).

## Starting point

`reviews/025-codex-review-ini-scan-guard.md` accepted the Stage 024 INI
scan-directory guard and directed this stage: read every reference to
`php_glob_stream_wrapper`, `php_glob_stream_ops`, the three
`php_glob_stream_get_*` helpers, and `STREAM_USE_GLOB_DIR_OPEN`; compile
and register the `glob://` wrapper only when directory support exists;
remove the no-dirent plain-wrapper delegation; and prefer excluding the
complete unusable implementation over defining `DT_UNKNOWN` to an
arbitrary value.

## Investigation before patching

Grepped every reference to `php_glob_stream_wrapper`, `php_glob_stream_ops`,
`php_glob_stream_get_path`/`get_pattern`/`get_count`, and
`STREAM_USE_GLOB_DIR_OPEN` across the whole prepared tree. Four reference
points found, not just the wrapper's own definition and header:

1. `ext/standard/basic_functions.c` registers `"glob"` unconditionally in
   `PHP_MINIT_FUNCTION(basic)`.
2. `main/streams/plain_wrapper.c` has **two** `php_plain_files_dir_opener()`
   definitions, selected by `#if defined(ZEND_WIN32) ||
   defined(HAVE_DIRENT_H)` / `#else`. Both delegate
   `STREAM_USE_GLOB_DIR_OPEN` to the glob wrapper. Only the `#else` arm
   (no dirent, not Windows) is the one actually compiled on this target —
   confirmed by reading the guarding `#if` directly rather than assuming
   from the function name alone.
3. `ext/spl/spl_directory.c` also references `php_glob_stream_ops` and two
   of the helper functions (used by `DirectoryIterator`'s
   `php_stream_is()` check and `SplFileInfo`'s glob-count support) — but
   this whole file is already excluded from the build by
   `patches/010-exclude-spl-directory.patch` (confirmed via
   `reviews/022`), so it needed no separate change here.
4. `main/streams/php_stream_glob_wrapper.h` declares everything; no other
   header re-declares or forwards these symbols.

No fifth reference point was found (unlike Stage 022's SPL investigation,
which found a macro-expanded third reference point beyond the two expected
ones) — a plain grep was sufficient here since none of these identifiers
are constructed via token-pasting.

## Root cause

Confirmed unchanged from the failure recorded in Stage 024:
`main/streams/glob_wrapper.c`'s `php_glob_stream_read()` builds
`php_stream_dirent` records and assigns `ent->d_type = DT_UNKNOWN`
unconditionally. `DT_UNKNOWN` is one of the `DT_*` directory-entry-type
constants normally declared by `dirent.h`, which this target does not have
(`HAVE_DIRENT_H` unset, confirmed absent from the toolchain since
`reviews/001`). This is a directory-enumeration feature with the same
underlying gap as the SPL filesystem classes (Stage 022) and the INI
scan-directory feature (Stage 024): no directory listing is possible on
this target without a filesystem, which does not exist yet.

## Chosen change

`patches/012-exclude-glob-wrapper.patch`, four files:

- **`configure.ac`**: builds the `main/streams` `PHP_ADD_SOURCES` list in a
  shell variable (`main_streams_sources`) and only appends
  `glob_wrapper.c` when `$ac_cv_header_dirent_h = yes` — the exact same
  cache-variable pattern `patches/010` already established for
  `ext/spl/config.m4`. Confirmed available in time: the main
  `AC_CHECK_HEADERS([dirent.h ...])` call is at line ~374,
  `PHP_ADD_SOURCES([main/streams], ...)` at line ~1693, in the same file
  and well after.
- **`ext/standard/basic_functions.c`**: guards the `"glob"` wrapper
  registration line with `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)`
  — this file's own established convention is `PHP_WIN32` (used
  unconditionally throughout the file, never `ZEND_WIN32`), so the guard
  follows it rather than introducing a different macro. This keeps
  registration on Windows, which retains the wrapper via its own dirent
  compatibility layer without ever setting `HAVE_DIRENT_H`.
- **`main/streams/plain_wrapper.c`**: removes the
  `STREAM_USE_GLOB_DIR_OPEN` delegation from the no-dirent, non-Windows
  `php_plain_files_dir_opener()` (the `#else` arm of `#if
  defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`), which now
  unconditionally returns `NULL` — the same result it already gave for
  every other open request on this target. The has-dirent-or-Windows
  opener earlier in the same file, and the boundary condition itself, are
  both untouched.
- **`main/streams/php_stream_glob_wrapper.h`**: wraps every declaration
  (`php_glob_stream_wrapper`, `php_glob_stream_ops`, and the three
  `php_glob_stream_get_*` prototypes/macros) in
  `#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)` — mirroring
  `plain_wrapper.c`'s own boundary for the directory opener that
  references these exact declarations, rather than inventing a new target
  macro. A future accidental reference on the no-dirent, non-Windows
  target now fails at compile time with a clear "undeclared" error;
  Windows and has-dirent Unix both retain the declarations unchanged.

This gives a three-way boundary, verified from the patched source: Windows
(`PHP_WIN32`/`ZEND_WIN32` defined, `HAVE_DIRENT_H` unset) retains
declarations, registration, and the compiled source object via
`win32/build/config.w32`; Unix with `dirent.h` (`HAVE_DIRENT_H` set)
retains all three via the autoconf path; the no-dirent, non-Windows
bare-metal target (neither macro set) gets none of the three.

No `DT_*` fallback constants, no fake `struct dirent`, and no fake
directory API were introduced — `main/streams/glob_wrapper.c` itself is
untouched and simply never compiled on this target.

## Disabled functionality / shim semantics

The `glob://` stream wrapper (`glob("pattern")`'s underlying directory
scan via `php_stream_opendir()`/`STREAM_USE_GLOB_DIR_OPEN`, and any
userland `fopen("glob://...")`) is not registered on this target — `"glob"`
never appears in the registered URL-wrapper list, matching accurate
reporting rather than a wrapper that pretends to open directories.
`php_plain_files_dir_opener()` already returned `NULL` for every real
directory-open attempt on this target (no `dirent.h` means `VCWD_OPENDIR`
itself is unavailable, per `patches/003`/`005`); it now also returns `NULL`
for the `STREAM_USE_GLOB_DIR_OPEN` case instead of reaching a wrapper that
no longer exists. All other stream wrappers (`php://`, `file://` for
regular file I/O, `data://`, `http://`, `ftp://`) are unaffected.

## Patch dependencies

None new. Complementary to `patches/003`, `005`, and `010` (all guard
different directory-enumeration surfaces behind the same `HAVE_DIRENT_H`
macro); independent of `patches/001`, `002`, `004`, `006`–`009`, `011`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `grep -o 'main/streams/[a-zA-Z0-9_]*\.lo' Makefile \| sort -u` | includes `glob_wrapper.lo` (10 objects) | `glob_wrapper.lo` absent (9 objects) |
| `make main/streams/plain_wrapper.lo` | not previously attempted after removing the delegation | exit 0 (two pre-existing, unrelated warnings — see below) |
| `make ext/standard/basic_functions.lo` | not previously attempted after guarding registration | exit 0, no warnings |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 11 patches applied | 12 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | — | exit 0, confirmed on the exact 12-patch tree used for the final build attempt |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `main/streams/glob_wrapper.c`'s `DT_UNKNOWN` | exit 1, now stops later, at `main/streams/userspace.c`'s `DT_UNKNOWN` usage (a different, already-known, out-of-scope cause) |

`git -C php-src status --porcelain` is empty before and after (checked
against the top-level `php-src` submodule, not the ephemeral
`build/php-src` working copy).

`main/streams/plain_wrapper.c` shows two pre-existing warnings unrelated to
this change (`flock_compat.h`'s `LOCK_SH`/`LOCK_EX`/`LOCK_NB`/`LOCK_UN`
macro redefinition against newlib's `sys/_default_fcntl.h`, and an implicit
declaration of `VCWD_UTIME` in the unrelated `php_plain_files_metadata()`
function) — not introduced by this patch and not touched, out of scope.

## Remaining failure

```
/work/build/php-src/main/streams/userspace.c: In function 'php_userstreamop_readdir':
/work/build/php-src/main/streams/userspace.c:1354:31: error: 'DT_UNKNOWN' undeclared (first use in this function); did you mean 'ZEND_STR_UNKNOWN'?
 1354 |                 ent->d_type = DT_UNKNOWN;
      |                               ^~~~~~~~~~
make: *** [Makefile:1589: main/streams/userspace.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

This is one of the already-known, independently reachable causes tracked
since `reviews/007`'s full-tree survey and restated in Stage 024's
remaining list (`main/streams/userspace.c` — `DT_UNKNOWN`, the userland
stream-wrapper directory-read callback; `main/streams/xp_socket.c` —
sockets; `Zend/zend_alloc.c`/`Zend/zend_fibers.c` — `sys/mman.h`). Not
fixed here, per this stage's explicit scope limit
(`main/streams/userspace.c` was on `reviews/025`'s own do-not-modify list).

## Scope limits observed

Per `reviews/025`'s explicit prohibitions: no fallback `DT_*` definitions
were added; no fake `struct dirent` or directory API was introduced; no
filesystem, VFS, flash storage, SD storage, or external memory was
implemented; `main/streams/userspace.c`, `main/streams/xp_socket.c`,
`Zend/zend_alloc.c`, and `Zend/zend_fibers.c` were not modified; the
pre-existing `int32_t`/`uint32_t` warnings were not addressed.

## Upgrade risk

Low. `HAVE_DIRENT_H` and `$ac_cv_header_dirent_h` are the same standard
autoconf artifacts already relied on by `patches/003`, `005`, and `010` —
no new assumption about macro availability or evaluation order was
introduced. The two `php_plain_files_dir_opener()` definitions in
`plain_wrapper.c` are selected by a stable, upstream-authored `#if
defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)` / `#else` pair; if a future
PHP version restructures this into a single definition or changes the
guard condition, this patch will fail to apply cleanly (visible
immediately) rather than silently patching the wrong branch. The
`ext/standard/basic_functions.c` and `main/streams/php_stream_glob_wrapper.h`
guards now depend on `PHP_WIN32`/`ZEND_WIN32` staying defined together on
Windows builds (the same assumption upstream's own `plain_wrapper.c`
boundary already makes) — this was the specific gap `reviews/027` caught in
the first version of this patch, which used a bare `HAVE_DIRENT_H` and
would have silently dropped the wrapper on Windows.

## Next stage

`main/streams/userspace.c`'s `DT_UNKNOWN` usage (the userland stream
wrapper's `readdir` callback, used by PHP-implemented `stream_wrapper`
classes) is the next known, independent, reachable cause on the real
firmware build path. `main/streams/xp_socket.c` (sockets) and
`Zend/zend_alloc.c`/`Zend/zend_fibers.c` (`sys/mman.h`) remain open and
unattempted from this real path.
