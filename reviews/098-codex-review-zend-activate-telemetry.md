# Stage 97 Codex Review: `zend_activate()` heap telemetry

Date: 2026-09-15

## Verdict

Accepted for hardware validation.

Commit `94dbbc0` implements the requested reversible, telemetry-only
instrumentation inside `zend_activate()`. No blocking source, patch-order, or
build defect was found.

## What was checked

- `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` is off by default.
- Entry and success-exit reports are present.
- Before/after heap reports bracket all seven requested operations:
  `gc_reset()`, `init_compiler()`, `init_executor()`, `startup_scanner()`, the
  conditional map-pointer clearing block,
  `zend_reset_internal_run_time_cache()`, and `zend_observer_activate()`.
- The map-pointer diagnostic reports whether the branch is taken. Its local
  state exists only while the diagnostic flag is enabled.
- No original `zend_activate()` operation is removed, skipped, reordered, or
  made conditional by this patch.
- The earlier request-startup and module diagnostics remain active and
  unchanged.
- All 33 patches apply cleanly, `git show --check 94dbbc0` is clean, and the
  generated source passes `git diff --check`.

## Independent build

A clean checkout of commit `94dbbc0` and the pinned PHP 8.5 submodule was built
inside the project container with all ten previously accepted diagnostics plus
`MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1`.

The actual `Zend/zend.c` compiler invocation contains all eleven requested
definitions. PHP's static embed library and the Pico 2 W firmware linked
successfully.

Independent ELF result, exactly matching the Stage 97 report:

- text: 2,348,996 bytes
- data: 0 bytes
- bss: 93,520 bytes
- total: 2,442,516 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`,
`__wrap__sbrk`, `__wrap_malloc`, and `microphp_heap_report` are present.

Independent UF2 SHA-256:

`5273e2a99cd7ee34d45ed5102240be73300da346540d587d54c758d2828b43af`

The Stage 97 implementation report records
`fa3dc697cca27d803534fcc0000c56d6b1376dd12db441990451c0376ac77df6`.
The independently rebuilt ELF size is identical while the UF2 hash differs,
matching the project's already recorded build-reproducibility debt. Use the
independently verified UF2 at
`/tmp/microphp-review-097/build/platform/microphp.uf2` for this hardware run.

## Next instruction: hardware validation

Put the Raspberry Pi Pico 2 W into BOOTSEL mode. Load the independently built
UF2 with the installed USB-capable `picotool`, reboot into application mode,
and capture the complete serial transcript from the earliest available boot
line through the terminal failure or success marker.

Confirm and record:

1. `request RINIT: before zend_activate` is followed by
   `zend_activate: entry`.
2. Record the before/after marker and heap reading for each activation phase in
   order.
3. Identify the first `zend_activate: before ...` marker without its matching
   after marker. That operation is the next proven allocation boundary.
4. If `zend_activate: success exit` appears, continue through the existing
   request-startup markers and identify the next unmatched phase.
5. If `MICROPHP_RUNTIME_OK` appears, preserve the entire successful run and
   stop adding reduction diagnostics.
6. Save the unedited serial transcript under `reviews/`. Do not combine the
   hardware-evidence commit with a runtime source change.

The next implementation must target only the operation proven by this hardware
transcript. Do not skip or alter an activation operation before the transcript
establishes the exact boundary.
