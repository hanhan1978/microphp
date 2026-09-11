# Stage 65 Codex Review: Reflection omission candidate

Date: 2026-09-11

## Verdict

Accepted for hardware validation.

Commit `1f8f1a2` implements the requested isolated Reflection omission correctly. I found no blocking source or build defect.

## What was checked

- `patches/025-reflection-omission-diag.patch` adds an off-by-default `MICROPHP_DIAG_SKIP_REFLECTION_MODULE` branch in the existing internal-extension loop.
- The comparison uses Reflection's exact registered module name, `Reflection`.
- The skip branch reports its action, advances the pointer once, and continues without disturbing the normal loop path.
- Date omission and curated ext/standard behavior remain unchanged.
- No additional module was omitted and Reflection's own generated tables and implementation were not edited.
- The Stage 61 documentation correction now accurately states that the embedded test needs only `strtoupper()` and `count()` from ext/standard.
- All 25 patches apply cleanly from the pinned PHP 8.5 source.
- `git show --check 1f8f1a2` is clean and both the repository and pinned source tree were clean before the independent build.

## Independent build

A complete candidate build was performed with:

- `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
- `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`

The flags appeared in the actual PHP compiler invocations. PHP's static embed library and the Pico 2 W firmware linked successfully. The final ELF has no unresolved symbols and retains `__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, and `__StackLimit`.

Independent ELF size:

- text: 2,383,516 bytes
- data: 0 bytes
- bss: 93,760 bytes
- total: 2,477,276 bytes

Independent UF2 SHA-256:

`53836092e26c530983ae572d5899060c16b07fee772797bf26ebe2ed2ce4efc7`

The independently generated size is 4,056 bytes larger than the size in `reviews/065-reflection-omission.md`, and its hash consequently differs. The project has already shown non-reproducible firmware output across equivalent clean builds. No source or flag discrepancy was found in this review. Use the independent hash above to identify the image for the next hardware run and preserve this difference as build-reproducibility debt.

The compiler emits existing cross-architecture warnings throughout PHP. No warning inspected points to the new Reflection skip branch.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from reset through the final stop or success marker.

Confirm and record:

1. The date skip marker.
2. The Reflection skip marker after random registration.
3. Completion of Core, pcre, hash, json, and random MINIT with heap readings consistent with Stage 61.
4. Every subsequent module MINIT, especially standard, SPL, and uri, with before/after heap and delta.
5. Whether request startup and embedded script evaluation begin.
6. Whether the exact `MICROPHP_RUNTIME_OK` marker appears.

Preserve the raw transcript in `reviews/` and summarize the heap readings in a table.

If another module or request phase stops, make no additional runtime change in the hardware-evidence commit. Report the exact boundary, allocation failure, and final heap reading so the next review can select one narrow change.

If `MICROPHP_RUNTIME_OK` appears, stop feature reduction. The following implementation stage should convert the three proven diagnostic choices into maintained build configuration, remove diagnostic-only startup telemetry, and retain one concise runtime headroom report for regression checks.
