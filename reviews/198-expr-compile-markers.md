# Stage 198 (reviews/197 next stage) — allocation-free expression/conditional compilation boundary markers

Date: 2026-09-29

Status: `patches/054-expr-compile-markers.patch` (new, `php-src`) adds
`MICROPHP_DIAG_EXPR_COMPILE_MARKERS`, a new off-by-default,
**marker-only** diagnostic (no memory-size change) in
`Zend/zend_compile.c`. `zend_compile_expr()` gets a depth-guarded
marker pair (`MP:CEX:B`/`MP:CEX:A`) bracketing its own
`zend_compile_expr_inner()` call, firing only on the outermost
invocation since the function is recursive; `zend_compile_conditional()`
gets five markers (`MP:CC:B` on entry, then `MP:CC:COND:A`,
`MP:CC:JMPZ:A`, `MP:CC:TRUE:A`, `MP:CC:FALSE:A`) bracketing its four
broad steps. No compiler arena, VM stack, AST arena, object store,
symbol table, embedded script, module set, heap boundary, or linker
layout is modified; no 32 KiB allocation is reduced or bypassed. The
candidate (all twenty-nine Stage 193 flags plus this new one, thirty
total) builds cleanly with zero unresolved symbols; the ELF carries
all thirty macros, all seven new marker strings exactly once each,
and every previously-established marker (thirty-seven `MP:*` strings
total). **Per reviews/197's explicit instruction, no hardware flash
was performed in this implementation stage.**

## Result

- `Zend/zend_compile.c`'s `zend_compile_expr()`: the existing
  `zend_compile_expr_inner(result, ast);` statement is bracketed by
  `microphp_compact_marker("MP:CEX:B")` before and
  `microphp_compact_marker("MP:CEX:A")` after, each guarded by a
  function-local `static int microphp_diag_expr_depth` counter so
  only the outermost call (depth 0 on entry) emits a marker; the
  counter is incremented before the call and decremented after,
  regardless of outermost status, so nested recursive calls are
  tracked correctly without themselves printing. The existing
  checkpoint/commit calls and `zend_check_stack_limit()` are
  untouched.
- `Zend/zend_compile.c`'s `zend_compile_conditional()`:
  `microphp_compact_marker("MP:CC:B")` immediately on entry (before
  the existing AST-child extraction and error-diagnostic block, both
  unchanged), then `MP:CC:COND:A` after the existing
  `zend_compile_expr(&cond_node, cond_ast)` call, `MP:CC:JMPZ:A`
  after the existing `opnum_jmpz = zend_emit_cond_jump(...)` call,
  `MP:CC:TRUE:A` after the existing `zend_compile_expr(&true_node,
  true_ast)` call, and `MP:CC:FALSE:A` after the existing
  `zend_compile_expr(&false_node, false_ast)` call. The
  `zend_compile_shorthand_conditional()` early-return path (unused by
  this project's ternary, which has both arms) and every other
  statement are unchanged.
- Confirmed `ZEND_CHECK_STACK_LIMIT` is `#undef`'d in
  `main/php_config.h` for this target — not enabled — so per
  reviews/197's own conditional instruction ("If it is,
  include...") no stack-limit marker was added.
- All fifty-four patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current thirty-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 193's hardware
  result (the failure localized inside `zend_compile_echo()`'s own
  `zend_compile_expr()` call, requiring a repeat hardware capture
  after an incomplete first one) and this stage, and its
  patch-count/list bullet updated from 53 to 54 patches (thirty-six
  temporary diagnostic patches, `patches/019`-`054`).

## Starting point

`reviews/194-...` (approval) accepted Stage 193 (the statement/echo
compilation markers, patches/053) for hardware validation.
`reviews/197-codex-review-stage-193-hardware.md` reported two real
hardware transcripts — `reviews/195-stage-193-first-raw-serial.log`
(incomplete, stopped mid-marker) and
`reviews/196-stage-193-repeat-raw-serial.log` (complete): parsing,
op-array initialization, dispatch into `zend_compile_stmt()`, and
entry into `zend_compile_echo()` all succeeded (`MP:ZC:STMT:B`,
`MP:CTS:STMT:B`, `MP:CE:EXPR:B` all appeared), but `malloc 32768
failed to allocate memory` occurred inside
`zend_compile_echo()`'s `zend_compile_expr(&expr_node, expr_ast)` call
itself, before `MP:CE:EXPR:A`, `MP:CE:EMIT:A`, and `MP:CTS:STMT:A`.

The 77-byte script's echo operand is a ternary expression,
`(2 + 2 === 4) ? "MICROPHP_RUNTIME_OK\n" : "MICROPHP_RUNTIME_FAILED\n"`.
Source inspection in the review found `zend_compile_expr()` checks the
stack limit, takes a short-circuit checkpoint, dispatches by AST kind
through `zend_compile_expr_inner()`, and commits that checkpoint. For
a conditional AST, the dispatch enters `zend_compile_conditional()`,
which compiles the condition, emits a conditional jump, compiles the
true and false arms, and emits their opcodes. The current markers
could not distinguish which of those steps requests 32 KiB, and
reviews/197 found no source evidence yet supporting shrinking that
request — it directed splitting this expression path with more
boundary markers instead.

## Verification performed this stage

- Rebuilt the candidate (fifty-four patches applied, the twenty-nine
  Stage 193 flags plus `MICROPHP_DIAG_EXPR_COMPILE_MARKERS`, via
  `MICROPHP_DIAG_CFLAGS`, with both `prepare-php` and the `php` build
  stage's `docker compose run` given `-e MICROPHP_DIAG_CFLAGS=...`
  explicitly) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly thirty
  `-DMICROPHP_DIAG_*` definitions.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes.
- Confirmed via `strings` on the final ELF that all seven new marker
  strings (`MP:CEX:B`, `MP:CEX:A`, `MP:CC:B`, `MP:CC:COND:A`,
  `MP:CC:JMPZ:A`, `MP:CC:TRUE:A`, `MP:CC:FALSE:A`) each appear
  **exactly once**; thirty-seven `MP:*` strings total are present
  (thirty previously-established plus these seven).
- FLASH `text` 2,321,540 bytes / `bss` 93,464 bytes (dec 2,415,004, hex
  `0x24d99c`) — 232 bytes larger than Stage 193's own candidate
  (2,321,308 bytes text), with `bss` 4 bytes larger, consistent with
  seven new allocation-free marker call sites, their short strings,
  and the new function-local `static int microphp_diag_expr_depth`
  counter.
- `microphp.uf2`: size `4,635,648` bytes (512 bytes larger than
  Stage 193's `4,635,136` — one additional flash page, consistent
  with the size increase); SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `80934be1b9806761e2f68fdff89e093d9b4d6720977c0cf6a55da87be591e63f`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every insertion in `patches/054`'s diff is a pure guarded
  marker call (or, for the depth counter, a guarded local declaration
  and guarded increment/decrement) between unchanged statements; no
  existing statement is deleted, reordered, or has its semantics
  altered; no existing condition is changed. With
  `MICROPHP_DIAG_EXPR_COMPILE_MARKERS` undefined, this file is
  byte-for-byte identical to its pre-patches/054 state.

## Chosen change

`patches/054-expr-compile-markers.patch`, one file
(`Zend/zend_compile.c`): adds seven fixed, allocation-free
`microphp_compact_marker()` calls — a depth-guarded pair around
`zend_compile_expr()`'s inner dispatch call, and five bracketing
`zend_compile_conditional()`'s condition, jump, true-arm, and
false-arm compilation. Introduces no new reporter, no memory-size
change, and no reordering of any existing operation.

## Patch dependencies

Layered on top of `patches/001`-`053` (all kept active, unchanged).
First patch to touch `zend_compile_expr()` and
`zend_compile_conditional()` specifically, though other patches
already touch other regions of `Zend/zend_compile.c` — confirmed by
`patch --fuzz=0` applying all fifty-four patches cleanly in sequence
with no fuzz or offset warnings.

## Scope limits observed

Per reviews/197's explicit prohibitions: the compiler arena, VM
stack, AST arena, object store, symbol table, the embedded script,
module set, heap boundary, and linker layout are all unmodified; no
32 KiB allocation was reduced or bypassed before its exact caller and
purpose are proven; no long formatted heap report or allocator
logging was added in the hot path. No hardware flash was performed
and no runtime success is claimed in this stage.

## Next stage

Per reviews/197's expected hardware discriminator: flash the
candidate UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged
serial reader already active, capture transcript, and distinguish an
entry-path failure (before `MP:CC:B`, meaning the failure is in
`zend_compile_expr()`'s own dispatch machinery rather than inside
`zend_compile_conditional()`) from a failure in the conditional
expression's condition (`MP:CC:B`...`MP:CC:COND:A`), jump emission
(`MP:CC:COND:A`...`MP:CC:JMPZ:A`), or true/false arms
(`MP:CC:JMPZ:A`...`MP:CC:TRUE:A`...`MP:CC:FALSE:A`). If the 32 KiB
request is in a nested condition compile, use that trace to narrow
further before proposing a memory change.
