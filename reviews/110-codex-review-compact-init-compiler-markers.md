# Stage 109 Codex Review: compact `init_compiler()` breadcrumbs

Date: 2026-09-24

## Verdict

Accepted for hardware validation.

Commit `3cbd98a` implements the requested compact boundary markers without
changing PHP behavior, allocation sizes, or operation ordering. No blocking
source, patch-order, or build defect was found.

## What was checked

- `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS` is off by default.
- `microphp_compact_marker()` emits one short prefixed line and immediately
  flushes stdout. It does not inspect `_sbrk` or call the long heap reporter.
- The unreliable long report immediately before `init_compiler()` is replaced
  only when the new diagnostic is enabled.
- The original long report remains unchanged when the diagnostic is disabled.
- A compact success marker is emitted before the existing long after-report.
- The arena, compiler-data, resource-list, stream, and exit breadcrumbs are
  placed after their corresponding original operations.
- The Stage 101 4 KiB arena, generic arena growth, and separate 32 KiB AST
  arena are unchanged.
- All 35 patches apply cleanly. `git show --check 3cbd98a` and the generated
  PHP source's `git diff --check` are clean.

## Independent build

A clean checkout of `3cbd98a` and the pinned PHP 8.5 submodule was built inside
the project container with the quiet twelve-flag configuration.

The actual compile log contains all twelve requested diagnostic definitions and
zero occurrences of `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`. PHP's static
embed library and the Pico 2 W firmware linked successfully.

Independent ELF result, exactly matching the Stage 109 report:

- text: 2,347,580 bytes
- data: 0 bytes
- bss: 93,520 bytes
- total: 2,441,100 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`,
`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, and
`microphp_compact_marker` are present.

All seven compact literals are present in the final ELF:

- `MP:ZA:IC:B`
- `MP:ZA:IC:A`
- `MP:IC:ARENA`
- `MP:IC:DATA`
- `MP:IC:RSRC`
- `MP:IC:STREAM`
- `MP:IC:EXIT`

Independent UF2 SHA-256:

`9dca71011d4aa79420abd1474b58202511e9518d93a41daa639ffa22f68b51fb`

The Stage 109 report records
`9d3ee2aaa0dc197a56468768729bb1dec3a18fffeab6438ef268ea0d111d1d2a`.
The ELF size is identical while the UF2 hash differs, consistent with the
known build-reproducibility debt. Use the independently verified UF2 at
`/tmp/microphp-review-109/build/platform/microphp.uf2` for hardware validation.

## Next instruction: hardware validation

Put the Pico 2 W into BOOTSEL mode. Load the independent UF2 with picotool.
After loading completes, start a privileged serial reader before rebooting into
application mode and capture for at least 180 seconds. Preserve the unedited
transcript under `reviews/`.

Interpret the final complete compact marker as follows:

1. `MP:ZA:IC:B` only: the 4 KiB compiler arena assignment did not complete.
2. `MP:IC:ARENA`: arena creation succeeded; the next missing marker identifies
   the failing helper.
3. `MP:IC:DATA`, `MP:IC:RSRC`, and `MP:IC:STREAM` progressively prove each
   initialization operation completed.
4. `MP:IC:EXIT` and `MP:ZA:IC:A` prove all of `init_compiler()` completed.
   Continue through the existing activation markers to the next unmatched
   phase.
5. If `MICROPHP_RUNTIME_OK` appears, preserve the full successful run and stop
   adding reduction diagnostics.

Do not combine the hardware-evidence commit with a source change.
