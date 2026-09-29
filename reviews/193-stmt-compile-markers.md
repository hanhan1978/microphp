# Stage 193 (reviews/192 next stage) — allocation-free statement/echo compilation boundary markers

Date: 2026-09-29

Status: `patches/053-stmt-compile-markers.patch` (new, `php-src`) adds
`MICROPHP_DIAG_STMT_COMPILE_MARKERS`, a new off-by-default,
**marker-only** diagnostic (no memory-size change) in
`Zend/zend_compile.c`, bracketing `zend_compile_top_stmt()`'s
ordinary-statement `zend_compile_stmt(ast)` call
(`MP:CTS:STMT:B`/`MP:CTS:STMT:A`) and, inside `zend_compile_echo()`,
`zend_compile_expr()` (`MP:CE:EXPR:B`/`MP:CE:EXPR:A`) and the point
immediately after `zend_emit_op()` (`MP:CE:EMIT:A`) — five new
allocation-free `microphp_compact_marker()` calls in total. No
compiler arena, VM stack, AST arena, object store, symbol table,
embedded script, module set, heap boundary, or linker layout is
modified. The candidate (all twenty-eight Stage 189 flags plus this
new one, twenty-nine total) builds cleanly with zero unresolved
symbols; the ELF carries all twenty-nine macros, all five new marker
strings exactly once each, and every previously-established marker
(thirty `MP:*` strings total). **Per reviews/192's explicit
instruction, no hardware flash was performed in this implementation
stage.**

## Result

- `Zend/zend_compile.c`'s `zend_compile_echo()`: a self-sufficient
  `extern void microphp_compact_marker(const char *marker);`
  declaration (this function is a separate scope from
  `zend_compile_top_stmt()`'s own declaration further down the file),
  then `MP:CE:EXPR:B` immediately before, and `MP:CE:EXPR:A`
  immediately after, the existing `zend_compile_expr(&expr_node,
  expr_ast)` call; then (after the existing, unchanged `opline =
  zend_emit_op(NULL, ZEND_ECHO, &expr_node, NULL);` call)
  `MP:CE:EMIT:A`. The trailing `opline->extended_value = 0;` statement
  is common to both branches and untouched.
- `Zend/zend_compile.c`'s `zend_compile_top_stmt()`: in the
  ordinary-statement `else` branch only, `MP:CTS:STMT:B` immediately
  before, and `MP:CTS:STMT:A` immediately after, the existing
  `zend_compile_stmt(ast)` call. The preceding `ZEND_AST_STMT_LIST`
  recursion, the `FUNC_DECL`/`CLASS` branches, and the trailing
  `zend_verify_namespace()` call are untouched.
- All fifty-three patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-nine-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 189's hardware
  localization (the failure inside `zend_compile_top_stmt()`'s
  `zend_compile_stmt()` call, after parsing and op-array
  initialization both completed) and this stage, and its
  patch-count/list bullet updated from 52 to 53 patches (thirty-five
  temporary diagnostic patches, `patches/019`-`053`).

## Starting point

`reviews/190-...` (approval) accepted Stage 189 (the `zend_compile()`
boundary markers, patches/052) for hardware validation.
`reviews/192-codex-review-stage-189-hardware.md` reported the real
hardware transcript (`reviews/191-stage-189-raw-serial.log`, 158
lines): the 1 KiB compiler arena, 1 KiB VM stack, 1 KiB AST arena,
full RINIT, and entry into script compilation all succeeded again.
The final new marker sequence was `MP:ZC:AST`, `MP:ZC:PARSE:B`,
`MP:ZC:PARSE:A`, `MP:ZC:OPARR:B`, `MP:ZC:OPARR:A`, `MP:ZC:STMT:B`,
then `malloc 32768 failed to allocate memory` and panic.
`MP:ZC:STMT:A` and `MICROPHP_RUNTIME_OK` did not appear. Therefore
parsing and initial op-array allocation completed, and the failing
allocation is inside `zend_compile_top_stmt(CG(ast))` — specifically
its `zend_compile_stmt(ast)` call for this project's 77-byte
echo-expression validation script.

Source inspection in the review found `zend_compile_top_stmt()`
dispatches an ordinary statement to `zend_compile_stmt()`, which for
an echo statement reaches `zend_compile_echo()`, whose
`zend_compile_expr(&expr_node, expr_ast)` call compiles the echo's
expression and whose `zend_emit_op(NULL, ZEND_ECHO, &expr_node,
NULL)` call emits the `ECHO` opcode. The current markers did not
distinguish these steps, and reviews/192 explicitly directed adding
boundary markers to distinguish them rather than attributing the
32 KiB request to any one of them before it is measured.

## Verification performed this stage

- Rebuilt the candidate (fifty-three patches applied, the twenty-eight
  Stage 189 flags plus `MICROPHP_DIAG_STMT_COMPILE_MARKERS`, via
  `MICROPHP_DIAG_CFLAGS`, with both `prepare-php` and the `php` build
  stage's `docker compose run` given `-e MICROPHP_DIAG_CFLAGS=...`
  explicitly) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly twenty-nine
  `-DMICROPHP_DIAG_*` definitions.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes.
- Confirmed via `strings` on the final ELF that all five new marker
  strings (`MP:CE:EXPR:B`, `MP:CE:EXPR:A`, `MP:CE:EMIT:A`,
  `MP:CTS:STMT:B`, `MP:CTS:STMT:A`) each appear **exactly once**;
  thirty `MP:*` strings total are present (twenty-five
  previously-established plus these five).
- FLASH `text` 2,321,308 bytes / `bss` 93,460 bytes (dec 2,414,768, hex
  `0x24d8b0`) — 120 bytes larger than Stage 189's own candidate
  (2,321,188 bytes), consistent with five new allocation-free marker
  call sites and their short strings.
- `microphp.uf2`: size `4,635,136` bytes (unchanged from Stage 189's);
  SHA-256 (64 hex characters, verified via `awk '{print length($1)}'`
  on the raw `sha256sum` output before transcribing):
  `a091506c4e9375b50e89da101b345c91aa9e05479277db5425b58055722a6b37`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every insertion in `patches/053`'s diff is a pure guarded
  marker call between unchanged statements; no existing statement is
  deleted, reordered, or has its semantics altered; no existing
  condition is changed. With `MICROPHP_DIAG_STMT_COMPILE_MARKERS`
  undefined, this file is byte-for-byte identical to its
  pre-patches/053 state.

## Chosen change

`patches/053-stmt-compile-markers.patch`, one file
(`Zend/zend_compile.c`): adds five fixed, allocation-free
`microphp_compact_marker()` calls bracketing the ordinary-statement
dispatch in `zend_compile_top_stmt()` and expression compilation plus
opcode emission in `zend_compile_echo()`. Introduces no new reporter,
no memory-size change, and no reordering of any existing operation.

## Patch dependencies

Layered on top of `patches/001`-`052` (all kept active, unchanged).
First patch to touch `zend_compile_echo()` and `zend_compile_top_stmt()`
specifically, though other patches (`patches/034`, `035`, `050`)
already touch other regions of `Zend/zend_compile.c` — confirmed by
`patch --fuzz=0` applying all fifty-three patches cleanly in sequence
with no fuzz or offset warnings.

## Scope limits observed

Per reviews/192's explicit prohibitions: the compiler arena
(patches/034/050), VM stack (patches/044/051), AST arena
(patches/049), object store, symbol table, the embedded script,
module set, heap boundary, and linker layout are all unmodified; no
32 KiB allocation was shrunk before its exact path is known; no marker
allocates or performs formatted heap-report/allocator logging in the
hot path. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/192's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture transcript, and use the new marker
sequence to distinguish a failure before reaching
`zend_compile_echo()` (i.e. inside `MP:CTS:STMT:B`...`MP:CTS:STMT:A`
but before `MP:CE:EXPR:B`), inside expression compilation
(`MP:CE:EXPR:B`...`MP:CE:EXPR:A`), or during/after opcode emission
(after `MP:CE:EXPR:A`, around `MP:CE:EMIT:A`). Use that result to
choose the next source inspection rather than assuming a 32 KiB
initial buffer can be reduced safely.
