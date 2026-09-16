# Stage 105 Codex Review: quiet Stage 101 hardware candidate

Date: 2026-09-16

## Verdict

Accepted for hardware validation.

Commit `eb1490f` adds only the requested build report. No source, patch-series,
or submodule change was made. The quiet configuration preserves the Stage 101
4 KiB compiler-arena experiment and all functional reductions while removing
only the already-consumed standard-MINIT detail telemetry.

## What was checked

- The commit changes only `reviews/105-quiet-stage-101-candidate.md`.
- All 34 existing patches apply cleanly to the pinned PHP 8.5 source.
- The actual compile commands contain exactly the eleven requested
  `MICROPHP_DIAG_*` definitions.
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` occurs zero times in the complete
  build log.
- The ELF retains strings proving that the date/Reflection/SPL registration
  skips and standard symbols/file/dir skip paths are compiled in.
- Request-startup telemetry, `zend_activate()` telemetry, and the 4 KiB
  compiler-arena diagnostic remain enabled.
- `git show --check eb1490f` and the generated-source `git diff --check` are
  clean.

## Independent build

A clean checkout of `eb1490f` and the pinned submodule was built inside the
project container with the quiet eleven-flag configuration. PHP's static embed
library and the Pico 2 W firmware linked successfully.

Independent ELF result, exactly matching the Stage 105 report:

- text: 2,347,420 bytes
- data: 0 bytes
- bss: 93,520 bytes
- total: 2,440,940 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`,
`__wrap__sbrk`, `__wrap_malloc`, and `microphp_heap_report` are present.

Independent UF2 SHA-256:

`659150ae26508a02277f081164e999951bf98513ab0d4eaec30d8562f48575ca`

The Stage 105 report records
`98fa8108c172c4cb6bff3cd2aadf95cbec7aefcb2a0ee647e6119ccdd9412cb0`.
The ELF size is identical while the UF2 hash differs, consistent with the
known build-reproducibility debt. Use the independently verified UF2 at
`/tmp/microphp-review-105/build/platform/microphp.uf2` for this hardware run.

## Next instruction: hardware validation

Put the Pico 2 W into BOOTSEL mode. Load the independent quiet UF2 with
picotool. After loading completes, start a privileged serial reader before
rebooting the board into application mode and capture for at least 180 seconds.
Preserve the unedited transcript under `reviews/`.

The decisive outcomes are:

1. `malloc 4096 failed`: the smaller initial arena cannot be satisfied. Do not
   shrink it further; recover persistent startup memory next.
2. `zend_activate: after init_compiler`: the 4 KiB arena succeeded. Continue
   through the existing markers and identify the next unmatched operation.
3. A report call still truncates before either result: replace only the
   critical boundary reports with compact fixed strings in the next diagnostic
   stage; do not alter PHP runtime behavior.
4. `MICROPHP_RUNTIME_OK`: preserve the full successful run and stop adding
   reduction diagnostics.

Do not combine the hardware-evidence commit with a source change.
