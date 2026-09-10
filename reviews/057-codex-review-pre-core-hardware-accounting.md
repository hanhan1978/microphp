# Codex review: Stage 55 hardware pre-Core accounting

Date: 2026-09-10

## Verdict

**Stage 55 hardware verification accepted.** The new checkpoints account exactly for the observed 392,796-byte program break at entry to Core MINIT and identify three dominant growth intervals. The next step should turn this evidence into controlled reduction experiments.

## Flashed artifact and evidence

- Board: Raspberry Pi Pico 2 W, serial `74CBADE893B9FB1E`
- Flashed UF2 SHA-256: `1af3dca9bef5f374006dd1aa5cf9ffd170a6af5aa3568a8b23736e55426dca02`
- Raw transcript: `reviews/057-stage-055-raw-serial.log`

The Stage 55 report recorded a different clean-build hash. The hash above was independently built, verified immediately before flashing, and is the artifact that produced this transcript.

## Measured program-break growth

| Checkpoint interval | Start used | End used | Growth |
|---|---:|---:|---:|
| Initial state before `zend_startup()` | 0 | 3,676 | 3,676 |
| `zend_startup()` | 3,676 | 155,228 | **151,552** |
| Main/binary symbol initialization | 155,228 | 159,324 | 4,096 |
| Config and PHP/Zend ini-entry registration | 159,324 | 306,780 | **147,456** |
| Streams, auto-globals, content types | 306,780 | 306,780 | 0 |
| `date` registration | 306,780 | 306,780 | 0 |
| `pcre` registration | 306,780 | 306,780 | 0 |
| `hash` registration | 306,780 | 306,780 | 0 |
| `json` registration | 306,780 | 306,780 | 0 |
| `random` registration | 306,780 | 306,780 | 0 |
| `Reflection` registration | 306,780 | 306,780 | 0 |
| `standard` registration | 306,780 | 392,796 | **86,016** |
| `SPL` registration | 392,796 | 392,796 | 0 |
| `uri` registration | 392,796 | 392,796 | 0 |

The baseline plus all positive deltas equals exactly 392,796 bytes. At that point only 28,672 bytes remain. Interfaces consume another 12,288 bytes, leaving 16,384 before default exception registration, matching Stage 52.

The table reports **program-break growth**, not precise net allocation by each extension. Newlib obtains memory in chunks and may satisfy later allocations from space already obtained during an earlier interval. Therefore a zero delta does not prove that an extension costs zero persistent heap, and the full 86,016-byte growth observed while registering `standard` may include replenishment made necessary by allocations performed by earlier extensions. This limitation must remain explicit.

The dominant actionable areas are nevertheless clear:

- Zend engine startup: 151,552 bytes of new heap.
- Config plus PHP/Zend ini-entry registration: 147,456 bytes, including one 69,632-byte `_sbrk` request.
- Internal extension registration culminating in `standard`: 86,016 additional bytes.

The transcript again reaches `zend_register_default_exception()` after interfaces. The final malloc/panic lines were not received in this run after the low-water success log was suppressed, but Stage 52 already captured that exact unchanged failure path. Stage 55's acceptance target was pre-Core accounting, which completed in full.

## Direction for the next stage

Create controlled **A/B diagnostic configurations** to measure recoverable heap. Do not patch out the final 88-byte request or remove exception semantics.

1. Preserve the current Stage 55 build as baseline and its table above.
2. Investigate the 147,456-byte ini interval first. Separate `php_init_config()` from `zend_register_ini_entries_ex(ini_entries, ...)` and `zend_register_standard_ini_entries()` with individual checkpoints. Inspect which defaults are read later during startup and execution.
3. Add a target-only experimental switch that suppresses only ini entries proven unnecessary on a no-filesystem, fixed-configuration embedded SAPI, while initializing every required global/default explicitly. This must be a reversible measurement variant, not silently become the final design.
4. Investigate internal extension registration with controlled variants. At minimum measure:
   - baseline;
   - registration without `standard` as a diagnostic only;
   - registration with a curated minimal `standard` function table sufficient for the current script and required engine/stream dependencies.
5. Do not interpret the zero `_sbrk` deltas for date/pcre/hash/json/random/Reflection/SPL/uri as zero cost. For candidates, use A/B final high-water differences or add gross allocation-byte/call counters around registration phases without logging every allocation.
6. For `standard`, inventory its exported function table and internal dependencies. Prefer retaining the module lifecycle and a small explicit function set over removing the module wholesale. State which current runtime checks require its functions (`strtoupper`, and verify the provider of `count`) and which PHP startup paths require its internal APIs.
7. For each variant, clean-build, verify zero unresolved symbols, report flash/RAM size, and record expected runtime behavior. Select the smallest safe variant that recovers enough heap for all mandatory Core classes plus execution headroom.
8. Prepare one chosen UF2 for hardware verification, with exact hash. Do not require flashing every exploratory build if static A/B high-water cannot be observed without hardware; instead choose the highest-confidence reversible variant for the next flash.

## Acceptance criteria for the next review

- The ini interval is split into independently measured operations.
- A/B configurations are explicit and reproducible.
- Recovered heap estimates are based on measured high-water differences or allocation counters.
- A minimal `standard` surface is justified by symbol and runtime dependencies.
- Core exceptions remain intact.
- One cleanly built candidate UF2 and its exact hash are ready for hardware testing.

