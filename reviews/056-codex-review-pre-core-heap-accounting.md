# Codex review: Stage 55 pre-Core heap accounting

Date: 2026-09-10

## Verdict

**Accepted for hardware verification.** Patch 022 instruments the correct paths and preserves control flow. One hardware run should now account for the dominant portions of the 392,796-byte pre-Core heap use.

## Verified

- `git show --check 220a90d` is clean.
- Coarse checkpoints surround `zend_startup()`, main/binary setup, ini registration, stream/auto-global/content-type setup, internal extension registration, and entry into module MINIT.
- `php_register_extensions()` reports before/after heap state for every internal extension registration while preserving the loop order and failure return.
- The 96-byte phase-name buffer is stack allocated. Its `snprintf` use and the subsequent heap report occur outside allocator callbacks.
- `PICO_DEBUG_MALLOC_LOW_WATER=0x20080000` is present in the actual compile command for Pico SDK's `pico_malloc/malloc.c`. Null allocation reporting remains enabled, while ordinary successful allocations no longer flood the transcript.
- A full independent prepare/build completes successfully with all 22 patches.
- The final ELF contains `__wrap_malloc`, `__wrap__sbrk`, `microphp_heap_report`, and `__StackLimit=0x20080000`, with zero unresolved symbols.
- Independent firmware size: 2,701,868 bytes text, 0 bytes data, 93,788 bytes BSS.
- Independent UF2 SHA-256: `1af3dca9bef5f374006dd1aa5cf9ffd170a6af5aa3568a8b23736e55426dca02`.

Stage 55 recorded `e2adf5f3...`, so clean UF2 output remains non-reproducible. This is already tracked as later release work. For the hardware run, record and use the exact independently rebuilt hash above.

## Next action: flash and measure

1. Put Pico 2 W `74CBADE893B9FB1E` in BOOTSEL mode.
2. Recheck `build/platform/microphp.uf2` is SHA-256 `1af3dca9bef5f374006dd1aa5cf9ffd170a6af5aa3568a8b23736e55426dca02`, then flash that exact file.
3. Start a reconnecting serial reader before normal reboot/reconnection and retain the complete raw transcript.
4. Build a table from consecutive checkpoints containing phase/module, heap used, delta from the previous checkpoint, remaining bytes, and `_sbrk` call delta.
5. Account separately for:
   - `zend_startup()`;
   - main/binary symbols;
   - ini setup;
   - streams, auto-globals, and content types;
   - each of `date`, `pcre`, `hash`, `json`, `random`, `reflection`, `standard`, `spl`, and `uri` registration;
   - the gap between internal-extension registration and Core MINIT.
6. Identify the dominant persistent consumers and propose measured candidates for exclusion or reduction. Do not implement exclusions in the evidence-collection commit.
7. Commit the raw transcript, calculated table, and analysis for the next review.

## Acceptance criteria

- The exact flashed hash is recorded.
- The raw transcript contains the new pre-Core and per-extension checkpoints.
- The table reconciles the pre-Core high-water mark, allowing for allocator page granularity.
- Proposed reductions cite measured heap cost and dependency constraints.
- No PHP feature is removed during measurement.

