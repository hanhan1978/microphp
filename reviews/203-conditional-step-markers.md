# Stage 203 (reviews/202 next stage) — allocation-free conditional true/false-arm boundary markers

Date: 2026-09-29

Status: `patches/055-conditional-step-markers.patch` (new, `php-src`)
adds `MICROPHP_DIAG_CONDITIONAL_STEP_MARKERS`, a new off-by-default,
**marker-only** diagnostic (no memory-size change) in
`Zend/zend_compile.c`'s `zend_compile_conditional()`, adding four
allocation-free markers (`MP:CC:TRUEOP:A`, `MP:CC:JMP:A`,
`MP:CC:TARGET:A`, `MP:CC:FALSE:B`) to split the interval between the
existing `MP:CC:TRUE:A` and `MP:CC:FALSE:A` markers (patches/054) into
its four constituent operations. No compiler arena, VM stack, AST
arena, object store, symbol table, embedded script, module set, heap
boundary, or linker layout is modified; no 32 KiB allocation is
reduced or bypassed. The candidate (all thirty Stage 198 flags plus
this new one, thirty-one total) builds cleanly with zero unresolved
symbols; the ELF carries all thirty-one macros, all four new marker
strings exactly once each, and every previously-established marker
(forty-one `MP:*` strings total). **Per reviews/202's explicit
instruction, no hardware flash was performed in this implementation
stage.**

## Result

- `Zend/zend_compile.c`'s `zend_compile_conditional()`:
  `microphp_compact_marker("MP:CC:TRUEOP:A")` immediately after the
  existing `zend_emit_op_tmp(result, ZEND_QM_ASSIGN, &true_node,
  NULL);` call, with a self-sufficient extern declaration (a separate
  diagnostic flag from `MICROPHP_DIAG_EXPR_COMPILE_MARKERS`,
  patches/054, whose own declaration further up this function is not
  visible unless that flag is also set); `MP:CC:JMP:A` immediately
  after the existing `opnum_jmp = zend_emit_jump(0);` call;
  `MP:CC:TARGET:A` immediately after the existing
  `zend_update_jump_target_to_next(opnum_jmpz);` call; and
  `MP:CC:FALSE:B` immediately before the existing
  `zend_compile_expr(&false_node, false_ast);` call. The existing
  `MP:CC:FALSE:A` marker (patches/054), guarded by
  `MICROPHP_DIAG_EXPR_COMPILE_MARKERS`, remains immediately after that
  call, byte-for-byte unchanged.
- All fifty-five patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current thirty-one-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 198's hardware
  result (the failure localized to the interval between the true-arm
  expression and the false-arm marker, requiring a repeat hardware
  capture after an incomplete first one) and this stage, and its
  patch-count/list bullet updated from 54 to 55 patches (thirty-seven
  temporary diagnostic patches, `patches/019`-`055`).

## Starting point

`reviews/199-...` (approval) accepted Stage 198 (the
expression/conditional compilation markers, patches/054) for hardware
validation. `reviews/202-codex-review-stage-198-hardware.md` reported
two real hardware transcripts —
`reviews/200-stage-198-first-raw-serial.log` (incomplete, stopped
partway through `MP:CC:TRUE:A`) and
`reviews/201-stage-198-repeat-raw-serial.log` (complete): `MP:CEX:B`,
`MP:CC:B`, `MP:CC:COND:A`, `MP:CC:JMPZ:A`, and `MP:CC:TRUE:A` all
appeared — the condition, the initial conditional jump, and the
true-arm expression all compiled — but `malloc 32768 failed to
allocate memory` occurred before `MP:CC:FALSE:A`, `MP:CEX:A`,
`MP:CE:EXPR:A`, and `MICROPHP_RUNTIME_OK`.

Source inspection in the review found the interval between the
true-arm expression marker and the existing `MP:CC:FALSE:A` marker
contains four operations in order: `zend_emit_op_tmp(result,
ZEND_QM_ASSIGN, &true_node, NULL)`; `zend_emit_jump(0)`;
`zend_update_jump_target_to_next(opnum_jmpz)`; and
`zend_compile_expr(&false_node, false_ast)` — with `MP:CC:FALSE:A`
only after the last of these. The existing evidence could not
distinguish which of the four requests 32 KiB, and reviews/202
explicitly found it does not yet justify shrinking that allocation;
the 77-byte script remains unchanged and uses string literals in both
ternary arms.

## Verification performed this stage

- Rebuilt the candidate (fifty-five patches applied, the thirty
  Stage 198 flags plus `MICROPHP_DIAG_CONDITIONAL_STEP_MARKERS`, via
  `MICROPHP_DIAG_CFLAGS`, with both `prepare-php` and the `php` build
  stage's `docker compose run` given `-e MICROPHP_DIAG_CFLAGS=...`
  explicitly) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly thirty-one
  `-DMICROPHP_DIAG_*` definitions.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes.
- Confirmed via `strings` on the final ELF that all four new marker
  strings (`MP:CC:TRUEOP:A`, `MP:CC:JMP:A`, `MP:CC:TARGET:A`,
  `MP:CC:FALSE:B`) each appear **exactly once**; forty-one `MP:*`
  strings total are present (thirty-seven previously-established plus
  these four).
- FLASH `text` 2,321,644 bytes / `bss` 93,464 bytes (dec 2,415,108, hex
  `0x24da04`) — 104 bytes larger than Stage 198's own candidate
  (2,321,540 bytes), consistent with four new allocation-free marker
  call sites and their short strings.
- `microphp.uf2`: size `4,636,160` bytes (512 bytes larger than
  Stage 198's `4,635,648` — one additional flash page, consistent
  with the size increase); SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `16f562383d55266777e60f1d9f5352a3bc74358cf03465d2fa0ad401f88a6137`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every insertion in `patches/055`'s diff is a pure guarded
  marker call between unchanged statements; no existing statement is
  deleted, reordered, or has its semantics altered; no existing
  condition is changed. With `MICROPHP_DIAG_CONDITIONAL_STEP_MARKERS`
  undefined, this file is byte-for-byte identical to its
  pre-patches/055 state, irrespective of
  `MICROPHP_DIAG_EXPR_COMPILE_MARKERS`, whose own guarded statements
  are entirely unaffected by this patch.

## Chosen change

`patches/055-conditional-step-markers.patch`, one file
(`Zend/zend_compile.c`): adds four fixed, allocation-free
`microphp_compact_marker()` calls splitting the interval between
Stage 198's `MP:CC:TRUE:A` and `MP:CC:FALSE:A` markers into its four
constituent operations. Introduces no new reporter, no memory-size
change, and no reordering of any existing operation.

## Patch dependencies

Layered on top of `patches/001`-`054` (all kept active, unchanged).
Touches the same function as `patches/034`, `035`, `050`, and `054`
(`Zend/zend_compile.c`), disjoint statements within
`zend_compile_conditional()` from patches/054's own insertions —
confirmed by `patch --fuzz=0` applying all fifty-five patches cleanly
in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/202's explicit prohibitions: the compiler arena, VM
stack, AST arena, object store, symbol table, the embedded script,
module set, heap boundary, and linker layout are all unmodified; the
32 KiB allocation was not reduced or bypassed before its caller and
purpose are identified; the four existing operations retain their
original order. No hardware flash was performed and no runtime
success is claimed in this stage.

## Next stage

Per reviews/202's expected hardware discriminator: flash the
candidate UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged
serial reader already active, capture transcript, and distinguish
true-arm opcode emission (`MP:CC:TRUE:A`...`MP:CC:TRUEOP:A`), jump
emission (`MP:CC:TRUEOP:A`...`MP:CC:JMP:A`), target update
(`MP:CC:JMP:A`...`MP:CC:TARGET:A`), and false-arm expression
compilation (`MP:CC:TARGET:A`...`MP:CC:FALSE:B`...`MP:CC:FALSE:A`). If
it enters the false-arm expression, inspect the allocation path there
before changing any size.
