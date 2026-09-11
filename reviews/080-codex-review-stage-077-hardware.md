# Stage 77 Hardware Review: Standard symbol registration boundary

Date: 2026-09-11

## Verdict

Stage 77 is accepted as a successful diagnostic step. The fine-grained telemetry identifies `register_basic_functions_symbols()` as the exact operation requesting the failing 16 KiB allocation.

PHP startup and `MICROPHP_RUNTIME_OK` are not yet reached.

The raw transcript is preserved as `reviews/079-stage-077-raw-serial.log`.

Flashed UF2 SHA-256:

`f28e425edde2f7efd90ba98dc795cae8390624eefb1669d5d7f4c559de1df71d`

## Hardware result

The five existing runtime selections behaved as expected. Standard MINIT then produced:

- before `basic_globals_ctor`: 405,300 bytes used, 16,384 bytes remaining
- after `basic_globals_ctor`: 405,300 bytes used, delta 0
- before `register_basic_functions_symbols`: 405,300 bytes used
- no matching after marker
- `malloc 16384 failed to allocate memory`

Therefore `register_basic_functions_symbols(module_number)` is the proven boundary. No later class, standard submodule, or URL-wrapper registration ran in this image.

## Scope finding

`register_basic_functions_symbols()` is the generated bulk registration routine for ext/standard's userland constants. It registers large families including extraction/sorting modes, count modes, assertion flags, URL parts, mathematical constants, crypt capabilities, HTML flags, image types, info/credits flags, locale values, string/path flags, and others.

The embedded validation script references none of these constants. Its only ext/standard calls are `count([1, 2, 3])` with the default mode and `strtoupper('microphp')`. Their C implementations do not require the corresponding userland constants to be present in the global constant table.

The next experiment may therefore omit this one bulk symbol-registration call. Do not yet remove any class, submodule MINIT, or stream wrapper: the retained standard telemetry must expose the next boundary.

## Next instruction for Claude Code

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS` around the single call to:

`register_basic_functions_symbols(module_number);`

When the flag is active:

1. Do not call the generated bulk symbol-registration function.
2. Emit a clear heap marker such as `standard MINIT: skipped register_basic_functions_symbols (diagnostic)`.
3. Continue immediately with `register_class___PHP_Incomplete_Class()` and the rest of the unchanged standard MINIT.
4. Keep the generated registration function itself and all standard source compiled in this diagnostic stage unless normal section garbage collection removes unreachable code.
5. Do not curate or add any individual standard constants in this stage; the validation script requires none.
6. Do not remove or bypass any class registration, standard submodule, URL wrapper, or other module in the same stage.
7. Keep the detailed standard-MINIT telemetry active so the next hardware run identifies the following boundary.

Build the next candidate with seven switches: the existing six plus `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1`.

Before handing the work back:

1. Audit the embedded script and both retained standard functions for reliance on registered userland constants, and document the result.
2. Apply every patch to a clean pinned PHP 8.5 tree.
3. Build diagnostics-off and seven-flag candidates.
4. Confirm all seven flags in actual compiler commands and zero unresolved final ELF symbols.
5. Verify the diagnostics-off call remains unchanged.
6. Record ELF/UF2 sizes and UF2 SHA-256.
7. Do not claim runtime success before hardware validation.

The next hardware run should show the skip marker and then either advance through later standard MINIT steps or expose a new exact boundary. Record all completed step deltas before selecting another reduction.
