# Codex review: Stage 52 malloc failure telemetry

Date: 2026-09-10

## Verdict

**Accepted for hardware verification.** Stage 52 closes the observability gap identified in reviews/051. The firmware is ready to flash; do not make another PHP feature change before collecting its transcript.

## Verified

- `git show --check 535ee9f` is clean.
- The change uses Pico SDK's existing `pico_malloc` instrumentation instead of adding a competing malloc wrapper.
- The actual compile command for `pico_malloc/malloc.c` contains both `PICO_DEBUG_MALLOC=1` and `PICO_DEBUG_MALLOC_LOW_WATER=0x20078000`.
- The final ELF contains `__wrap_malloc`, `__wrap__sbrk`, and `microphp_heap_report` and has zero unresolved symbols.
- The linker symbols confirm `__StackLimit=0x20080000`; the low-water threshold is therefore exactly 32 KiB below the checked boundary.
- A null result prints the allocation kind and requested byte count before `check_alloc()` panics. A non-null allocation ending beyond `__StackLimit` necessarily also exceeds the selected low-water threshold and is printed before panic.
- Stage 50's incorrect statement about observing counters after panic was corrected.
- The documented build succeeds. Final size is 2,701,228 bytes text, 0 bytes data, and 93,788 bytes BSS.
- The rebuilt UF2 SHA-256 is `c852dfc7d01d275a10f476eea2e943d6cad673fe37c2eb8265694f5b9fcab7ad`, exactly matching Stage 52's recorded hash.
- The worktree is clean.

The extra successful-allocation lines are restricted to allocations whose end lies in the final 32 KiB before the stack limit (or beyond it). This is acceptable for the diagnostic run and should show the immediate approach to exhaustion without logging ordinary startup allocations.

## Next action: hardware evidence only

1. Put the identified Pico 2 W (`74CBADE893B9FB1E`) in BOOTSEL mode.
2. Flash `build/platform/microphp.uf2` and verify its SHA-256 is the value above immediately before copying it.
3. Capture serial from the earliest available boot output through `Out of mem`, or through `MICROPHP_RUNTIME_OK` if startup advances unexpectedly.
4. Preserve the raw transcript in the repository. Do not summarize away the `HEAP[...]`, `malloc`, `calloc`, or `realloc` lines.
5. Report:
   - the last completed Core registration;
   - the active registration at panic;
   - heap used/remaining at its `before` checkpoint;
   - all low-water allocation lines;
   - the final allocation kind and requested size;
   - whether the final result was null or a non-null block crossing `__StackLimit`, as indicated by the debug line.
6. Commit the hardware transcript and analysis as the next stage. Do not remove or disable a Core class yet. The following implementation decision must be based on this captured evidence.

## Acceptance criteria for the next review

- The flashed hash is recorded and matches the file copied to the board.
- The raw transcript is present.
- The exact Core substep and final allocation request are identified.
- The analysis distinguishes cumulative exhaustion from an isolated oversized request.

