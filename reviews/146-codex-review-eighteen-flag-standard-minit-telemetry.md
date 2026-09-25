# Codex review: Stage 145 eighteen-flag standard-MINIT telemetry candidate

## Verdict

**Accepted for hardware localization.**

Commit reviewed: `7f9bcebd15cfd08465d713b42d90771f9dc289c1`

Stage 145 follows `reviews/144` exactly. It adds no source change and no patch 043. It rebuilds the unchanged 42-patch Stage 141 source with the seventeen standing diagnostic flags plus the existing `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1`, while leaving `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` disabled.

The existing detailed macro wraps every `BASIC_MINIT_SUBMODULE` call and therefore brackets `array`, `assert`, `url_scanner_ex`, and `exec`, the complete unresolved interval after `dir` and before the `user_streams` skip marker. This is sufficient for a single-purpose hardware localization run.

## Independent clean build

I cloned the exact commit and pinned PHP 8.5.10 source into `/tmp/microphp-review-145`, reapplied all 42 patches, reran configuration with the requested flags, and built the RP2350 firmware from scratch.

- build: successful
- active `MICROPHP_DIAG_*` definitions: exactly 18
- `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,324,140` bytes
- ELF data: `0` bytes
- ELF BSS: `93,460` bytes
- ELF total: `2,417,600` bytes (`0x24e3c0`)
- UF2 size: `4,640,768` bytes
- undefined symbols: `0`
- `array`, `assert`, `url_scanner_ex`, and `exec` module-name literals: each present exactly once in `basic_functions.o`

Independent UF2 SHA-256:

`2bbfc1ae577ac507569f15d5ffe91f646fb1b18567d67b0930edf0aac87f3db7`

The section sizes and UF2 byte size match the implementation report exactly. Its source-tree artifact has a different path-dependent SHA-256; use the independent artifact and hash above for hardware validation.

## Next action

Use:

`/tmp/microphp-review-145/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the independent SHA-256 and load with `picotool` verification enabled.
3. Start the privileged serial reader before reboot.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

Locate the exact detailed before/after pair where the heap changes from `0x2007E000`, 8,192 remaining, 42 `sbrk` calls to `0x2007F000`, 4,096 remaining, 43 calls. Do not make another source reduction during this evidence run.
