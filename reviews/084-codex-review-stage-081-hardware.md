# Stage 81 Hardware Review: Standard MINIT advances to user filters

Date: 2026-09-11

## Verdict

Stage 81 is accepted. The independently verified firmware was flashed to the Raspberry Pi Pico 2 W, and the diagnostic behaved as intended. The run establishes a new, reproducible memory boundary inside ext/standard.

## Hardware evidence

The complete 102-line transcript is preserved in `reviews/083-stage-081-raw-serial.log`.

- The standard-symbol registration skip marker appeared after `basic_globals_ctor`.
- Startup continued through the standard classes and the `var`, `file`, `browscap`, and `standard_filters` submodules.
- `register_class___PHP_Incomplete_Class` consumed one 4 KiB heap page.
- `register_class_RoundingMode` consumed one 4 KiB heap page.
- `BASIC_MINIT_SUBMODULE(file)` consumed two 4 KiB heap pages, reducing reported headroom from 8,192 bytes to zero.
- `browscap` and `standard_filters` completed without another heap-page allocation.
- The next operation, `BASIC_MINIT_SUBMODULE(user_filters)`, attempted a 32-byte allocation and failed because the heap break had already reached `0x20080000`.
- Standard MINIT, request startup, and the embedded PHP script were therefore not reached.

The exact terminal sequence is:

```text
MicroPHP: HEAP[standard MINIT: before file]: ... remaining_to_stack_limit=8192 ...
MicroPHP: HEAP[standard MINIT: after file]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before user_filters]: ... remaining_to_stack_limit=0 ...
malloc 32 failed to allocate memory
*** PANIC ***
Out
```

## Interpretation

The failure is no longer in bulk standard-symbol registration. The immediate failed allocation belongs to `user_filters`, but merely skipping that call would leave zero bytes of reported headroom and would only move the failure to the next allocator request.

The `file` submodule is the smallest currently measured optional unit that recovers useful headroom: its MINIT costs exactly 8 KiB in this run. File and stream-facing PHP functionality is outside the current minimum script, which only requires `count()` and `strtoupper()`. Omitting this initialization is also consistent with the current no-filesystem milestone.

`PHP_MSHUTDOWN_FUNCTION(basic)` unconditionally invokes `BASIC_MSHUTDOWN_SUBMODULE(file)`, so the diagnostic must keep the MINIT/MSHUTDOWN pair consistent.

## Next instruction: reversible file-submodule lifecycle omission

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE` in the existing ext/standard patch. When enabled:

1. Skip only `BASIC_MINIT_SUBMODULE(file)` in `PHP_MINIT_FUNCTION(basic)`.
2. Skip its matching `BASIC_MSHUTDOWN_SUBMODULE(file)` in `PHP_MSHUTDOWN_FUNCTION(basic)`.
3. Emit explicit diagnostic markers for both skipped lifecycle calls. Keep the existing before/after heap markers around the MINIT location so the hardware transcript remains easy to compare.
4. Do not remove file-related source files, alter the curated function table, skip `user_filters`, or change any other standard submodule in this stage.
5. Keep behavior byte-for-byte equivalent when the switch is disabled.
6. Add a source-level verification that both sides of the lifecycle pair are guarded by the same switch and that unrelated standard lifecycle calls remain present.
7. Build from a clean pinned PHP 8.5 tree with the previous seven diagnostic switches plus the new switch. Record the actual compiler definitions, ELF size, unresolved-symbol check, and UF2 SHA-256.

Do not flash hardware in the implementation stage. Commit the implementation, tests, build evidence, and a short Stage 85 report. The following review will independently rebuild it before the next Pico run.
