# Stage 81 Codex Review: Standard symbol-registration skip

Date: 2026-09-11

## Verdict

Accepted for hardware validation.

Commit `50cddba` implements the requested isolated skip of ext/standard's generated bulk userland-symbol registration. No blocking code or build defect was found.

## What was checked

- `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS` is off by default.
- Only the call to `register_basic_functions_symbols(module_number)` is skipped under the diagnostic.
- The skip produces an explicit heap marker and execution continues into the unchanged class and submodule initialization sequence.
- The diagnostics-off call and surrounding detailed telemetry remain intact.
- `count()` uses compile-time C mode values and `strtoupper()` needs no registered standard constant.
- The embedded validation script references no ext/standard userland constant.
- No class, standard submodule, URL wrapper, or other internal module was removed or bypassed.
- `git show --check 50cddba` is clean.

## Independent build

All 29 patches were applied to a clean pinned PHP 8.5 tree. A complete build succeeded with the six prior switches plus:

`MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1`

All seven switches appeared in the actual `ext/standard/basic_functions.c` compiler invocation. The PHP embed library and Pico 2 W firmware linked successfully. The final ELF has no unresolved symbols and retains the allocator/heap telemetry symbols.

Independent ELF size, matching the Stage 81 report exactly:

- text: 2,351,516 bytes
- data: 0 bytes
- bss: 93,636 bytes
- total: 2,445,152 bytes

Independent UF2 SHA-256:

`7b53c4efa559b1e9d5ea5eb6a59605dc35507742f1265b7f660fbacf5aa7be9b`

The Stage 81 report records a different UF2 hash despite the identical ELF size. Use the independently verified hash above for this hardware run. Firmware reproducibility remains separate technical debt.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript.

Confirm:

1. The standard-symbol skip marker appears after `basic_globals_ctor`.
2. Every subsequent standard-MINIT before/after marker and its heap delta.
3. Whether standard MINIT and overall module startup complete.
4. Whether request startup and embedded-script evaluation begin.
5. Every PHP check result and the exact final runtime marker if reached.

Preserve the raw transcript under `reviews/`. If a new boundary appears, record the exact last before marker, allocation failure, and heap reading without making another runtime change in the evidence commit.

The next implementation must target only the operation proven by this hardware run. If `MICROPHP_RUNTIME_OK` appears, stop feature reduction and proceed to maintained build configuration and diagnostic cleanup.
