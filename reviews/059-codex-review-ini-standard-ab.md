# Codex review: Stage 58 ini split and standard registration A/B diagnostic

Date: 2026-09-11

## Verdict

**Accepted for hardware verification.** The changes are reversible, diagnostic-only, and target the two dominant unexplained pre-Core intervals without altering default builds.

## Verified

- `git show --check 82a803d` is clean.
- Patch 023 splits the previous ini interval immediately after `php_init_config()`, PHP core ini registration, and Zend ini registration.
- `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` changes only the diagnostic build. It leaves the standard module entry, lifecycle callbacks, and C-level APIs present while suppressing its PHP-visible function-table registration.
- `zend_register_module_ex()` already treats a null function table as a valid module with no functions, so the diagnostic follows an existing supported control path.
- The normal build remains unchanged when `MICROPHP_DIAG_CFLAGS` is empty.
- An independent full build with `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS=1` succeeds with all 23 patches.
- The build log proves the diagnostic define was passed to PHP compilation.
- The final ELF has zero unresolved symbols and retains `__wrap_malloc`, `__wrap__sbrk`, `microphp_heap_report`, and `__StackLimit=0x20080000`.
- Candidate size: 2,702,052 bytes text, 0 bytes data, and 93,788 bytes BSS.
- Independently rebuilt candidate UF2 SHA-256: `01600ba59f267b640b33e80acc7b634eb985d0f2dad7137fe209b2a79107bdb5`.
- The worktree is clean.

Stage 58 recorded `b89e6752...`; the clean artifact is again not byte reproducible. Flash and record the independently verified `01600b...` artifact above.

## Review notes

This diagnostic intentionally cannot pass the current PHP script because both `strtoupper()` and `count()` are omitted with the rest of the standard function table. Its purpose is to measure recovered heap and determine how far initialization advances. Reaching script execution and then reporting undefined functions would still be a successful diagnostic result.

The before/after `_sbrk` values show program-break growth rather than exact live allocation. Compare the candidate against the Stage 55 baseline and avoid describing a zero delta as zero module cost.

## Next action: hardware A/B evidence

1. Put Pico 2 W `74CBADE893B9FB1E` in BOOTSEL mode.
2. Verify `build/platform/microphp.uf2` is SHA-256 `01600ba59f267b640b33e80acc7b634eb985d0f2dad7137fe209b2a79107bdb5`, then flash it.
3. Start a reconnecting serial reader before completing the UF2 write and retain the complete transcript.
4. Report the three separate ini deltas and `_sbrk` changes.
5. Compare the candidate's `before standard`/`after standard` and pre-Core totals with Stage 55.
6. Record every Core registration reached. If initialization completes, continue through module MINIT, request startup, and attempted script execution; undefined `strtoupper`/`count` errors are expected in this diagnostic.
7. Commit the raw transcript and a comparison table. Do not convert the all-functions skip into the final configuration yet.

## Acceptance criteria

- Exact flashed hash and raw transcript are recorded.
- The 147,456-byte ini interval is attributed among its three operations.
- Recovered pre-Core heap is measured against Stage 55.
- The transcript identifies the furthest startup/runtime phase reached.
- The next proposal retains a curated standard function set rather than shipping the diagnostic all-functions skip.

