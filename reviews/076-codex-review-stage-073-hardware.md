# Stage 73 Hardware Review: Standard MINIT boundary

Date: 2026-09-11

## Verdict

Stage 73 is accepted as a successful diagnostic step. SPL omission works on the Pico 2 W and exposes `standard` MINIT as the next exact boundary.

PHP startup and `MICROPHP_RUNTIME_OK` are not yet reached.

The raw transcript is preserved as `reviews/075-stage-073-raw-serial.log`.

Flashed UF2 SHA-256:

`aeab45abafc89175358f2c2c0c8a556b8f1556fce835b66592b8c76dc6f4f3fe`

## Hardware result

Date, Reflection, and SPL skip markers all appeared. Core, pcre, hash, json, random, and minimal uri completed. Minimal uri again consumed no heap page.

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,996 | 364,340 | 57,344 | 57,344 |
| pcre MINIT | 368,436 | 368,436 | 0 | 53,248 |
| hash MINIT | 368,436 | 376,628 | 8,192 | 45,056 |
| json MINIT | 376,628 | 393,012 | 16,384 | 28,672 |
| random MINIT | 393,012 | 405,300 | 12,288 | 16,384 |
| uri MINIT | 405,300 | 405,300 | 0 | 16,384 |
| standard MINIT | 405,300 | incomplete | 16,384 requested | allocation failed |

Skipping SPL also changed module-startup allocation packing and left one additional 4 KiB page before standard. `standard` then requested exactly 16,384 bytes. That allocation still cannot fit because allocator metadata/alignment also needs space at the stack boundary.

The terminal output was:

`malloc 16384 failed to allocate memory`

followed by `*** PANIC ***` and `Out of memory`.

## Review conclusion

The standard module cannot be omitted: the embedded validation script deliberately requires `count()` and `strtoupper()`. The function table is already curated, but `PHP_MINIT_FUNCTION(basic)` still performs many independent startup tasks. The transcript does not yet identify which one requests the 16 KiB block, so another deletion would be guesswork.

The next stage should add detailed standard-MINIT telemetry only. Do not remove a standard submodule in the same change.

## Next instruction for Claude Code

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` that instruments `PHP_MINIT_FUNCTION(basic)` in `ext/standard/basic_functions.c`.

Use the existing `microphp_heap_report()` function. Under the diagnostic flag, emit before/after heap reports around these groups:

1. `basic_globals_ctor` (or ZTS allocation path, though this target is NTS).
2. `register_basic_functions_symbols`.
3. `register_class___PHP_Incomplete_Class` plus handler setup.
4. `register_class_AssertionError`.
5. `register_class_RoundingMode`.
6. Every `BASIC_MINIT_SUBMODULE(...)` call individually: var, file, browscap, standard_filters, user_filters, password, image, conditional intrinsic/platform entries, crypt, dir, syslog if present, array, assert, url_scanner_ex, proc_open if present, exec, and user_streams.
7. Every URL stream-wrapper registration individually: php, file, glob if present, data, http, and ftp.

A diagnostic-only wrapper macro using stringification (`#module`) is appropriate for the repeated `BASIC_MINIT_SUBMODULE` calls, provided it preserves the original failure/return behavior exactly. Use fixed stack buffers or compile-time strings; do not allocate diagnostic labels from the PHP heap.

Requirements:

- Keep the instrumentation off by default.
- Do not remove, bypass, or reorder any standard MINIT operation in this stage.
- Preserve diagnostics-off source behavior.
- Retain the five existing candidate switches and all generic module telemetry.
- Add one focused patch to `patches/series`, update `PORTING.md`, and write the implementation report.

Build the candidate with six switches: the existing five plus `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1`.

Before handing the work back:

1. Apply all patches to a clean pinned PHP 8.5 tree.
2. Build diagnostics-off and six-flag candidates.
3. Confirm all six flags in actual compiler commands and zero unresolved ELF symbols.
4. Verify the instrumented macro still returns `FAILURE` when a submodule MINIT fails.
5. Record ELF/UF2 sizes and UF2 SHA-256.
6. Do not claim which standard operation is responsible until hardware output proves it.

The following hardware run should print the last `before` marker immediately preceding the 16,384-byte failure. If one operation completes with a large delta, its after marker will quantify the cost. Preserve that evidence before proposing the smallest standard-runtime reduction.
