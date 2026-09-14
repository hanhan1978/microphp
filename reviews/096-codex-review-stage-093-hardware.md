# Stage 93 Hardware Review: Request startup reaches zend_activate

Date: 2026-09-15

## Verdict

Stage 93 is accepted. The independently rebuilt firmware was loaded with the newly installed USB-capable picotool and its request-startup telemetry identified the next boundary inside `zend_activate()`.

## Hardware evidence

The complete 141-line transcript is preserved in `reviews/095-stage-093-raw-serial.log`.

- picotool v2.3.1 successfully loaded the UF2 while the board was in BOOTSEL mode and rebooted it into application mode.
- All configured module MINITs completed as in Stage 89.
- `request RINIT: entry` appeared.
- `zend_interned_strings_activate()` completed with zero heap-page growth.
- `php_output_activate()` completed with zero heap-page growth.
- The final complete phase marker is `request RINIT: before zend_activate`; no matching after marker, catch marker, allocator diagnostic, or runtime marker followed during the 60-second capture.

The terminal sequence is:

```text
MicroPHP: HEAP[request RINIT: entry]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[request RINIT: before zend_interned_strings_activate]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[request RINIT: after zend_interned_strings_activate]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[request RINIT: before php_output_activate]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[request RINIT: after php_output_activate]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[request RINIT: before zend_activate]: ... remaining_to_stack_limit=0 ...
```

## Interpretation

The request-startup telemetry worked and narrows the boundary from all of `php_request_startup()` to `zend_activate()`. This function is still a compound phase: it performs `gc_reset()`, `init_compiler()`, `init_executor()`, `startup_scanner()`, optional map-pointer clearing, `zend_reset_internal_run_time_cache()`, and `zend_observer_activate()`.

The present transcript does not establish which of those operations requires the first unavailable allocation. Skipping `zend_activate()` is not viable because compiler and executor request state are required to evaluate the embedded PHP script. The next stage must therefore localize its internals without changing behavior.

## Next instruction: fine-grained zend_activate telemetry

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` around telemetry only in `zend_activate()` in `Zend/zend.c`. Do not skip, reorder, or alter any activation operation.

When enabled, emit stable before/after heap markers around:

1. `gc_reset()`.
2. `init_compiler()`.
3. `init_executor()`.
4. `startup_scanner()`.
5. The conditional `CG(map_ptr_last)` clearing block, with a marker that makes it clear whether the branch ran.
6. `zend_reset_internal_run_time_cache()`.
7. `zend_observer_activate()`.

Also emit function entry and successful exit markers. Use the existing `microphp_heap_report()` facility. The diagnostic must be off by default, add telemetry only, and leave the diagnostics-off control flow unchanged.

Verification requirements:

- Confirm no original `zend_activate()` operation is removed, made conditional, or reordered.
- Build from a clean pinned PHP 8.5 tree with all ten prior switches plus `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1`.
- Confirm all eleven definitions appear in the actual `Zend/zend.c` compiler invocation.
- Record ELF size, unresolved-symbol check, and UF2 SHA-256.
- Do not flash hardware during the implementation stage.

Commit the implementation, verification, build evidence, and a short Stage 97 report. The next review will independently rebuild it before another Pico run.

## picotool follow-up

The host installation and BOOTSEL-mode load path are now verified. Forced transition from a firmware already stopped by SRAM exhaustion remains unverified and previously failed. After a future build reaches a stable loop or runtime-success marker, test `picotool info -f` and `picotool load -f` from application mode. Until then, a physical BOOTSEL cycle may still be required for each stopped diagnostic firmware.
