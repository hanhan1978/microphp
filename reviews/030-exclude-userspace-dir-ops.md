# Stage 030 (reviews/029 next stage) — Disable user-stream directory callbacks without dirent.h

Date: 2026-09-09

Status: ready for user/reviewer inspection. `main/streams/userspace.c`'s
directory-facing callbacks are excluded, ordinary user-defined stream
support is fully preserved, and the real build advances past this file,
then stops at a different, already-known, out-of-scope cause. PHP library
linking, Pico firmware linking, and device execution all remain
unverified.

## Result

Added `patches/013-exclude-userspace-dir-ops.patch`. With all thirteen
accepted patches applied:

- `main/streams/userspace.lo` and `ext/standard/basic_functions.lo`
  compile cleanly (the only warnings present are the same pre-existing,
  unrelated `flock_compat.h` macro-redefinition warnings already
  documented in Stage 026, not introduced here).
- `stream_wrapper_register()`, `stream_wrapper_unregister()`,
  `stream_wrapper_restore()`, `PHP_MINIT_FUNCTION(user_streams)`, and every
  non-directory user-stream callback (`stream_open`/`read`/`write`/`seek`/
  `close`/`stat`/`unlink`/`rename`/`mkdir`/`rmdir`/`metadata`) remain fully
  compiled and registered, unchanged from upstream.
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances **past** `main/streams/userspace.c` — before stopping
  at `main/streams/xp_socket.c`'s `MSG_OOB`/`SOCK_DGRAM`/`SOCK_STREAM`
  undeclared errors, a different, already-known, out-of-scope cause
  (sockets, tracked since `reviews/007`'s original survey and restated in
  Stage 026's remaining list).

## Starting point

`reviews/029-codex-review-glob-windows-correction.md` accepted the Stage
028 Windows-guard correction and directed this stage: exclude only the
directory-facing portion of `main/streams/userspace.c` (`user_wrapper_opendir()`,
`php_userstreamop_readdir()`, `php_userstreamop_closedir()`,
`php_userstreamop_rewinddir()`, `php_stream_userspace_dir_ops`, and the
`dir_opener` slot in `user_stream_wops`) when `dirent.h` is unavailable,
using the same three-way capability boundary (Windows / Unix-with-dirent /
no-dirent-non-Windows) established by the corrected glob-wrapper patch —
while preserving all ordinary user-defined stream functionality and the
`stream_wrapper_register`/`unregister`/`restore` functions, and without
excluding `userspace.c` as a whole.

## Investigation before patching

Grepped every reference to `user_wrapper_opendir`,
`php_userstreamop_readdir`, `php_userstreamop_closedir`,
`php_userstreamop_rewinddir`, `php_stream_userspace_dir_ops`, and
`PHP_STREAM_IS_USERSPACE_DIR` across the whole prepared tree. All six are
self-contained to `main/streams/userspace.c` and
`main/streams/php_stream_userspace.h` — zero references anywhere else,
unlike the glob wrapper (which `ext/spl/spl_directory.c` also referenced,
already moot since that file is excluded by `patches/010`).

Identified the existing Windows-macro convention in both files, per the
review's explicit instruction:

- `main/streams/userspace.c` uses `PHP_WIN32` exactly once (selecting
  `<sys/utime.h>` vs `<utime.h>` for `HAVE_UTIME`), never `ZEND_WIN32`.
- `main/streams/php_stream_userspace.h` has no Windows-macro reference of
  its own and no consumer outside `userspace.c` itself (confirmed by the
  same grep above).

Because this header's only in-tree consumer is `userspace.c`, its guard
follows `userspace.c`'s own `PHP_WIN32` convention directly, rather than
reaching for `ZEND_WIN32` the way `main/streams/php_stream_glob_wrapper.h`
did in Stage 028 — that header's guard mirrored `main/streams/plain_wrapper.c`'s
`ZEND_WIN32`-based boundary because `plain_wrapper.c` was the file
actually referencing those declarations. Here, the referencing file
(`userspace.c`) uses `PHP_WIN32`, so both files in this patch use
`PHP_WIN32`.

Confirmed via reading `main/streams/streams.c:2199`
(`php_stream_opendir()`) that a `NULL` `dir_opener` slot already routes
through an existing, correct "not implemented" error path
(`php_stream_wrapper_log_error(wrapper, options, "not implemented")`) —
the same mechanism any other wrapper with no directory support already
uses, confirming that setting `user_stream_wops.dir_opener = NULL` produces
accurate, honest failure rather than requiring any new error-handling code.

## Root cause

`main/streams/userspace.c`'s `php_userstreamop_readdir()` builds a
`php_stream_dirent` record and assigns `ent->d_type = DT_UNKNOWN`
unconditionally — the same `DT_UNKNOWN` gap already excluded from
`main/streams/glob_wrapper.c` (`patches/012`) and the SPL/INI
directory-scan features (`patches/010`, `011`), all ultimately because this
target has no `dirent.h` (`HAVE_DIRENT_H` unset, confirmed absent from the
toolchain since `reviews/001`). Unlike those prior cases, this feature
lives inside a file (`userspace.c`) that also implements substantial
non-directory functionality (user-defined stream wrappers) that has
nothing to do with directory enumeration and must remain available —
hence excluding only the directory-facing slice rather than the whole
file or extension.

## Chosen change

`patches/013-exclude-userspace-dir-ops.patch`, two files, both guarded
with `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)`:

- **`main/streams/userspace.c`**:
  - `user_wrapper_opendir()`'s forward declaration and its full
    definition are compiled only under the guard.
  - `user_stream_wops`'s `dir_opener` slot uses `user_wrapper_opendir`
    under the guard, and `NULL` otherwise.
  - `php_userstreamop_readdir()`, `php_userstreamop_closedir()`,
    `php_userstreamop_rewinddir()`, and the `php_stream_userspace_dir_ops`
    ops table that groups them are compiled only under the guard.
  - Everything else — `stream_wrapper_register()`/`unregister()`/
    `restore()`, `PHP_MINIT_FUNCTION(user_streams)`,
    `php_stream_userspace_ops` (the regular stream ops:
    write/read/close/flush/seek/cast/stat/set_option), and every
    non-directory callback — is untouched.
- **`main/streams/php_stream_userspace.h`**: the
  `php_stream_userspace_dir_ops` extern declaration and the
  `PHP_STREAM_IS_USERSPACE_DIR` macro are guarded the same way;
  `php_stream_userspace_ops` and `PHP_STREAM_IS_USERSPACE` (the regular
  stream ops) are untouched.

No `DT_UNKNOWN` fallback value, fake `struct dirent`, or fake directory
success was introduced. `main/streams/userspace.c` was not excluded from
the build and ordinary user-defined streams were not disabled.

## Disabled functionality / shim semantics

On the no-dirent, non-Windows target, a user-defined stream wrapper's
directory-open method (`ClassName::dir_opendir()`) is never invoked —
`opendir("myproto://...")` (and any core code that calls
`php_stream_opendir()` against a user-registered wrapper) fails through
the existing, accurate `"not implemented"` error path, exactly as it would
for any other wrapper with no directory support. This is honest reporting,
not a fabricated empty-but-successful directory listing. Every other
user-stream method (`stream_open`, `stream_read`, `stream_write`,
`stream_seek`, `stream_close`, `stream_flush`, `stream_cast`, `stream_stat`,
`url_stat`, `unlink`, `rename`, `mkdir`, `rmdir`, `stream_metadata`) and
`stream_wrapper_register()`/`unregister()`/`restore()` are fully
functional and unaffected — user-defined stream wrappers remain a
first-class, working feature on this target for anything that is not
directory enumeration.

## Patch dependencies

None new. Complementary to `patches/003`, `005`, `010`, and `012` (all
guard different directory-enumeration surfaces behind the same
`HAVE_DIRENT_H`-based capability check); independent of `patches/001`,
`002`, `004`, `006`–`009`, `011`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `make main/streams/userspace.lo` | fails: `'DT_UNKNOWN' undeclared` at line 1354 | exit 0 (two pre-existing, unrelated `flock_compat.h` warnings — see Stage 026) |
| `make ext/standard/basic_functions.lo` | exit 0 (unaffected by this stage; re-verified for regression) | exit 0, no new warnings |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 12 patches applied | 13 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | — | exit 0, confirmed on the exact 13-patch tree used for the final build attempt |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `main/streams/userspace.c:1354`'s `DT_UNKNOWN` | exit 1, now stops later, at `main/streams/xp_socket.c`'s `MSG_OOB`/`SOCK_DGRAM`/`SOCK_STREAM` undeclared errors (a different, already-known, out-of-scope cause) |
| `git diff --check` on the new patch and doc changes | — | 0 warnings, exit 0 |

`git -C php-src status --porcelain` is empty before and after (checked
against the top-level `php-src` submodule, not the ephemeral
`build/php-src` working copy).

## Remaining failure

```
/work/build/php-src/main/streams/xp_socket.c: In function 'php_sockop_set_option':
/work/build/php-src/main/streams/xp_socket.c:438:58: error: 'MSG_OOB' undeclared (first use in this function)
/work/build/php-src/main/streams/xp_socket.c: In function 'php_tcp_sockop_bind':
/work/build/php-src/main/streams/xp_socket.c:732:69: error: 'SOCK_DGRAM' undeclared (first use in this function); did you mean 'SOCK_ERR'?
/work/build/php-src/main/streams/xp_socket.c:732:82: error: 'SOCK_STREAM' undeclared (first use in this function)
/work/build/php-src/main/streams/xp_socket.c: In function 'php_tcp_sockop_connect':
/work/build/php-src/main/streams/xp_socket.c:826:69: error: 'SOCK_DGRAM' undeclared (first use in this function); did you mean 'SOCK_ERR'?
/work/build/php-src/main/streams/xp_socket.c:826:82: error: 'SOCK_STREAM' undeclared (first use in this function)
make: *** [Makefile:1592: main/streams/xp_socket.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

This is the already-known, independently reachable sockets cause tracked
since `reviews/007`'s full-tree survey and restated in Stage 026's
remaining list (`main/streams/xp_socket.c` needs a BSD sockets API this
target does not have — no `sys/socket.h`, hence no `MSG_OOB`, `SOCK_DGRAM`,
or `SOCK_STREAM`). Not fixed here, per this stage's explicit scope limit
(`main/streams/xp_socket.c` was on `reviews/029`'s own do-not-modify
list). Several implicit-function-declaration warnings for `send`/`recv`/
`sendto`/`recvfrom`/`listen` also appear in this same file, ahead of the
first hard error — consistent with a BSD-sockets-shaped gap, not a new or
different cause.

## Scope limits observed

Per `reviews/029`'s explicit prohibitions: `userspace.c` was not removed
from the build and ordinary user-defined streams were not disabled;
`main/streams/xp_socket.c`, `Zend/zend_alloc.c`, and `Zend/zend_fibers.c`
were not modified; the pre-existing `VCWD_UTIME`, lock-macro, integer
format, and pointer-type warnings were not addressed; no filesystem, VFS,
flash storage, SD storage, or external memory was implemented; no fake
`DT_UNKNOWN` value or fabricated directory success was introduced.

## Upgrade risk

Low. `PHP_WIN32` and `HAVE_DIRENT_H` are the same standard artifacts
already relied on by `patches/003`, `005`, `010`, and the corrected
`patches/012`. The `user_stream_wops` struct's field order and the
`php_stream_userspace_dir_ops`/`php_stream_userspace_ops` split are
stable, upstream-authored structures; if a future PHP version restructures
`user_stream_wops`'s initializer list or renames these functions, this
patch will fail to apply cleanly (visible immediately) rather than
silently guarding the wrong slot.

## Next stage

`main/streams/xp_socket.c`'s BSD-sockets gap (`MSG_OOB`, `SOCK_DGRAM`,
`SOCK_STREAM` undeclared, plus several implicit-declaration warnings for
`send`/`recv`/`sendto`/`recvfrom`/`listen`) is the next known, independent,
reachable cause on the real firmware build path.
`Zend/zend_alloc.c`/`Zend/zend_fibers.c` (`sys/mman.h`) remain open and
unattempted from this real path.
