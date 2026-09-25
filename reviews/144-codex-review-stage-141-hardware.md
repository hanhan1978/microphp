# Codex review: Stage 141 hardware validation and next direction

## Verdict

**Stage 141 is accepted, but it did not retain the recovered page through standard MINIT. Do not remove another component yet. Re-enable the existing detailed standard-MINIT telemetry for one localization run.**

Implementation commit: `34a96fe00ddeb0aba3b2951534f6e1fb871bb506`

Approval commit: `420609b`

Hardware artifact:

- path: `/tmp/microphp-review-141/build/platform/microphp.uf2`
- SHA-256: `8b992b13e584cffde3a4ceea3dca98fd962179bc000db5de19b4278202682de2`
- UF2 size: `4,638,208` bytes
- load: `picotool load -v` completed successfully with verification
- target: RP2350 Pico 2 W, revision A2, ARM Secure image
- capture duration: 180 seconds
- raw transcript: `reviews/143-stage-141-raw-serial.log`
- transcript size: `16,221` bytes, 110 newline-terminated lines
- transcript SHA-256: `e8f5460e90b65ab1d86932670d4b88e5b2b5d62963a72d34232f74e38d0714f4`

## Hardware result

The new omission branch executed correctly:

`HEAP[standard MINIT: skipped user_filters (diagnostic)]: brk=2007E000 ... remaining_to_stack_limit=8192 sbrk_calls=42`

This proves Stage 141 removed the page allocation previously observed inside `user_filters`. The heap remained at `0x2007E000` through the existing `before dir`, skipped-dir, and `after dir` reports.

However, by the next existing marker, the state had changed:

`HEAP[standard MINIT: skipped user_streams (diagnostic)]: brk=2007F000 ... remaining_to_stack_limit=4096 sbrk_calls=43`

It then remained at `0x2007F000` through completion of standard MINIT, module startup, request-startup entry, interned-string activation, output activation, `zend_activate()` entry, and `gc_reset()` completion. The runtime printed `MP:ZA:IC:B`, then `malloc 4096 failed to allocate memory`. `MP:IC:ARENA` did not appear.

Therefore:

1. The `user_filters` skip is effective and should remain enabled.
2. A later standard-MINIT operation uses the newly available page.
3. The unresolved allocation lies strictly after the `dir` submodule and before the existing `user_streams` skip marker.
4. The unchanged 4 KiB compiler arena still has only 4,096 apparent bytes available and cannot allocate.

In the current PHP source, the operations in that interval include the submodule calls for `array`, `assert`, `url_scanner_ex`, and `exec`, with conditional entries depending on configuration. The current quiet marker set cannot identify which one crosses the allocator page boundary.

## Next instruction: telemetry-only localization build

Do not add a new source patch and do not omit another module or submodule in this stage.

Build the exact Stage 141 source again with all seventeen Stage 141 flags unchanged, plus the already implemented off-by-default flag:

`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1`

This makes exactly eighteen active `MICROPHP_DIAG_*` definitions. Continue to omit `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`.

The existing `patches/028-standard-minit-heap-reports.patch` changes `BASIC_MINIT_SUBMODULE` under this flag to emit allocation-free before/after reports around every standard submodule. It already covers the entire newly identified interval and requires no source modification. High-volume output is acceptable for this one localization run because the required boundary occurs during standard MINIT and was captured successfully by earlier detailed runs.

Create a build/report commit documenting this telemetry candidate, but do not introduce patch 043 merely to turn on an existing build flag. Update only reproducible build documentation if needed. Perform a clean RP2350 build and report:

- exact commit and 42-patch order/count;
- all eighteen active definitions and their count;
- confirmation that `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` is absent;
- ELF text/data/BSS/total sizes;
- UF2 size and SHA-256;
- unresolved symbol count; and
- presence of detailed `before`/`after` marker strings for `array`, `assert`, `url_scanner_ex`, and `exec`.

Do not flash hardware in the build/report stage.

## Expected hardware discriminator

The following hardware run should preserve a complete unedited transcript and locate the single transition from:

- break `0x2007E000`, 8,192 bytes remaining, 42 `sbrk` calls

to:

- break `0x2007F000`, 4,096 bytes remaining, 43 `sbrk` calls.

Identify the exact before/after pair where it occurs. That operation becomes the only candidate for the following source decision. Do not combine localization with its omission.
