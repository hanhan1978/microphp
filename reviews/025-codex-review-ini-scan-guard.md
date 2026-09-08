# Stage 025 — Codex review of INI scan-directory guard

Date: 2026-09-08

Reviewed commit: `9b77f0a Eleventh porting patch: disable INI directory scanning without dirent.h`

## Verdict

Accepted. Keep commit `9b77f0a`.

The patch removes only optional INI directory scanning when `dirent.h` is unavailable. It preserves the ordinary single-file INI path and `sapi_module.ini_entries`, keeps scan state accurately empty, and advances the official build to the next independent filesystem dependency.

Proceed to disabling the glob directory stream wrapper for the no-dirent target as one isolated stage.

## Independent verification

The official preparation pipeline was rerun:

```sh
docker compose run --rm builder ./scripts/build.sh prepare-php
```

All eleven patches applied cleanly.

`main/php_ini.lo` compiles successfully. The official PHP build was then rerun:

```sh
docker compose run --rm builder ./scripts/build.sh php
```

It advances past `main/php_ini.c` and stops at:

```text
main/streams/glob_wrapper.c:139:39: error: 'DT_UNKNOWN' undeclared
make: *** [Makefile:1574: main/streams/glob_wrapper.lo] Error 1
PHP library build failed
```

This matches `reviews/024-disable-ini-scandir.md`.

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Patch review

The guard is placed around the directory-scanning block rather than around all of `php_init_config()`. That is the correct boundary.

In the no-dirent branch:

- `php_ini_scanned_path` is set to `NULL`;
- `php_ini_scanned_files` remains at its existing null initial state;
- no file or scan result is fabricated.

The configuration hash, SAPI override, normal single `php.ini` lookup, `sapi_module.ini_entries`, and shutdown cleanup remain compiled.

There are no blocking review findings.

## Next isolated stage: disable the glob directory stream wrapper without dirent

The next failing source is `main/streams/glob_wrapper.c`. Its read callback produces `php_stream_dirent` records and assigns `DT_UNKNOWN`. This is a directory enumeration feature.

Source inspection found three relevant integration points:

- `ext/standard/basic_functions.c` registers the `glob://` wrapper unconditionally;
- `main/streams/plain_wrapper.c` delegates `STREAM_USE_GLOB_DIR_OPEN` to `php_glob_stream_wrapper`;
- `main/streams/glob_wrapper.c` defines the wrapper, its stream ops, and its exported helper functions.

On this target there is no `dirent.h`, the plain directory opener already returns `NULL`, and filesystem directory enumeration is deliberately unavailable. The correct result is for glob directory streams to be unavailable too.

Do not solve this by defining `DT_UNKNOWN` to an arbitrary value. That would make an unusable directory feature appear compiled and leave the same no-dirent assumption in later callbacks.

## Required work

1. Read every reference to `php_glob_stream_wrapper`, `php_glob_stream_ops`, all three `php_glob_stream_get_*` helpers, and `STREAM_USE_GLOB_DIR_OPEN`.
2. Under the existing generated `HAVE_DIRENT_H` capability, compile/register the `glob://` directory wrapper only when directory support exists, remove the no-dirent plain-wrapper delegation, and ensure no unresolved glob-wrapper symbol remains.
3. Prefer excluding the complete unusable implementation in the no-dirent configuration. Do not leave a wrapper registered that pretends to open directories or returns fabricated entries.
4. Preserve the has-dirent PHP 8.5 behavior.
5. Keep php-src clean and record the permanent change as one focused new patch with cause, behavior, disabled functionality, and dependencies documented.
6. Regenerate through the official `prepare-php` path and verify all patches apply.
7. Confirm `main/streams/glob_wrapper.lo` is either intentionally absent from the no-dirent object list or compiles without the disabled implementation, according to the chosen clean boundary.
8. Compile the directly affected registration and plain-wrapper translation units and confirm there are no unresolved compile-time references.
9. Run the official `scripts/build.sh php` path.
10. Record the next first compile or link failure without fixing it in this stage.
11. Update `PORTING.md`, create a new implementation review, commit one verified stage, and stop.

## Acceptance

The stage is complete when:

- the patch applies cleanly from pinned PHP 8.5;
- no-dirent builds do not register `glob://`;
- `STREAM_USE_GLOB_DIR_OPEN` cannot reach a glob directory opener on this target;
- no fake `DT_UNKNOWN`, fake directory entry, or successful directory operation is introduced;
- has-dirent builds retain the original wrapper behavior;
- the official build advances to the next real result;
- no unrelated failure is fixed;
- PHP library, firmware, runtime, and device states are reported accurately;
- the repository is clean after one commit.

## Scope limits

Do not add fallback `DT_*` definitions in this stage.

Do not add a fake `struct dirent` or directory API.

Do not implement a filesystem, VFS, flash storage, SD storage, or external memory.

Do not address `main/streams/userspace.c`, `main/streams/xp_socket.c`, `Zend/zend_alloc.c`, or `Zend/zend_fibers.c` in this stage.

Do not address the existing ARM `int32_t`/`uint32_t` format and pointer-type warnings in this stage. Keep them tracked for the dedicated ABI review before runtime execution.

A later compile or link failure is acceptable when it is the first real failure after the glob-wrapper boundary is removed and is recorded without concealment.
