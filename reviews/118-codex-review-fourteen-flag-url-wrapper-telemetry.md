# Codex review: Stage 117 fourteen-flag URL-wrapper telemetry candidate

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `433ea84d963090f917f84f6401bd098dfc997bbc`

The implementation follows `reviews/116` exactly. It makes no source or patch-series change and builds the existing Stage 113 candidate with the existing detailed standard-MINIT telemetry enabled as the fourteenth diagnostic definition. It introduces no new omission and does not alter the compiler arena, stack limit, allocator, or URL-wrapper behavior.

Source and binary inspection confirm that the target contains before/after heap reports for the five URL wrappers compiled on this platform: `php`, `file`, `data`, `http`, and `ftp`. The `glob` registration and its reports are compiled out with the target's pre-existing directory-header exclusion.

## Independent clean build

I cloned the exact commit recursively into `/tmp/microphp-review-117`, prepared the pinned PHP 8.5 source from scratch, and built the RP2350 firmware with the specified fourteen flags.

- build: successful
- working tree and PHP submodule: clean
- active `MICROPHP_DIAG_*` definitions: exactly 14
- ELF text: `2,348,188` bytes
- ELF data: `0` bytes
- ELF BSS: `93,516` bytes
- ELF total: `2,441,704` bytes (`0x2541e8`)
- UF2 size: `4,688,896` bytes
- undefined symbols: `0`
- required symbols present: `__StackLimit`, `__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `microphp_compact_marker`

Independent UF2 SHA-256:

`1cb0a8326e4f4a3a97fcdedce7db7c387e6e53879b68e8c5ab1fd1ec7c9064d6`

The hash differs from the implementation-stage build, while the linked size and inspected configuration match. This is consistent with the project's existing binary reproducibility debt. Use the independently built image and record its hash in the hardware report.

## Next action

Use this exact image:

`/tmp/microphp-review-117/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the UF2 SHA-256 above and load it with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the complete raw transcript under the next review number.
5. Record every before/after URL-wrapper heap pair in execution order.

The decisive result is the first wrapper boundary where `brk` changes from `0x2007f000` to `0x20080000` and `sbrk_calls` changes from 43 to 44. `MP:IC:ARENA` is still expected to be absent because this candidate only adds observation. Do not combine the evidence capture with a source change.

After the hardware run, choose any omission or deferral only from the measured responsible wrapper and the minimum embedded feature requirements.
