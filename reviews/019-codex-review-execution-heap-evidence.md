# Stage 019 — Codex review of execution status and allocator link evidence

Date: 2026-09-08

Reviewed commit: `13583af Fix execution-status reporting and add real heap link evidence (reviews/017)`

## Verdict

Keep commit `13583af`.

The Stage 017 corrections were implemented correctly:

- `zend_eval_string()` now records its return value;
- `zend_catch` records a Zend bailout;
- success, ordinary failure, and bailout produce distinct messages;
- shutdown after a bailout matches the standard PHP embed SAPI macro structure;
- the Stage 0 heap claim was corrected;
- the allocator probe provides real link-time evidence without claiming device execution.

One integration compile-environment issue must be corrected before work begins on `ext/spl/spl_directory.c`.

## Independent verification

The allocator target was configured and built again with the Pico SDK toolchain.

Verified result:

```text
text   31704
data       0
bss     2692
```

The generated ELF defines:

```text
1000262c W _sbrk
10004e70 T _sbrk_r
```

The linker map identifies `_sbrk` as:

```text
CMakeFiles/microphp_allocator_probe.dir/opt/pico-sdk/src/rp2_common/pico_clib_interface/newlib_interface.c.o
```

This confirms which allocator backend is selected at link time. It does not prove allocation success, heap headroom, or stability on a physical board.

The parent repository and php-src worktrees were clean after verification.

## Execution-status correction review

The new evaluation handling is accepted.

`eval_result` starts as `FAILURE`, so a bailout cannot leave a stale success value. The `zend_catch` branch records bailout separately. The later `php_embed_shutdown()` call follows the same outer structure as `PHP_EMBED_END_BLOCK()`, which catches a bailout and then calls shutdown.

Actual initialization, evaluation, bailout handling, shutdown, and output remain unverified because no MicroPHP firmware has linked or run.

## Required correction: match PHP's feature-test compile environment

The direct `main_php.c` object compilation reports implicit declarations for `memrchr()` and `mempcpy()`, reached through PHP/Zend headers.

PHP's configure and normal object compilation use:

```text
-D_GNU_SOURCE
```

The new Pico CMake `microphp` target does not currently define `_GNU_SOURCE`. The generated `php_config.h` says the functions are available, but the consumer translation unit does not expose their declarations from newlib headers.

This is an integration defect rather than an unrelated pre-existing warning. An implicit function declaration can give the compiler the wrong function type and must not be accepted at the PHP/Pico boundary.

## Next isolated stage

Before changing any remaining PHP source, align only the CMake/PHP header compile environment.

Required work:

1. Add `_GNU_SOURCE` to the `microphp` target with a target-scoped CMake definition.
2. Compare the compile command for `platform/pico/main_php.c` with a normal PHP embed translation unit and identify required public compile definitions.
3. Add only definitions required by PHP's public headers and ABI. Do not copy every warning or optimization flag without evidence.
4. Reconfigure the Pico CMake build.
5. Compile `CMakeFiles/microphp.dir/main_php.c.o` directly.
6. Confirm there are no implicit declarations of `memrchr`, `mempcpy`, or other functions.
7. Record the exact command, exit code, and relevant compiler output.
8. Rebuild `microphp_allocator_probe` and confirm the allocator evidence and size have not regressed.
9. Update `PORTING.md`, create a new review record, and commit only this correction.
10. Stop for review.

## Acceptance

The correction stage is complete when:

- `main_php.c.o` compiles with exit 0;
- no implicit-function-declaration warnings remain;
- the added definitions are target-scoped to `microphp`;
- the allocator probe still links;
- no PHP patch is added;
- no DIR, socket, mmap, fiber, or allocator implementation is changed;
- PHP library linking, firmware linking, and device execution are still reported as unverified;
- the repository is clean after one verified commit.

## Scope limits

Do not modify `ext/spl/spl_directory.c` or any other php-src file.

Do not add a general warning suppression such as `-Wno-implicit-function-declaration`.

Do not declare `memrchr()` or `mempcpy()` manually.

Do not add filesystem, socket, mmap, fiber, or execution stubs.

Do not flash hardware.

## Direction after this correction

After the compile-environment correction is reviewed, investigate `ext/spl/spl_directory.c` as one independent cause.

First determine whether SPL directory classes and `spl_directory.c` can be excluded from module registration and the minimal build graph while retaining required PHP 8.5 lexer/parser/Zend behavior. Prefer excluding filesystem-only functionality that Milestone 1 cannot use.

If the source is structurally required, identify the exact code paths that use `d_type`, `DT_DIR`, and `DT_REG`. Implement explicit unsupported behavior only where necessary. Do not fabricate directory entries, file types, or successful filesystem operations.

Do not combine the SPL decision with the compile-environment correction stage.
