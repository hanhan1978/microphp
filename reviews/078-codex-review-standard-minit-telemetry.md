# Stage 77 Codex Review: Standard MINIT telemetry

Date: 2026-09-11

## Verdict

Accepted for hardware validation.

Commit `3e5a265` implements the requested measurement-only standard-MINIT telemetry. No blocking code or build defect was found.

## What was checked

- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` is off by default.
- The diagnostic brackets basic globals, standard symbols, all three explicit class-registration groups, every `BASIC_MINIT_SUBMODULE` call, and each URL wrapper registration.
- The submodule macro preserves the original synchronous `return FAILURE` behavior. Its after marker is reached only after successful submodule initialization.
- Diagnostic labels use string literals or a fixed 96-byte stack buffer and do not allocate from the PHP heap.
- No standard startup operation was removed, bypassed, or reordered.
- The diagnostics-off macro and MINIT behavior remain unchanged.
- The five prior candidate switches and generic telemetry remain active.
- `git show --check 3e5a265` is clean.

## Independent build

All 28 patches were applied to a clean pinned PHP 8.5 tree. A complete build succeeded with the five existing candidate switches plus:

`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1`

All six switches appeared in the actual `ext/standard/basic_functions.c` compiler invocation. The PHP embed library and Pico 2 W firmware linked successfully. The final ELF contains no unresolved symbols and retains the allocator/heap telemetry symbols.

Independent ELF size, matching the Stage 77 report exactly:

- text: 2,359,252 bytes
- data: 0 bytes
- bss: 93,636 bytes
- total: 2,452,888 bytes

Independent UF2 SHA-256:

`f28e425edde2f7efd90ba98dc795cae8390624eefb1669d5d7f4c559de1df71d`

The Stage 77 report records a different UF2 hash despite the exact same ELF size. This is another instance of the known firmware reproducibility issue. Use the independent hash above for the hardware run.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript.

Confirm the existing omission markers and module readings, then identify:

1. The final `standard MINIT: before ...` marker without a matching after marker.
2. Every completed standard step and its heap delta.
3. The exact allocation failure following the last marker.
4. Any progress into request startup or script evaluation if standard unexpectedly completes.

Preserve the raw transcript under `reviews/` and summarize standard's readings in a table. Do not change runtime behavior in the evidence commit.

The next implementation should target only the operation proven responsible by this hardware transcript. If the full runtime succeeds, stop feature reduction and move to maintained build configuration and telemetry cleanup.
