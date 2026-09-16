# Stage 101 Hardware Review: diagnostic output saturation before the arena test

Date: 2026-09-16

## Verdict

The Stage 101 implementation remains accepted, but this hardware run is
inconclusive about the 4 KiB compiler arena.

The unedited 145-line transcript is preserved as
`reviews/103-stage-101-raw-serial.log`.

## Hardware evidence

The independently reviewed Stage 101 UF2 (SHA-256
`e454fd5e89b055df5f6dfadc82906a4804f8c70e2d7ce6db25799ad14ad4376a`)
was loaded with picotool and rebooted into application mode. A privileged
serial reader was established before reboot.

Two captures were attempted, first for 60 seconds and then for 180 seconds
after a normal power cycle. Both produced 145 complete newline-terminated
records and stopped during the same final heap-report record:

`MicroPHP: HEAP[zend_activate: before init_compiler]: ...`

The longer capture rules out the earlier 60-second timeout as the reason for
the missing result. The final record is truncated while
`microphp_heap_report()` is still emitting it. Therefore execution has not
proven that it returned from the report call and entered `init_compiler()`.
There is no `malloc 4096 failed` message and no
`zend_activate: after init_compiler` marker.

## Interpretation

Do not classify this as a failure of the 4 KiB arena. The observed boundary is
the diagnostic output itself, before the call to `init_compiler()`.

The current firmware emits a large amount of already-consumed MINIT telemetry
before reaching the one operation under test. `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
is telemetry-only and is no longer needed to establish module-startup behavior;
earlier hardware runs already proved that path. Disabling that flag leaves the
functional feature-selection diagnostics and the request/zend activation
markers intact while substantially reducing USB serial output before the test.

## Next implementation instruction: quiet Stage 101 candidate

Do not add or modify a source patch in this stage. Build a quiet Stage 101
candidate from commit `289ccaa` with the same functional diagnostic selection
and the same 4 KiB compiler arena, but omit only:

`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1`

Keep these eleven flags enabled:

1. `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
2. `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
3. `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`
4. `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`
5. `MICROPHP_DIAG_SKIP_SPL_MODULE=1`
6. `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1`
7. `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1`
8. `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1`
9. `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1`
10. `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1`
11. `MICROPHP_DIAG_SMALL_COMPILER_ARENA=1`

Requirements:

1. Make no source change and create no new patch.
2. Build from a clean pinned PHP 8.5 tree with all 34 existing patches.
3. Confirm the actual compile commands contain the eleven requested flags and
   do not contain `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`.
4. Confirm the functional skip paths remain compiled in.
5. Verify the embed library and Pico firmware link, the final ELF has no
   unresolved symbols, and the required allocator/report symbols remain.
6. Record ELF sizes, warning status, and the quiet candidate UF2 hash in the
   next numbered report.
7. Do not flash hardware during this build stage.

After independent review, load the quiet candidate and capture serial for at
least 180 seconds. The decisive evidence remains either `malloc 4096 failed`
or `zend_activate: after init_compiler`. If the shorter output still truncates
inside a report call, the next step should replace only the critical boundary
reports with compact fixed strings rather than changing PHP runtime behavior.

## picotool status

Picotool loading and reboot from BOOTSEL worked correctly. The serial reader
was active before application reboot, so no physical reconnect issue explains
this result. Forced BOOTSEL transition from an already exhausted application
still remains unavailable.
