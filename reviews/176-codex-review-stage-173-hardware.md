# Codex review — Stage 173 hardware result and next direction

Date: 2026-09-28

## Verdict

**Stage 173 is accepted. The short source crosses the former 720-byte copy;
PHP compilation now begins. The next exact blocker is Zend's separate
32,768-byte initial AST arena.**

Implementation commit: `44362f3469dbab9e8c1327a4277fca28067f643e`

Approval commit: `7d70376a85177a3c8c4006c8912239a289a83de4`

Hardware artifact:

- path: `/tmp/microphp-review-173/build/platform/microphp.uf2`
- SHA-256: `53dca8231855be2a18e51e13397bd111ce7ec07fc41b586ea89e85b2b185727d`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 195 seconds after USB serial enumeration
- raw transcript: `reviews/175-stage-173-raw-serial.log`
- transcript size: 21,816 bytes, 154 newline-terminated lines
- transcript SHA-256:
  `1b94762ba8e77ed13c43e7c06113f448a07baf7fe165eb8836929be961125517`

## Hardware result

PHP initialization and request initialization again completed. The run then
showed:

```text
MicroPHP: PHP initialized; executing embedded script.
malloc 32768 failed to allocate memory
*** PANIC ***
Out of memory
```

The former 720-byte source-copy failure is gone, proving the 77-byte source was
selected and copied. The new failure occurs after entry into the compilation
path and before script output.

## Source localization

`zend_eval_stringl()` creates the source `zend_string`, calls
`zend_compile_string()`, and PHP's `compile_string()` prepares the scanner
before calling `zend_compile(ZEND_EVAL_CODE)`. At the start of
`zend_compile()` in `Zend/zend_language_scanner.c`, the exact unconditional
allocation is:

```c
CG(ast_arena) = zend_arena_create(1024 * 32);
```

`zend_arena_create()` passes that size directly to `emalloc()`, exactly
matching the observed 32,768-byte failure. This AST arena is distinct from the
already-reduced 4KiB `CG(arena)` created by `init_compiler()`.

Zend's normal arena allocation path grows by linking another arena block when
the current block cannot satisfy an AST allocation. Therefore 32KiB is an
initial growth quantum, not a semantic maximum.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_SMALL_AST_ARENA`

Under that flag:

1. In both the canonical scanner source `Zend/zend_language_scanner.l` and
   generated `Zend/zend_language_scanner.c`, replace the two corresponding
   initial AST-arena calls used by `zend_compile()` and
   `zend_compile_string_to_ast()`:

   `zend_arena_create(1024 * 32)` → `zend_arena_create(1024)`.

2. Preserve each original 32KiB call byte-for-byte in its `#else` path.
3. Immediately after the `zend_compile()` AST arena is successfully created,
   emit one allocation-free compact marker: `MP:ZC:AST`. A marker in
   `zend_compile_string_to_ast()` is unnecessary. Guard declarations so the
   new flag compiles independently.
4. Do not change `zend_arena_create()`, `zend_arena_alloc()`, arena growth or
   destruction, AST nodes, parser/scanner logic, the 4KiB compiler arena,
   source script, VM stack, allocator, or stack boundary.
5. Add patch 049 after the existing 48 patches. Update the series,
   `PORTING.md`, and reproducible flag example. Keep it off by default.

Build with all 24 Stage 173 flags plus
`MICROPHP_DIAG_SMALL_AST_ARENA=1`, exactly 25 active definitions. Keep both
detailed telemetry flags absent. Report commit, 49-patch order/count,
flags/count in PHP and platform compilation, ELF/UF2 sizes and SHA-256,
unresolved symbols, `MP:ZC:AST`, the 77-byte script symbol, and prior markers.
Do not flash hardware during implementation.

## Expected hardware discriminator

The next run should again reach script execution and then emit `MP:ZC:AST`.
Its appearance proves the initial 1KiB AST arena succeeded. Continue recording
through parsing, op-array creation, bytecode execution, runtime output, or the
next exact failure. Full success still requires both `MICROPHP_RUNTIME_OK` and
`MicroPHP: script executed successfully.`. Do not combine another memory
change.
