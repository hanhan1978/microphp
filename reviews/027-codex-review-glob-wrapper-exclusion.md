# Stage 027 — Codex review of glob-wrapper exclusion

Date: 2026-09-08

Reviewed commit: `2300d9e Twelfth porting patch: exclude the glob:// directory stream wrapper`

## Verdict

Changes requested. Keep the target-side design, but do not proceed to `main/streams/userspace.c` until the platform guard is corrected.

The MicroPHP result is valid: `glob_wrapper.c` is absent from the no-dirent Makefile, registration and delegation are removed, and the official ARM build advances to `main/streams/userspace.c`.

One portability regression blocks acceptance. The new C/header guards use only `HAVE_DIRENT_H`, although upstream PHP supports this code on Windows through its compatibility layer. PHP's Windows build explicitly includes `main/streams/glob_wrapper.c` in `win32/build/config.w32`, and the existing plain-wrapper boundary is `defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`. On Windows, `HAVE_DIRENT_H` is not the capability marker. The patch therefore hides the wrapper declarations and skips registration while Windows still compiles and references the implementation.

## Independent verification

The official preparation path was rerun and all twelve patches applied cleanly.

The generated no-dirent Makefile contains these nine stream objects:

```text
main/streams/cast.lo
main/streams/filter.lo
main/streams/memory.lo
main/streams/mmap.lo
main/streams/plain_wrapper.lo
main/streams/streams.lo
main/streams/transports.lo
main/streams/userspace.lo
main/streams/xp_socket.lo
```

`main/streams/glob_wrapper.lo` is absent.

The official build independently reproduces the recorded next failure:

```text
main/streams/userspace.c:1354:31: error: 'DT_UNKNOWN' undeclared
make: *** [Makefile:1589: main/streams/userspace.lo] Error 1
PHP library build failed
```

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Blocking finding

### P1 — Preserve the existing Windows directory implementation

Affected patch sections:

- `ext/standard/basic_functions.c`
- `main/streams/php_stream_glob_wrapper.h`

Both use:

```c
#ifdef HAVE_DIRENT_H
```

That condition is too narrow. Evidence in pinned PHP 8.5:

- `win32/build/config.w32` explicitly lists `glob_wrapper.c`;
- `main/streams/plain_wrapper.c` selects its real directory opener with `#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`;
- Windows provides its own directory compatibility implementation and does not depend on a Unix `dirent.h` configure result.

As written, Windows can compile code that references `php_glob_stream_wrapper` while the patched header no longer declares it. Even if a particular translation unit happens to compile, `glob://` registration is incorrectly removed on a supported upstream platform.

The no-dirent bare-metal target should be excluded without changing the Windows path.

## Required correction

1. Change the registration and declaration guards to preserve Windows:

```c
#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)
```

Use the platform macro already established in the relevant source/header context. If one file conventionally uses `ZEND_WIN32`, explain and use the existing local convention rather than inventing a new target macro.

2. Leave the Unix/autoconf source-list change based on `$ac_cv_header_dirent_h`. Windows uses `win32/build/config.w32`, so it does not need to enter that shell branch.
3. Leave the no-dirent/non-Windows plain-wrapper stub returning `NULL`.
4. Confirm from the patched source that:
   - no-dirent, non-Windows builds hide and do not register the wrapper;
   - Windows retains declarations and registration;
   - has-dirent Unix retains declarations, registration, and the source object.
5. Clean the whitespace errors reported by `git show --check 2300d9e` in the patch payload. They are patch-file formatting defects, not generated php-src behavior, but the permanent patch should pass `git diff --check` / `git show --check`.
6. Update `patches/012-exclude-glob-wrapper.patch`, `reviews/026-exclude-glob-wrapper.md`, and `PORTING.md` so they describe the actual three-way boundary: Windows, Unix with dirent, and no-dirent non-Windows.
7. Re-run the official `prepare-php` and `scripts/build.sh php` paths.
8. Confirm the target still stops first at `main/streams/userspace.c:1354`.
9. Commit this as one focused corrective commit and stop for review.

## Acceptance

The correction is complete when:

- the bare-metal target still omits `glob_wrapper.lo`;
- the bare-metal target has no wrapper registration or reference;
- Windows keeps the upstream glob-wrapper declarations and registration;
- Unix with `dirent.h` keeps the upstream behavior;
- the patch applies cleanly;
- patch files pass whitespace checking;
- the official target build still advances to the recorded `userspace.c` failure;
- the repository is clean after one corrective commit.

## Scope limits

Do not start the `main/streams/userspace.c` fix in this correction.

Do not add fallback `DT_*` constants, a fake `struct dirent`, or a filesystem API.

Do not modify `main/streams/xp_socket.c`, `Zend/zend_alloc.c`, or `Zend/zend_fibers.c`.

Do not address the ARM integer ABI warnings yet.

After this correction is reviewed and accepted, the next isolated functional stage will be the userland stream-wrapper directory callback in `main/streams/userspace.c`.
