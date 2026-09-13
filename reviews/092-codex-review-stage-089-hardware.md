# Stage 89 Hardware Review: Module startup completes

Date: 2026-09-13

## Verdict

Stage 89 is accepted. The independently rebuilt firmware was flashed to the Raspberry Pi Pico 2 W. The directory-submodule omission behaved as intended, resolved the `user_streams` boundary, and allowed all module initialization to complete for the first time on hardware.

## Hardware evidence

The complete 136-line transcript is preserved in `reviews/091-stage-089-raw-serial.log`.

- `standard MINIT: skipped dir (diagnostic)` appeared in the expected location.
- The before/skipped/after dir readings remained at 417,704 bytes used with 4,096 bytes of headroom. The 4 KiB consumed by dir MINIT in the preceding hardware run was retained.
- `array`, `assert`, `url_scanner_ex`, and `exec` completed without heap growth.
- `user_streams`, the previous unmatched marker, completed after consuming one 4 KiB heap page.
- All five remaining URL-wrapper registrations completed with zero reported headroom and no additional heap page.
- The `standard` module completed.
- `zend_startup_modules`, `zend_finalize_system_id/module_initialized`, and `zend_post_startup` completed.
- Embed MINIT completed. This is the first hardware evidence that the complete configured module-startup path succeeds.
- The final line is `MicroPHP: embed_init: RINIT (php_request_startup)...`. No request-startup completion, PHP output, allocator diagnostic, or runtime marker followed during the 60-second capture.

The terminal sequence is:

```text
MicroPHP: HEAP[standard MINIT: before user_streams]: ... remaining_to_stack_limit=4096 ...
MicroPHP: HEAP[standard MINIT: after user_streams]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before url_stream_wrapper php]: ... remaining_to_stack_limit=0 ...
...
MicroPHP: HEAP[standard MINIT: after url_stream_wrapper ftp]: ... remaining_to_stack_limit=0 ...
MicroPHP: MINIT: module 'standard' completed.
MicroPHP: HEAP[module MINIT: after standard (completed)]: ... remaining_to_stack_limit=0 ...
MicroPHP: MINIT: zend_startup_modules (extension MINITs) done.
MicroPHP: MINIT: zend_finalize_system_id/module_initialized done.
MicroPHP: MINIT: zend_post_startup done.
MicroPHP: embed_init: MINIT done.
MicroPHP: embed_init: RINIT (php_request_startup)...
```

## Interpretation

The module-startup investigation is complete: the configured PHP 8.5 engine and all retained extension MINITs now finish on the Pico 2 W. The new boundary is somewhere inside `php_request_startup()` with zero reported heap headroom at entry.

The current evidence does not identify which request-startup operation stops. The function begins with `zend_interned_strings_activate()`, then initializes output, the executor, SAPI request state, environment variables, and module RINIT hooks. Removing another feature before localizing this path would be speculative.

The 116-byte increase in reported `used` values compared with Stage 85 follows the 116-byte reduction in ELF BSS: the heap starts earlier while the same page-aligned break is reached. The relevant page headroom and allocation sequence remain consistent.

## Next instruction: fine-grained request-startup telemetry

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` around telemetry only in `php_request_startup()` in `main/main.c`. Do not skip or reorder any request-startup operation.

When enabled, emit stable before/after heap markers around each allocation-relevant phase, at minimum:

1. `zend_interned_strings_activate()`.
2. `php_output_activate()`.
3. `zend_activate()`.
4. `sapi_activate()`.
5. timeout setup, clearly identifying which branch ran.
6. response-header/output-buffer initialization as one or more clearly named phases.
7. `php_hash_environment()`.
8. `zend_activate_modules()`.

Also emit markers at function entry, success exit, and the `zend_catch` failure path. Use the existing `microphp_heap_report()` facility; the switch must be off by default and the diagnostics-off control flow must remain unchanged.

Verification requirements:

- Confirm the patch adds telemetry only and does not add a new skip.
- Build from a clean pinned PHP 8.5 tree with all nine prior switches plus `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1`.
- Confirm all ten definitions appear in the actual `main/main.c` compile command.
- Record ELF size, unresolved-symbol check, and UF2 SHA-256.
- Do not flash hardware in the implementation stage.

Commit the implementation, verification, build evidence, and a short Stage 93 report. The next review will independently rebuild it before another Pico run. The subsequent hardware transcript will determine the first request-startup operation that cannot proceed with the remaining SRAM.
