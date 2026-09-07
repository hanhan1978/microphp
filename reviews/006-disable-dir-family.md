# Stage 006 (tasks/004) — Disable the DIR/opendir/readdir/closedir family

Date: 2026-09-07

Status: ready for user/reviewer inspection. Four files now compile cleanly.
A fifth, independent, not-yet-resolved compile failure was found in the
process. Full compilation, linking, and execution remain unverified.

## Result

Added `patches/005-disable-dir-family.patch`. With all five accepted patches
applied, `Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`,
`main/php_glob.c`, and `main/php_scandir.c` all compile cleanly (zero
warnings for `zend_virtual_cwd.lo` and `php_scandir.lo`; only pre-existing,
unrelated warnings for the other two — see "Untouched warnings" below).
`ext/standard/dir.c` was checked and compiles unaffected.
`main/php_ini.c` does **not** compile — a new, independent, not-yet-resolved
cause discovered while verifying this patch's callers (see "New failure
found" below). `php-src` remains a clean, pinned submodule.

## Starting point

Per `tasks/004-disable-dir-family.md`, four files were known (from
reviews/004) to reference `DIR`/`opendir`/`readdir`/`closedir`
unconditionally: `Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`,
`main/php_glob.c`, `main/php_scandir.c`. `HAVE_DIRENT_H` is unset on this
target — confirmed both via configure (reviews/001) and directly: newlib's
own `dirent.h` exists as a file but immediately does `#error "<dirent.h> not
supported"` when included, a deliberate poison pill for unsupported
configurations.

## Method

Same empirical method as `patches/004` (reviews/005): apply an include-guard
fix to one file, recompile, read the *actual* resulting error list, fix only
what's flagged, repeat. This again avoided over-scoping — e.g. reading
`Zend/zend_virtual_cwd.c` alone would not have revealed that
`main/php_scandir.h`'s declarations needed a `struct dirent` forward
declaration to keep type-consistent with callers; the actual compiler errors
surfaced this precisely.

## First error / root cause, file by file

1. **`Zend/zend_virtual_cwd.c`**: `virtual_opendir()`'s own implementation
   (lines ~1636-1651) uses `DIR *`. Its declaration in `zend_virtual_cwd.h`
   was already guarded by `patches/003`; the `.c` implementation was
   deliberately left for this stage.
2. **`main/streams/plain_wrapper.c`**: `php_plain_files_dirstream_read`,
   `_close`, `_rewind`, and `php_plain_files_dir_opener` (lines ~1064-1147)
   use `DIR *`/`struct dirent *`/`readdir`/`closedir`/`rewinddir` directly.
3. **`main/php_glob.c`**: includes `<dirent.h>` unconditionally on
   non-Windows (line 97, triggering newlib's poison-pill `#error`). Also
   missing `SSIZE_MAX` (a POSIX `<limits.h>` macro this target's newlib does
   not define — unrelated to dirent, found empirically while fixing the same
   file). `g_opendir` and `glob3` (its only caller) use `DIR`/`struct
   dirent`/`readdir`/`closedir` throughout, including inside the
   `PHP_GLOB_ALTDIRFUNC` caller-supplied-readdir code path — that path's
   function-pointer types (`gl_opendir`/`gl_readdir`/`gl_closedir` in
   `php_glob.h`) are already `void *`-based, but `glob3` still dereferences
   `struct dirent` fields (`dp->d_name`) regardless of which readdir
   implementation supplied `dp`, so there is no way to keep even the
   alt-dir-func path working without a real `struct dirent`.
4. **`main/php_scandir.h`/`.c`**: `<dirent.h>` was already correctly guarded
   by `HAVE_DIRENT_H` in the header. But `php_scandir()`/`php_alphasort()`'s
   declarations use `struct dirent` in their parameter lists with no prior
   declaration of that type anywhere — a C rule then makes each function's
   parameter-list usage create its *own*, distinct, locally-scoped incomplete
   `struct dirent`, so the header's declaration and the `.c` file's
   definition are technically different types, producing "conflicting types
   for 'php_scandir'". The same problem would affect every caller of this
   header, not just `main/php_scandir.c`.

## Chosen change

`patches/005-disable-dir-family.patch`, five files:

- `Zend/zend_virtual_cwd.c`: `virtual_opendir()` guarded behind
  `defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)` (removed entirely when
  false — matching its already-hidden declaration; no stub needed since
  nothing can call an undeclared function).
- `main/streams/plain_wrapper.c`: the whole `/* {{{ plain files
  opendir/readdir implementation */` block guarded the same way.
  `php_plain_files_dir_opener` is kept (referenced unconditionally by
  `php_plain_files_wrapper`'s ops table) with a stub returning `NULL`
  (matching real `opendir()` failure) after still honoring
  `STREAM_USE_GLOB_DIR_OPEN` delegation to the glob wrapper. The
  read/close/rewind callbacks and their `php_stream_ops` struct are omitted
  entirely — nothing ever creates a stream that would need them once the
  opener always returns `NULL`.
- `main/php_glob.c`: `#include <dirent.h>` guarded behind `HAVE_DIRENT_H`;
  `SSIZE_MAX` given a portable fallback (`(ssize_t)(SIZE_MAX / 2)`) when
  undefined; `g_opendir`'s forward declaration and definition guarded behind
  `HAVE_DIRENT_H` (removed when false); `glob3` guarded the same way, with a
  stub that returns `0`, mirroring upstream's own existing "directory could
  not be opened" return value for this exact function.
- `main/php_scandir.h`: added `struct dirent;` (incomplete-type forward
  declaration) in the `#else` of the existing `HAVE_DIRENT_H` guard, so
  `php_scandir()`/`php_alphasort()` have one consistent type between this
  header and any caller.
- `main/php_scandir.c`: `php_alphasort()` guarded behind `HAVE_DIRENT_H`,
  returning `0` (neutral no-op comparison) when unavailable — safe since it
  is only ever invoked by a successful `scandir()`, which cannot happen
  here. `php_scandir()` guarded the same way, returning `-1`, matching its
  own existing "could not open directory" failure return.

## Disabled functionality / shim semantics

Directory listing and pattern-based globbing are disabled wherever they
depend on `DIR`/`struct dirent`: PHP's `virtual_opendir` CWD layer, the
plain-files stream `opendir()`/`readdir()`, PHP's bundled `glob()`, and
`scandir()`/`alphasort()`. Every disabled function fails using its own
real, pre-existing error-return contract (`NULL`, `0`, `-1` as appropriate
per function) — none silently succeed or fabricate directory entries. This
is out of scope until Milestone 3 (filesystem support, PLAN.md).

## Untouched warnings (out of scope for this patch)

- `Zend/zend_virtual_cwd.c`, `main/php_glob.c`: implicit-declaration
  warnings for `lstat`/`readlink` (via the `php_sys_lstat`/`php_sys_readlink`
  macros in `zend_virtual_cwd.h`). Warnings, not errors; compilation
  succeeds. A separate, not-yet-investigated cause.
- `main/streams/plain_wrapper.c`: `LOCK_SH`/`LOCK_EX`/`LOCK_NB`/`LOCK_UN`
  macro redefinition (newlib's `sys/_default_fcntl.h` already defines these;
  `ext/standard/flock_compat.h` redefines them with different values) and an
  implicit declaration of `VCWD_UTIME`. Warnings, not errors.
- `main/php_glob.c`: `match` is now reported unused (its only caller,
  `glob3`, is disabled on this target) — an expected, honest consequence of
  the fix, not a new bug.

## Patch dependencies

Depends on `patches/003-zend-virtual-cwd-optional-dirent.patch` (reuses the
`HAVE_DIRENT_H` guard convention it introduced for the header declaration
this patch's `Zend/zend_virtual_cwd.c` change complements). Independent of
`patches/001`, `002`, `004`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `make Zend/zend_virtual_cwd.lo` | exit 2, "unknown type name 'DIR'" | exit 0 |
| `make main/streams/plain_wrapper.lo` | exit 2, "unknown type name 'DIR'" | exit 0 |
| `make main/php_glob.lo` | exit 2, "#error <dirent.h> not supported" chain | exit 0 |
| `make main/php_scandir.lo` | exit 2, "conflicting types for 'php_scandir'" | exit 0 |
| `make ext/standard/dir.lo` | not attempted before this stage | exit 0 (confirmed unaffected) |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 4 patches applied | 5 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 (unaffected; compile-time fix) |

`git -C php-src status --porcelain` is empty before and after.

## New failure found (not fixed in this stage)

`main/php_ini.c` does not compile once `main/php_scandir.h` changes: its
config-file-scan-directory feature (active only when
`php_ini_scanned_path_len > 0`, i.e. a scan directory is actually configured)
calls `php_scandir()` and then directly dereferences `namelist[i]->d_name` in
three places (matching `.ini` extensions, building each candidate file's
path). This needs the *complete* `struct dirent` type, not just the forward
declaration this patch adds — so it fails with "invalid use of undefined
type 'struct dirent'" regardless of `php_scandir()` always returning `-1`
(dead code at runtime does not change what must compile). This is a new,
independent, not-yet-resolved cause, deliberately left out of this patch:
fixing it means either guarding this specific loop (functionally dead here
anyway, since `php_scandir()` never returns a positive count) or a different
approach; it was not investigated further to keep this patch scoped to the
four files `tasks/004` named. `ext/standard/dir.c`, the other caller of
`main/php_scandir.h`, was checked and does **not** have this problem — it
never dereferences `struct dirent` directly.

## Upgrade risk

Same class of risk as prior patches. `main/php_glob.c`'s `SSIZE_MAX`
fallback is a generic, non-upstream addition (not tied to a specific PHP
version's code); if newlib itself starts providing `SSIZE_MAX` in a future
toolchain image, the `#ifndef` guard already makes this a no-op, so no
action would be needed.

## Next stage

`main/php_ini.c`'s config-file-scan-directory feature is the next known,
independent compile blocker. Beyond that, no other individual object files
have been attempted yet, so a full `make` attempt (or a broader sweep of
remaining files) may surface further, still-unknown causes.
