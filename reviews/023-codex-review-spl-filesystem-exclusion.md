# Stage 023 — Codex review of SPL filesystem-class exclusion

Date: 2026-09-08

Reviewed commit: `8fa345f Tenth porting patch: exclude spl_directory.c's filesystem classes`

## Verdict

Accepted. Keep commit `8fa345f`.

The patch removes only the filesystem-dependent SPL class family when `dirent.h` is unavailable. It preserves the other SPL components, keeps introspection accurate, introduces no fake directory behavior, and advances the official build to the next independently known cause.

Proceed to the INI scan-directory dependency as one isolated stage.

## Independent verification

The official preparation pipeline was rerun and all ten patches applied cleanly.

The generated Makefile contains these SPL objects:

```text
ext/spl/php_spl.lo
ext/spl/spl_array.lo
ext/spl/spl_dllist.lo
ext/spl/spl_exceptions.lo
ext/spl/spl_fixedarray.lo
ext/spl/spl_functions.lo
ext/spl/spl_heap.lo
ext/spl/spl_iterators.lo
ext/spl/spl_observer.lo
```

`ext/spl/spl_directory.lo` is absent.

`ext/spl/php_spl.lo` compiles successfully. No unresolved filesystem-class entry remains in that translation unit.

The official command was also rerun:

```sh
docker compose run --rm builder ./scripts/build.sh php
```

It advances past SPL and stops at:

```text
main/php_ini.c:661: error: invalid use of undefined type 'struct dirent'
main/php_ini.c:669: error: invalid use of undefined type 'struct dirent'
main/php_ini.c:671: error: invalid use of undefined type 'struct dirent'
PHP objects compiled: partial. PHP library linked: no.
```

This matches `reviews/022-exclude-spl-directory.md`.

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Patch review

The `ext/spl/config.m4` change uses the existing dirent header capability result to construct the source list. The `php_spl.c` guards use the corresponding generated `HAVE_DIRENT_H` definition.

The additional `SPL_ADD_DIR_CLASS` wrapper is necessary: `spl_classes()` creates several class-entry references through token-pasting, which a literal symbol search does not reveal. Excluding those seven entries keeps `spl_classes()` consistent with the classes actually registered.

The following filesystem classes are deliberately absent on this target:

- `SplFileInfo`
- `DirectoryIterator`
- `FilesystemIterator`
- `RecursiveDirectoryIterator`
- `GlobIterator`
- `SplFileObject`
- `SplTempFileObject`

No `DT_*` values, `struct dirent`, filesystem entries, or successful operations were fabricated.

## Next isolated stage: disable only INI directory scanning without dirent

The next failure is in the optional scan-directory portion of `php_init_config()`.

Source inspection confirms that the failing block:

- obtains `PHP_INI_SCAN_DIR` or `PHP_CONFIG_FILE_SCAN_DIR`;
- calls `php_scandir()`;
- dereferences `struct dirent::d_name`;
- parses every `.ini` file found in those directories;
- records the paths in `php_ini_scanned_files`.

The default generated `PHP_CONFIG_FILE_SCAN_DIR` is an empty string. The target has no environment and no directory API, so this feature cannot operate.

Other configuration paths in the same function must remain available:

- a SAPI-provided explicit INI path;
- the ordinary single `php.ini` search/open path;
- parsing `sapi_module.ini_entries`, which can provide built-in configuration without a filesystem.

Do not disable all of `php_init_config()`.

## Required work

1. Read the complete initialization and shutdown use of:
   - `php_ini_scanned_path`;
   - `php_ini_scanned_files`;
   - `php_ini_opened_path`;
   - `sapi_module.ini_entries`.
2. Add a compile-time capability guard so the INI directory-scanning block is compiled only when `HAVE_DIRENT_H` is defined.
3. In the no-dirent branch, leave scan-directory state accurately empty/null. Do not report a scan as successful and do not fabricate filenames.
4. Preserve:
   - configuration hash initialization;
   - an explicitly selected single INI file path;
   - normal single `php.ini` lookup behavior;
   - `sapi_module.ini_entries` parsing;
   - shutdown cleanup.
5. Keep php-src clean and record the permanent change as one focused new patch with cause, behavior, disabled functionality, and dependencies documented.
6. Regenerate through the official `prepare-php` path and verify all patches apply.
7. Compile `main/php_ini.lo` directly and confirm it succeeds without an incomplete `struct dirent` dereference.
8. Run the official `scripts/build.sh php` path.
9. Record the next first compile/link failure without fixing it in this stage.
10. Update `PORTING.md`, create a new review, commit one verified stage, and stop.

## Acceptance

The stage is complete when:

- the patch applies cleanly from pinned PHP 8.5;
- `main/php_ini.lo` compiles with no dirent error;
- INI directory scanning is unavailable when `HAVE_DIRENT_H` is absent;
- scan state remains empty rather than claiming files were read;
- single-file and built-in-string INI paths remain compiled;
- the official build advances to the next real result;
- no unrelated failure is fixed;
- PHP library, firmware, runtime, and device states are reported accurately;
- the repository is clean after one commit.

## Scope limits

Do not remove `main/php_ini.c` from the build.

Do not disable all PHP configuration parsing.

Do not add a fake `struct dirent`, fake directory entries, or fallback `DT_*` constants.

Do not modify `main/streams/glob_wrapper.c`, `main/streams/userspace.c`, `main/streams/xp_socket.c`, `Zend/zend_alloc.c`, or `Zend/zend_fibers.c`.

Do not address the existing `int32_t`/`uint32_t` format and pointer-type warnings in this stage. Keep them tracked for the dedicated ABI review before runtime execution.

Do not add filesystem support or flash hardware.

A later compile or link failure is an acceptable result when it is the first real failure after `main/php_ini.c` compiles and is recorded without concealment.
