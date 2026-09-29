# Stage 189 (reviews/188 next stage) — allocation-free zend_compile() boundary markers

Date: 2026-09-29

Status: `patches/052-compile-boundary-markers.patch` (new, `php-src`)
adds `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS`, a new off-by-default,
**marker-only** diagnostic (no memory-size change) in
`Zend/zend_language_scanner.l`'s `zend_compile()`, bracketing
`zendparse()`, op-array initialization, and
`zend_compile_top_stmt(CG(ast))` with six fixed, allocation-free
`microphp_compact_marker()` calls: `MP:ZC:PARSE:B`/`MP:ZC:PARSE:A`,
`MP:ZC:OPARR:B`/`MP:ZC:OPARR:A`, `MP:ZC:STMT:B`/`MP:ZC:STMT:A`. No
arena, VM stack, object store, symbol table, script, module set, heap
boundary, or linker layout is modified. Only the canonical
`Zend/zend_language_scanner.l` source is patched — the generated
`Zend/zend_language_scanner.c` is not part of `php-src`'s Git tree and
is regenerated fresh by `buildconf`. The candidate (all twenty-seven
Stage 185 flags plus this new one, twenty-eight total) builds cleanly
with zero unresolved symbols; the ELF carries all twenty-eight macros,
all six new marker strings exactly once each, and every
previously-established marker. **Per reviews/188's explicit
instruction, no hardware flash was performed in this implementation
stage.**

## Result

- `Zend/zend_language_scanner.l`'s `zend_compile()`:
  - A self-sufficient `extern void microphp_compact_marker(const char
    *marker);` declaration, guarded solely by
    `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS` (independent of
    `MICROPHP_DIAG_SMALL_AST_ARENA`'s own declaration a few lines
    above, which is not visible unless that flag is also set).
  - The `zendparse()` call site: under the diagnostic,
    `microphp_compact_marker("MP:ZC:PARSE:B")`, then `int
    microphp_diag_zendparse_rv = zendparse();`, then
    `microphp_compact_marker("MP:ZC:PARSE:A")`, then `if
    (!microphp_diag_zendparse_rv) {`; under `#else`, `if
    (!zendparse()) {` unchanged. The if-block's body and everything
    after its closing brace is common to both branches and entirely
    unmodified.
  - Inside that if-block: `MP:ZC:OPARR:B` immediately before, and
    `MP:ZC:OPARR:A` immediately after, the existing three-statement
    op-array initialization (`op_array = emalloc(...)`,
    `init_op_array(...)`, `CG(active_op_array) = op_array`).
  - `MP:ZC:STMT:B` immediately before, and `MP:ZC:STMT:A` immediately
    after, the existing `zend_compile_top_stmt(CG(ast));` call.
  - No other statement in `zend_compile()` is touched: the existing
    `MICROPHP_DIAG_SMALL_AST_ARENA` block, `zend_ast_process()`, the
    file/oparray context begin/end calls, `zend_emit_final_return()`,
    `pass_two()`, and the function's return path are all unchanged.
- All fifty-two patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- Reconfirmed this stage that `Zend/zend_language_scanner.c` is
  correctly regenerated from the patched `.l` source: the generated
  file contains `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS` and the new
  markers after this stage's `prepare-php` + `php` build.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-eight-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 185's hardware
  milestone (the 1 KiB VM stack succeeding, execution reaching script
  compilation, `MP:ZC:AST` proving the AST arena's own success) and
  this stage, and its patch-count/list bullet updated from 51 to 52
  patches (thirty-four temporary diagnostic patches,
  `patches/019`-`052`).

## Starting point

`reviews/186-...` (approval) accepted Stage 185 (the tiny initial
VM-stack page, patches/051) for hardware validation.
`reviews/188-codex-review-stage-185-hardware.md` reported the real
hardware transcript (`reviews/187-stage-185-raw-serial.log`, 151
lines, capture stopped without a trailing newline after the failure —
treated as a capture limit, not evidence of recovery): `init_compiler()`
completed with heap break `0x2007f000` and 4,096 bytes remaining;
`MP:IE:VMSTACK` and `MP:IE:OBJSTORE` appeared; `init_executor()`,
`zend_activate()`, and request RINIT completed with the break
unchanged; `PHP initialized; executing embedded script.` appeared;
`MP:ZC:AST` appeared, proving the diagnostic 1 KiB AST arena was
created successfully. The next captured event was `malloc 32768
failed to allocate memory`; `MICROPHP_RUNTIME_OK` and the success
message did not appear.

The review explicitly declined to attribute this failure to the AST
arena's own creation (its success marker is present) and instead
identified that the current trace does not distinguish which of
`zend_compile()`'s remaining broad steps — `zendparse()`, op-array
initialization, or `zend_compile_top_stmt(CG(ast))` — requested
32 KiB, directing allocation-free boundary markers only rather than
reducing any allocation before its caller is proven.

## Verification performed this stage

- Rebuilt the candidate (fifty-two patches applied, the twenty-seven
  Stage 185 flags plus `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS`, via
  `MICROPHP_DIAG_CFLAGS`, with both `prepare-php` and the `php` build
  stage's `docker compose run` given `-e MICROPHP_DIAG_CFLAGS=...`
  explicitly) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly twenty-eight
  `-DMICROPHP_DIAG_*` definitions.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes.
- Confirmed via `strings` on the final ELF that all six new marker
  strings (`MP:ZC:PARSE:B`, `MP:ZC:PARSE:A`, `MP:ZC:OPARR:B`,
  `MP:ZC:OPARR:A`, `MP:ZC:STMT:B`, `MP:ZC:STMT:A`) each appear
  **exactly once**, alongside all nineteen previously-established
  markers — twenty-five `MP:*` strings total.
- FLASH `text` 2,321,188 bytes / `bss` 93,460 bytes (dec 2,414,648, hex
  `0x24d838`) — 128 bytes larger than Stage 185's own candidate
  (2,321,060 bytes), consistent with six new allocation-free marker
  call sites, one new local variable, and their short strings.
- `microphp.uf2`: size `4,635,136` bytes (512 bytes larger than
  Stage 185's `4,634,624` — one additional flash page, consistent
  with the size increase); SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `b17552cb2023a8f46d3c378e1478a1c4dda5bed360110c6056d0ef103d819610`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every insertion in `patches/052`'s diff is either a pure
  guarded marker call between unchanged statements, or (for
  `zendparse()` alone) a guarded restructuring that captures the same
  call's return value before using it in the identical if-condition,
  with the `#else` branch reproducing the original statement verbatim.
  With `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS` undefined, this file
  is byte-for-byte identical to its pre-patches/052 state.

## Chosen change

`patches/052-compile-boundary-markers.patch`, one file
(`Zend/zend_language_scanner.l`): adds six fixed, allocation-free
`microphp_compact_marker()` calls bracketing `zendparse()`, op-array
initialization, and `zend_compile_top_stmt(CG(ast))`. Introduces no
new reporter, no memory-size change, and no reordering of any existing
operation.

## Patch dependencies

Layered on top of `patches/001`-`051` (all kept active, unchanged).
Touches the same file as `patches/049` (`Zend/zend_language_scanner.l`),
disjoint regions of `zend_compile()` — confirmed by `patch --fuzz=0`
applying all fifty-two patches cleanly in sequence with no fuzz or
offset warnings.

## Scope limits observed

Per reviews/188's explicit prohibitions: the 1 KiB compiler arena
(patches/050), 1 KiB VM stack (patches/051), 1 KiB AST arena
(patches/049), object store, symbol table, the embedded script,
module set, heap boundary, and linker layout are all unmodified; no
marker allocates or prints a heap report. No hardware flash was
performed and no runtime success is claimed in this stage.

## Next stage

Per reviews/188's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture transcript, and identify which exact
compiler interval contains the 32 KiB request. If `MP:ZC:PARSE:B`
appears but `MP:ZC:PARSE:A` does not, investigate parser or lexer
allocations first. If both appear, use the later markers
(`MP:ZC:OPARR:B`/`:A`, `MP:ZC:STMT:B`/`:A`) to identify the next
interval before changing any allocation size.
