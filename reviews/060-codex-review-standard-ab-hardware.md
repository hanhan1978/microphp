# Codex review: Stage 58 hardware A/B result

Date: 2026-09-11

## Verdict

**Stage 58 hardware verification accepted.** The diagnostic recovered enough heap for every mandatory Core class to register. It also exposed the next runtime boundary at the `date` module's MINIT.

## Artifact and evidence

- Board: Raspberry Pi Pico 2 W, serial `74CBADE893B9FB1E`
- Flashed diagnostic UF2 SHA-256: `01600ba59f267b640b33e80acc7b634eb985d0f2dad7137fe209b2a79107bdb5`
- Diagnostic: `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS=1`
- Raw transcript: `reviews/060-stage-058-raw-serial.log`

## Ini interval result

| Operation | Start used | End used | Program-break growth |
|---|---:|---:|---:|
| `php_init_config()` | 159,324 | 159,324 | 0 |
| PHP core ini entries | 159,324 | 237,148 | **77,824** |
| Zend standard ini entries | 237,148 | 306,780 | **69,632** |

`php_init_config()` is not responsible for the previous 147,456-byte interval. Both persistent ini registries are large contributors. The PHP core registration includes a 69,632-byte `_sbrk` request; Zend registration adds another 69,632 bytes.

These figures are newlib program-break growth and include allocator chunking. They are still definitive evidence that the two ini-registration calls together move the high-water mark by 147,456 bytes in this boot.

## Standard A/B result

Stage 55 baseline after internal-extension registration:

```text
used=392796 remaining_to_stack_limit=28672 sbrk_calls=39
```

Stage 58 with the standard PHP function table skipped:

```text
used=306780 remaining_to_stack_limit=114688 sbrk_calls=18
```

The diagnostic recovers **86,016 bytes** and avoids 21 `_sbrk` calls relative to the baseline. This exactly matches the growth previously observed in the interval ending with standard registration. The A/B result makes the standard function table a proven dominant target for curation.

## New runtime boundary

With 114,688 bytes available at Core MINIT entry, every Core registration completes:

- interfaces: +12,288 bytes
- default exceptions: +32,768 bytes
- iterator wrapper: no program-break growth
- Closure: no program-break growth
- Generator: +8,192 bytes
- WeakReference: no program-break growth
- Attribute: +12,288 bytes
- enums: +4,096 bytes
- `stdClass`: no program-break growth

Core ends at `used=376412`, leaving **45,056 bytes**. The transcript then reports:

```text
MicroPHP: MINIT: module 'Core' completed.
MicroPHP: MINIT: module 'date' starting...
```

No completion marker follows. The next boundary is therefore inside date MINIT. The all-standard-functions skip remains diagnostic only; the current script would later require at least `strtoupper()` and `count()`.

## Direction for the next stage

Move from all-or-nothing diagnostics toward the smallest bootable module and function surface.

1. Keep Core exceptions and all Core default classes intact.
2. Add heap reports around the generic module MINIT call so the before value is available for every module, not only Core. Retain failure-only malloc reporting.
3. Inspect date MINIT and its persistent allocations. Since the initial product requires no date/time API, add an off-by-default diagnostic that omits the date module from internal module registration while leaving the source/link configuration reversible. Verify whether any engine or retained module requires date symbols or module globals at startup.
4. Audit the remaining internal modules (`pcre`, `hash`, `json`, `random`, `Reflection`, `SPL`, `standard`, `uri`) and define a target-specific diagnostic allowlist. Start from Core plus modules required by actual engine dependencies. Keep C implementations linked when core code calls them directly; module registration and PHP-visible functions are separate decisions.
5. Replace the all-standard-functions skip with a curated diagnostic function table. At minimum retain `strtoupper()` and `count()` for the current script. Include any functions required by PHP-visible startup behavior, and document each retained entry. Keep the standard module's MINIT/RINIT and internal C APIs.
6. Measure the curated standard table against the 86,016-byte full-table cost. The target needs enough remaining heap for all Core classes, retained module MINITs, request startup, parsing, bytecode, and script values; merely reaching the next module is insufficient.
7. Analyze the PHP and Zend ini tables for a fixed embedded profile. Propose a curated set with explicit initialization of required globals and preserve directives actually read during startup. Do not simply skip both registries: first map every retained directive to its consumer/default and add a diagnostic switch.
8. Clean-build all diagnostic variants, verify zero unresolved symbols, and select one candidate combining:
   - date omitted if dependency checks pass;
   - curated standard functions;
   - no speculative removal of mandatory engine state;
   - ini behavior unchanged for this next candidate unless the curated ini design is complete.
9. Record the exact candidate UF2 hash and prepare it for the next hardware run.

## Acceptance criteria

- Date omission is reversible and backed by dependency/link evidence.
- The standard function table is explicitly curated and includes the current script's required functions.
- Core and standard lifecycle behavior remains present.
- The candidate links with zero unresolved symbols.
- Expected recovered heap is calculated from the measured 86,016-byte baseline.
- Ini curation, if implemented, preserves required defaults explicitly.
- One candidate UF2 is ready for hardware execution toward `MICROPHP_RUNTIME_OK`.

