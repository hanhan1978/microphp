# Stage 021 — Codex review of the PHP/Pico compile-environment correction

Date: 2026-09-08

Reviewed commit: `8ea250e Match PHP's feature-test compile environment for the microphp target`

## Verdict

Accepted. Keep commit `8ea250e`.

The PHP-facing Pico translation unit now uses the feature-test and Zend header definitions required by the PHP embed build, without copying unrelated warning or optimization flags.

The implementation may proceed to the first reachable SPL directory dependency as a separate stage.

## Independent verification

The Pico CMake build was reconfigured, the existing object was removed, and `main_php.c` was compiled again with a verbose command:

```sh
cmake -S platform/pico -B build/platform -G Ninja \
  -DPICO_BOARD=pico2_w \
  -DPICO_PLATFORM=rp2350-arm-s \
  -DCMAKE_BUILD_TYPE=MinSizeRel
rm -f build/platform/CMakeFiles/microphp.dir/main_php.c.o
ninja -v -C build/platform CMakeFiles/microphp.dir/main_php.c.o
```

Result: exit 0.

The command contains both target-scoped definitions:

```text
-D_GNU_SOURCE
-DZEND_ENABLE_STATIC_TSRMLS_CACHE=1
```

No implicit-function-declaration warning was emitted for `memrchr()`, `mempcpy()`, or any other function.

The allocator probe was rebuilt successfully. Its result remains:

```text
text=31704 data=0 bss=2692
_sbrk -> pico_clib_interface/newlib_interface.c.o
```

No php-src file was modified, and the repository and php-src worktrees were clean after verification.

## Review of the chosen definitions

`_GNU_SOURCE` is required because PHP's configure results and its normal object compilation assume the declarations exposed under that feature-test macro. Adding it only to the `microphp` target fixes the integration mismatch without changing unrelated Pico targets.

`ZEND_ENABLE_STATIC_TSRMLS_CACHE=1` matches the embed SAPI and the static PHP objects. It affects Zend header macro expansion and is therefore appropriate for the translation unit consuming those headers.

The definitions are target-private and do not alter `microphp_platform_probe` or `microphp_allocator_probe`.

PHP library linking, MicroPHP firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Next isolated stage: remove SPL filesystem classes when dirent is unavailable

The next real build attempt reaches:

```text
ext/spl/spl_directory.c: error: 'DT_DIR' undeclared
ext/spl/spl_directory.c: error: 'DT_REG' undeclared
```

Initial dependency inspection found:

- `ext/spl/config.m4` unconditionally includes `spl_directory.c`;
- `ext/spl/php_spl.c` includes `spl_directory.h` and unconditionally calls `PHP_MINIT(spl_directory)`;
- searches of the other SPL C/header files found no direct use of the directory class globals or `spl_filesystem_object`;
- the generated `spl_directory_arginfo.h` belongs to that same source family.

This evidence suggests the filesystem-only SPL classes can be excluded as one unit when `dirent.h` is unavailable, while retaining the non-filesystem SPL facilities. Confirm this with the build before accepting the approach.

## Required work

1. Read the complete SPL source-registration and MINIT paths before editing.
2. Confirm that removing `spl_directory.c` does not leave unresolved references from other SPL sources.
3. Implement a target-capability condition based on the existing `HAVE_DIRENT_H` result:
   - include `spl_directory.c` only when directory support exists;
   - include `spl_directory.h` and call `PHP_MINIT(spl_directory)` only under the same capability;
   - keep all non-filesystem SPL components enabled.
4. Keep php-src as a clean pinned submodule. Store the permanent change as one focused new `patches/*.patch` entry with purpose, error, behavior, and dependencies documented.
5. Do not patch only `DT_DIR` and `DT_REG` with fabricated numeric constants.
6. Regenerate with the official `prepare-php` command and verify the patch series applies cleanly.
7. Verify the generated Makefile contains the remaining SPL objects but no `ext/spl/spl_directory.lo`.
8. Verify the generated source/build registration contains no unresolved `PHP_MINIT(spl_directory)` reference when `HAVE_DIRENT_H` is absent.
9. Run the official path:

   ```sh
   docker compose run --rm builder ./scripts/build.sh php
   ```

10. Record whether `libphp.a` is produced or the exact next first failure. A later failure is not part of this stage.
11. Record the disabled user-visible classes explicitly, including at least `SplFileInfo`, `DirectoryIterator`, `FilesystemIterator`, `RecursiveDirectoryIterator`, `GlobIterator`, `SplFileObject`, and `SplTempFileObject`.
12. Update `PORTING.md`, create a new review, commit the single verified stage, and stop.

## Acceptance

The stage is complete when:

- the patch applies cleanly from the pinned PHP 8.5 source;
- `spl_directory.lo` is absent only when `HAVE_DIRENT_H` is unavailable;
- non-filesystem SPL sources remain present;
- no directory/filesystem SPL classes are registered in that configuration;
- no fake directory entries, file types, or success values are introduced;
- the official PHP build advances beyond `spl_directory.c`;
- the next real result is recorded without fixing it;
- no unrelated DIR, stream, socket, mmap, fiber, allocator, or Pico integration change is included;
- the repository is clean after one commit.

## Scope limits

Do not modify `main/php_ini.c`, `main/streams/glob_wrapper.c`, `main/streams/userspace.c`, or `main/streams/xp_socket.c`.

Do not modify `Zend/zend_alloc.c` or `Zend/zend_fibers.c`.

Do not add fallback `DT_*` constants or a fake `struct dirent`.

Do not remove the whole SPL extension when only its filesystem class family needs exclusion.

Do not add filesystem support in this stage.

Do not flash hardware.

A link failure or the next compile failure is an acceptable result when it is the first failure after the SPL directory family is cleanly excluded and is documented accurately.
