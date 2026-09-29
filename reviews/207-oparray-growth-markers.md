# Stage 207 (reviews/206 next stage) — allocation-free true-arm opcode-emission boundary markers

Date: 2026-09-29

Status: `patches/056-oparray-growth-markers.patch` (new, `php-src`)
adds `MICROPHP_DIAG_OPARRAY_GROWTH_MARKERS`, a new off-by-default,
**marker-only** diagnostic (no memory-size or growth-policy change) in
`Zend/zend_compile.c`. `get_next_op()` gets markers
(`MP:GNO:GROW:B`/`MP:GNO:GROW:A`) bracketing its `erealloc()` call, but
only inside the branch where the opcode-array growth condition is
actually taken. `zend_emit_op_tmp()` gets four markers
(`MP:EOT:B`, `MP:EOT:GETOP:A`, `MP:EOT:OPERANDS:A`, `MP:EOT:A`) scoped
to `opcode == ZEND_QM_ASSIGN` only, since this function has many
other, unrelated callers. No compiler arena, opcode-array growth
policy, VM stack, AST arena, object store, symbol table, embedded
script, module set, heap boundary, or linker layout is modified. The
candidate (all thirty-one Stage 203 flags plus this new one,
thirty-two total) builds cleanly with zero unresolved symbols; the ELF
carries all thirty-two macros, all six new marker strings exactly once
each, and every previously-established marker (forty-seven `MP:*`
strings total). **Per reviews/206's explicit instruction, no hardware
flash was performed in this implementation stage.**

## Result

- `Zend/zend_compile.c`'s `get_next_op()`: inside the existing `if
  (UNEXPECTED(next_op_num >= CG(context).opcodes_size)) { ... }`
  growth branch, the existing `op_array->opcodes = erealloc(...)`
  statement is wrapped in `#ifdef
  MICROPHP_DIAG_OPARRAY_GROWTH_MARKERS / #else / #endif`. Under the
  diagnostic, a self-sufficient extern declaration is followed by
  `MP:GNO:GROW:B`, the unchanged `erealloc()` call, then
  `MP:GNO:GROW:A`; under `#else`, the original `erealloc()` call is
  byte-for-byte unchanged. The `CG(context).opcodes_size *= 4;` size
  computation immediately above and the rest of the function are
  untouched.
- `Zend/zend_compile.c`'s `zend_emit_op_tmp()`: a self-sufficient
  extern declaration plus a guarded local `bool
  microphp_diag_is_qm_assign = (opcode == ZEND_QM_ASSIGN);` at
  function entry, then four guarded, `ZEND_QM_ASSIGN`-scoped marker
  calls inserted between unchanged statements: `MP:EOT:B` before the
  existing `zend_op *opline = get_next_op();` call, `MP:EOT:GETOP:A`
  immediately after it, `MP:EOT:OPERANDS:A` after the existing op1/op2
  `SET_NODE` blocks, and `MP:EOT:A` after the existing `if (result) {
  zend_make_tmp_result(result, opline); }` block, immediately before
  the unchanged `return opline;` statement.
- All fifty-six patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current thirty-two-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 203's hardware
  result (the failure localized inside the true-arm
  `zend_emit_op_tmp()` call itself, requiring a repeat hardware
  capture) and this stage, and its patch-count/list bullet updated
  from 55 to 56 patches (thirty-eight temporary diagnostic patches,
  `patches/019`-`056`).

## Starting point

`reviews/204-...` (approval) accepted Stage 203 (the conditional
true/false-arm boundary markers, patches/055) for hardware validation.
`reviews/206-codex-review-stage-203-hardware.md` reported the real
hardware transcript (`reviews/205-stage-203-repeat-raw-serial.log`, a
repeat capture after an incomplete first attempt): `MP:CEX:B`,
`MP:CC:B`, `MP:CC:COND:A`, `MP:CC:JMPZ:A`, and `MP:CC:TRUE:A` all
appeared, then `malloc 32768 failed to allocate memory` and panic.
`MP:CC:TRUEOP:A` (patches/055) did not appear. Since `MP:CC:TRUE:A`
follows `zend_compile_expr(&true_node, true_ast)` and `MP:CC:TRUEOP:A`
follows `zend_emit_op_tmp(result, ZEND_QM_ASSIGN, &true_node, NULL)`,
this meant that call did not return before the allocation failure; the
later jump, target, and false-arm steps were not reached.

Source inspection in the review found `zend_emit_op_tmp()` begins with
`get_next_op()`, which can grow the opcode array through `erealloc()`
when `next_op_num >= CG(context).opcodes_size` — but the hardware
trace did not yet prove this growth is the failing allocation, and
reviews/206 explicitly declined to infer that the compiler arena or
the PHP script must be reduced from the 32 KiB size alone. It directed
splitting both functions with allocation-free boundary markers first.

## Verification performed this stage

- Rebuilt the candidate (fifty-six patches applied, the thirty-one
  Stage 203 flags plus `MICROPHP_DIAG_OPARRAY_GROWTH_MARKERS`, via
  `MICROPHP_DIAG_CFLAGS`, with both `prepare-php` and the `php` build
  stage's `docker compose run` given `-e MICROPHP_DIAG_CFLAGS=...`
  explicitly) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly thirty-two
  `-DMICROPHP_DIAG_*` definitions.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes.
- Confirmed via `strings` on the final ELF that all six new marker
  strings (`MP:GNO:GROW:B`, `MP:GNO:GROW:A`, `MP:EOT:B`,
  `MP:EOT:GETOP:A`, `MP:EOT:OPERANDS:A`, `MP:EOT:A`) each appear
  **exactly once**; forty-seven `MP:*` strings total are present
  (forty-one previously-established plus these six).
- FLASH `text` 2,321,812 bytes / `bss` 93,464 bytes (dec 2,415,276, hex
  `0x24daac`) — 168 bytes larger than Stage 203's own candidate
  (2,321,644 bytes), consistent with six new allocation-free marker
  call sites, one new local `bool`, and their short strings.
- `microphp.uf2`: size `4,636,160` bytes (unchanged from Stage 203's,
  consistent with the size delta not crossing a flash-page boundary);
  SHA-256 (64 hex characters, verified via `awk '{print length($1)}'`
  on the raw `sha256sum` output before transcribing):
  `121e97a3c8805c5e2587298bdd5bf105c0ff28f3861e5b21d391d10123a236e1`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. `get_next_op()`'s functional-path hunk is a pure
  `#ifdef`/`#else`/`#endif` wrap around one pre-existing statement,
  with that statement preserved verbatim in `#else`; every other
  insertion is a pure guarded marker call between unchanged statements.
  No existing statement is deleted, reordered, or has its semantics
  altered; no existing condition is changed. With
  `MICROPHP_DIAG_OPARRAY_GROWTH_MARKERS` undefined, this file is
  byte-for-byte identical to its pre-patches/056 state.

## Chosen change

`patches/056-oparray-growth-markers.patch`, one file
(`Zend/zend_compile.c`): adds six fixed, allocation-free
`microphp_compact_marker()` calls — a guarded pair around
`get_next_op()`'s opcode-array-growth `erealloc()` call (only when
that branch is taken), and four `ZEND_QM_ASSIGN`-scoped markers
splitting `zend_emit_op_tmp()` into its `get_next_op()`, operand
assignment, and result/return intervals. Introduces no new reporter,
no memory-size or growth-policy change, and no reordering of any
existing operation. As documented in the patch itself, the growth
condition `next_op_num >= CG(context).opcodes_size` fires exactly when
the op-array has filled its current allocation and must quadruple its
capacity (`CG(context).opcodes_size *= 4`, computed immediately before
the bracketed `erealloc()` call) — this patch does not itself
determine or claim what that computed byte count is on this
build/target, leaving that to the next hardware trace as reviews/206
directed.

## Patch dependencies

Layered on top of `patches/001`-`055` (all kept active, unchanged).
First patch to touch `get_next_op()` and `zend_emit_op_tmp()`
specifically, though other patches already touch other regions of
`Zend/zend_compile.c` — confirmed by `patch --fuzz=0` applying all
fifty-six patches cleanly in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/206's explicit prohibitions: the compiler arena,
opcode-array growth policy, VM stack, AST arena, object store, symbol
table, the embedded script, module set, heap boundary, and linker
layout are all unmodified; no allocation-size or growth-policy change
was made; no heap-allocating logging was added in either function; the
32 KiB failure's caller was not assumed or claimed before hardware
confirms it. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/206's expected hardware discriminator: flash the
candidate UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged
serial reader already active, capture transcript, and check whether
`MP:GNO:GROW:B` appears without a following `MP:GNO:GROW:A` — if so,
the opcode-array-growth `erealloc()` inside `get_next_op()` is the
failing call. Otherwise, use `MP:EOT:B`, `MP:EOT:GETOP:A`,
`MP:EOT:OPERANDS:A`, and `MP:EOT:A` to localize the failure to one of
`zend_emit_op_tmp()`'s remaining intervals before proposing any
allocation-size or growth-policy change.
