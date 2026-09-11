# Stage 61 Hardware Review: Reflection MINIT boundary

Date: 2026-09-11

## Verdict

Stage 61 is accepted as a successful diagnostic step. The candidate does not yet complete PHP startup, but it recovers enough SRAM to pass Core, pcre, hash, json, and random MINIT and identifies Reflection as the next exact boundary.

The hardware transcript is preserved as `reviews/063-stage-061-raw-serial.log`.

Flashed UF2 SHA-256:

`58da5131de1c80749dbe953eaf1d1222b41c57722386ac4549aede6b3b8e37d3`

## Hardware result

The Pico 2 W printed the expected date-skip marker. Core completed, followed by pcre, hash, json, and random. Reflection then started with 12,288 bytes remaining and stopped at:

`malloc 2048 failed to allocate memory`

`MICROPHP_RUNTIME_OK` was not reached.

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,848 | 368,288 | 61,440 | 53,248 |
| pcre MINIT | 368,288 | 372,384 | 4,096 | 49,152 |
| hash MINIT | 372,384 | 376,480 | 4,096 | 45,056 |
| json MINIT | 376,480 | 396,960 | 20,480 | 24,576 |
| random MINIT | 396,960 | 409,248 | 12,288 | 12,288 |
| Reflection MINIT | 409,248 | incomplete | at least 2,048 requested | allocation failed |

The heap figures are page-granular allocator growth, so a zero delta in the earlier module-registration reports does not prove that registration used no memory. The MINIT boundary readings are sufficient for the next decision.

## Review conclusions

- Date omission and the curated standard function table behave as intended on RP2350 hardware.
- The generic per-module MINIT telemetry works and localizes the next failure without ambiguity.
- The current embedded script does not require the Reflection extension.
- With only 12 KiB remaining before Reflection, trying to trim individual Reflection classes is poor value for the minimal-PHP goal. Omit the module as one diagnostic step first.
- Do not combine this with removal of json, random, SPL, uri, or other modules yet. The next hardware run should measure the effect of Reflection alone and expose the following boundary.

## Next instruction for Claude Code

Add one off-by-default diagnostic build switch named `MICROPHP_DIAG_SKIP_REFLECTION_MODULE`.

When enabled, omit the entire Reflection internal module during `php_register_internal_extensions_func`, using the same narrow iteration pattern and heap marker already used by `MICROPHP_DIAG_SKIP_DATE_MODULE`. Keep Reflection compiled and linked in this diagnostic stage; do not edit generated Reflection function tables or class registration code.

Update `scripts/build.sh` so the candidate diagnostic build enables all three proven/current switches:

- `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
- `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`

Retain all existing heap instrumentation. Add a focused patch to `patches/series`, update `PORTING.md`, and write the implementation report for the next stage. Correct the documentation error identified in `reviews/062-codex-review-date-curated-standard.md`: the current embedded test can pass all five checks with only `count()` and `strtoupper()` from ext/standard.

Before handing the work back:

1. Apply all patches to a clean PHP 8.5 source tree.
2. Complete the Pico 2 W build and unresolved-symbol check.
3. Prove from build output or ELF inspection that the three diagnostic macros are active.
4. Record ELF/UF2 sizes and the UF2 SHA-256.
5. Do not claim runtime success until the resulting UF2 is tested on hardware.

Expected next hardware behavior: a Reflection-skip marker appears after random, then startup advances to the next module MINIT. If it stops again, the generic telemetry must identify the next exact module and remaining heap.
