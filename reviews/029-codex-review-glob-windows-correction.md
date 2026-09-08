# Stage 029 — Codex review of corrected glob-wrapper exclusion

Date: 2026-09-09

Reviewed commit: `5243992 Correct glob-wrapper exclusion to preserve the Windows build`

## Verdict

Accepted. Keep commit `5243992` and the corrected `patches/012-exclude-glob-wrapper.patch`.

The blocking Windows regression from `reviews/027-codex-review-glob-wrapper-exclusion.md` is resolved. The no-dirent bare-metal target still excludes the unusable glob directory wrapper, while Windows and Unix platforms with directory support retain the upstream declarations and registration.

Proceed to disabling only the directory-facing portion of user-defined stream wrappers when directory support is unavailable.

## Independent verification

`git show --check 5243992` reports no whitespace errors.

The official preparation path was rerun successfully with all twelve patches. The generated no-dirent Makefile still contains nine `main/streams` objects and does not contain `main/streams/glob_wrapper.lo`.

The official build was independently rerun:

```sh
docker compose run --rm builder ./scripts/build.sh php
```

It advances past the excluded glob wrapper and stops at:

```text
main/streams/userspace.c:1354:31: error: 'DT_UNKNOWN' undeclared
make: *** [Makefile:1589: main/streams/userspace.lo] Error 1
PHP library build failed
```

The result matches `reviews/028-correct-glob-wrapper-windows-guard.md`.

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Correction review

The platform boundary is now correct:

- `configure.ac` uses `ac_cv_header_dirent_h` only on its Unix/autoconf path;
- `ext/standard/basic_functions.c` preserves registration for `PHP_WIN32` or `HAVE_DIRENT_H`;
- `main/streams/php_stream_glob_wrapper.h` preserves declarations for `ZEND_WIN32` or `HAVE_DIRENT_H`;
- the no-dirent, non-Windows plain directory opener returns `NULL`;
- Windows continues to compile `glob_wrapper.c` through `win32/build/config.w32`.

No fallback directory constants or fake directory operations were added.

There are no blocking review findings.

## Next isolated stage: remove user-stream directory callbacks without dirent

The next failure is inside `main/streams/userspace.c`, but that file must not be excluded as a whole.

User-defined stream wrappers provide useful non-directory behavior through methods such as `stream_open`, `stream_read`, `stream_write`, `stream_seek`, and `stream_close`. These can operate on application-defined resources without a filesystem and should remain available.

The failing code belongs to a separate directory-facing path:

- `user_wrapper_opendir()`;
- `php_userstreamop_readdir()`;
- `php_userstreamop_closedir()`;
- `php_userstreamop_rewinddir()`;
- `php_stream_userspace_dir_ops`;
- the `dir_opener` slot in `user_stream_wops`.

When `dirent.h` is unavailable on the non-Windows target, the wrapper's `dir_opener` slot should be `NULL` and the directory-only functions/ops should not be compiled. The ordinary user-stream wrapper implementation and its registration API must remain.

## Required work

1. Read every reference to:
   - `user_wrapper_opendir`;
   - `php_userstreamop_readdir`;
   - `php_userstreamop_closedir`;
   - `php_userstreamop_rewinddir`;
   - `php_stream_userspace_dir_ops`;
   - `PHP_STREAM_IS_USERSPACE_DIR`.
2. Identify and document the existing Windows macro convention in `main/streams/userspace.c` and `main/streams/php_stream_userspace.h`.
3. Use the same three-way capability boundary established by the corrected glob patch:
   - Windows: preserve upstream directory-wrapper behavior;
   - Unix with `dirent.h`: preserve upstream behavior;
   - non-Windows without `dirent.h`: set the `user_stream_wops.dir_opener` slot to `NULL` and omit the directory-only implementation/ops declarations.
4. Preserve all regular user-defined stream functionality and the functions:
   - `stream_wrapper_register`;
   - `stream_wrapper_unregister`;
   - `stream_wrapper_restore`.
5. Do not exclude all of `userspace.c` from the source list.
6. Do not define `DT_UNKNOWN` or initialize `d_type` with a fabricated numeric value merely to compile the directory callback.
7. Ensure directory-open attempts through a user-defined wrapper fail through the existing “not implemented” path because `dir_opener` is `NULL`; do not report a successful empty directory.
8. Record the change as one focused new patch, add it to `patches/series`, update `PORTING.md`, and write an implementation review.
9. Run `git diff --check` on the permanent patch and documentation.
10. Re-run the official `prepare-php` path.
11. Compile `main/streams/userspace.lo` and the affected standard registration unit directly.
12. Run the official `scripts/build.sh php` path and record the next first compile or link failure without fixing it.
13. Commit one verified stage and stop for review.

## Acceptance

The stage is complete when:

- regular user-defined stream wrappers remain compiled and registered;
- only their directory-open/read/rewind/close path is unavailable on the no-dirent, non-Windows target;
- the `dir_opener` slot is `NULL` in that configuration;
- Windows and has-dirent Unix retain upstream behavior;
- `main/streams/userspace.lo` compiles without `DT_UNKNOWN`;
- no fake directory constant, entry, or success result is introduced;
- all patches apply cleanly;
- whitespace checks pass;
- the official build advances to the next real result;
- PHP library, firmware, runtime, and device states are reported accurately;
- the repository is clean after one commit.

## Scope limits

Do not remove `userspace.c` or disable ordinary user-defined streams.

Do not modify `main/streams/xp_socket.c`, `Zend/zend_alloc.c`, or `Zend/zend_fibers.c` in this stage.

Do not address the existing `VCWD_UTIME`, lock macro, integer format, or pointer-type warnings yet.

Do not add a filesystem, VFS, flash storage, SD storage, or external memory.

A later compile or link failure is acceptable when it is the first real failure after `main/streams/userspace.c` compiles and is recorded without concealment.
