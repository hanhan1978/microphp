# Stage 213 (reviews/212 next stage) — quiet hardware candidate (thirty-flag)

Date: 2026-09-30

Status: No new `php-src` patch. This stage builds and verifies a
**thirty-flag quiet candidate** from the existing, unmodified 56-patch
series (implementation commit `d134952`, Stage 207's opcode-array
growth markers), removing only the two output-only telemetry flags
`MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and
`MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` from the previous
thirty-two-flag hardware candidate, per reviews/212's explicit
instruction. All memory-size, allocator, and runtime-behavior flags
are unchanged; the embedded 77-byte script, module set, and heap
boundary are unchanged. This stage also carries a small, non-blocking
documentation correction to `patches/056-oparray-growth-markers.patch`
noted in reviews/208. **The thirty-flag candidate UF2 has not yet been
flashed or observed on real hardware** — that flash-and-capture cycle
is the next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- Corrected one non-blocking documentation error in
  `patches/056-oparray-growth-markers.patch`'s in-source comment above
  `get_next_op()`'s growth branch: it previously described the
  `erealloc()` request size as `CG(context).opcodes_size * 4`; the
  code actually first quadruples `CG(context).opcodes_size` via the
  existing `CG(context).opcodes_size *= 4;` statement, then requests
  `CG(context).opcodes_size * sizeof(zend_op)` bytes for that new,
  already-quadrupled capacity (the patch's own prose section already
  stated this correctly — only the in-source comment was imprecise).
  This is a comment-only change with no effect on preprocessed output
  under any flag combination; verified by regenerating the patch's
  diff from the same before/after full-file snapshots used originally
  and confirming `patch --fuzz=0` still applies it cleanly and
  byte-identically to the same target.
- Built from a clean pinned PHP 8.5 tree with all 56 existing patches
  (no series change) using thirty flags: the twenty-eight flags from
  Stage 207 that are not output-only telemetry, omitting
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS`:
  `MICROPHP_DIAG_SKIP_DATE_MODULE=1`,
  `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`,
  `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`,
  `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`,
  `MICROPHP_DIAG_SKIP_SPL_MODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1`,
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA=1`,
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER=1`,
  `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE=1`,
  `MICROPHP_DIAG_SMALL_VM_STACK=1`, `MICROPHP_DIAG_SMALL_OBJECT_STORE=1`,
  `MICROPHP_DIAG_SMALL_SYMBOL_TABLE=1`,
  `MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES=1`,
  `MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS=1`,
  `MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT=1`, `MICROPHP_DIAG_SMALL_AST_ARENA=1`,
  `MICROPHP_DIAG_TINY_COMPILER_ARENA=1`, `MICROPHP_DIAG_TINY_VM_STACK=1`,
  `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS=1`,
  `MICROPHP_DIAG_STMT_COMPILE_MARKERS=1`,
  `MICROPHP_DIAG_EXPR_COMPILE_MARKERS=1`,
  `MICROPHP_DIAG_CONDITIONAL_STEP_MARKERS=1`, and
  `MICROPHP_DIAG_OPARRAY_GROWTH_MARKERS=1` — thirty in total, passed to
  both the `prepare-php` and `php` build stages.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly these thirty
  `-DMICROPHP_DIAG_*` definitions and neither telemetry flag.
- `arm-none-eabi-nm -u` on the final ELF reports **zero** unresolved
  symbols.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes, unchanged.
- Confirmed via `strings` on the final ELF that all six Stage 207
  markers (`MP:EOT:B`, `MP:EOT:GETOP:A`, `MP:EOT:OPERANDS:A`,
  `MP:EOT:A`, `MP:GNO:GROW:B`, `MP:GNO:GROW:A`) and all four Stage 203
  markers (`MP:CC:TRUEOP:A`, `MP:CC:JMP:A`, `MP:CC:TARGET:A`,
  `MP:CC:FALSE:B`) each still appear exactly once, alongside every
  other compile-boundary marker from Stages 189/198/173/177/181/185.
- **Behavior difference found and reported, as reviews/212 required**:
  removing `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` also removes two
  compact markers, `MP:ZA:IC:B` and `MP:ZA:IC:A`, that were nested
  *inside* that flag's own `#ifdef` block in `Zend/zend.c`'s
  `zend_activate()` (a pre-existing structural coupling from an
  earlier stage, not introduced by this one — see excerpt below).
  Comparing the full sorted `MP:*` marker list against Stage 207's
  candidate confirms these are the *only* two markers lost; the
  thirty-two-flag candidate had forty-seven `MP:*` strings, this
  thirty-flag candidate has forty-five. `MP:ZA:IC:B`/`MP:ZA:IC:A` only
  bracket `init_compiler()`'s call as a whole; the more granular
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS` markers inside
  `init_compiler()` itself (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`,
  `MP:IC:STREAM`, `MP:IC:EXIT`) are unaffected and still present, as
  are `MP:ZA:IC:B`'s downstream cousins `MP:IE:VMSTACK`,
  `MP:IE:OBJSTORE`, and every marker from Stage 165 onward — so no
  coverage of the current investigation's actual target (deep inside
  `zend_compile_conditional()`/`zend_emit_op_tmp()`, well after
  `zend_activate()` and `init_compiler()` both complete) is lost.

  ```c
  ZEND_API void zend_activate(void) /* {{{ */
  {
  #ifdef MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS
  	microphp_heap_report("zend_activate: entry");
  #endif
  	...
  #ifdef MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS
  	microphp_heap_report("zend_activate: after gc_reset");
  #ifdef MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS
  	microphp_compact_marker("MP:ZA:IC:B");
  #else
  	microphp_heap_report("zend_activate: before init_compiler");
  #endif /* MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS */
  #endif
  	init_compiler();
  #ifdef MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS
  #ifdef MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS
  	microphp_compact_marker("MP:ZA:IC:A");
  #endif /* MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS */
  	...
  #endif
  ```

- FLASH `text` 2,319,636 bytes / `bss` 93,464 bytes (dec 2,413,100, hex
  `0x24d22c`) — 2,176 bytes **smaller** than Stage 207's own
  thirty-two-flag candidate (2,321,812 bytes), consistent with
  removing the many `microphp_heap_report()` calls and their long
  formatted phase-name strings that
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` gate throughout request
  startup and `zend_activate()`.
- `microphp.uf2`: size `4,632,064` bytes (4,096 bytes smaller than
  Stage 207's `4,636,160` — one fewer flash page, consistent with the
  size reduction); SHA-256 (64 hex characters, verified via `awk
  '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `3c2047eeaed770892b8b44a085ab9c59fc4213cc16ebe6d60868a4f02280e8ae`.

## Starting point

`reviews/208-codex-review-oparray-growth-markers.md` approved Stage
207 (patches/056) for hardware testing with no blocking findings, and
noted one non-blocking documentation error (corrected above).
`reviews/212-codex-review-stage-207-hardware.md` reported that three
DTR-enabled hardware captures
(`reviews/209/210/211-stage-207-*-raw-serial.log`) all reached
`MP:CC:TRUE:A` followed by `MP:EOT:B`, and one reached
`MP:EOT:GETOP:A`, but every capture stopped around 22.2 KiB — often
mid-line — before any allocation-failure message, `MP:EOT:OPERANDS:A`,
`MP:EOT:A`, or a complete panic. The review found the second
capture's 108 long `MicroPHP: HEAP[...]` lines alone occupy 20,186 of
its 22,188 bytes, making excess diagnostic output a plausible (not
proven) cause of losing the final bytes over the USB serial
transport. It explicitly declined to infer the 32 KiB allocation's
caller from these incomplete captures and directed preparing this
quieter candidate — removing only the two output-only heap-report
flags, keeping every allocation size, the embedded script, and all six
Stage 207 compile-boundary markers unchanged — before attempting
another hardware capture or proposing any allocator change.

## Chosen change

No source change. `MICROPHP_DIAG_CFLAGS` for this hardware candidate
omits `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and
`MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` from Stage 207's
thirty-two-flag set, reducing verbose per-phase `HEAP[...]` serial
output while preserving every flag that affects allocation sizes,
module/wrapper selection, or the compile-boundary markers under
investigation. This flag set is a one-off hardware-capture variant,
not a change to the project's standing candidate documented in
`scripts/build.sh`'s comment (which still reflects the full
thirty-two-flag instrumented build); it is recorded here, in this
review file, for reproducibility.

## Patch dependencies

None (no `php-src` patch added). `patches/056-oparray-growth-markers.patch`
received a comment-only correction (see Result above); the `php-src`
side of the candidate is otherwise Stage 207's unmodified 56-patch
series (`patches/001`-`056`).

## Scope limits observed

Per reviews/212's explicit instruction: only the two output-only
telemetry flags were removed; no flag that changes allocation sizes,
module/wrapper/submodule selection, or runtime behavior was touched;
the embedded 77-byte script, heap boundary, and all 56 patches are
unchanged. The one behavior difference this removal does cause
(`MP:ZA:IC:B`/`MP:ZA:IC:A` no longer compiled in) is reported above, as
required, rather than left undocumented. No hardware flash was
performed in this stage.

## Next stage

Flash this candidate's UF2 (SHA-256 above) to the RP2350 Pico 2 W with
a DTR-enabled serial monitor started fresh before each boot, exactly
as the prior three attempts were captured, and save the complete
unedited raw log under `reviews/`. Check whether the reduced output
now lets the capture reach the allocation failure or a runtime result,
and which of the `MP:EOT:*`/`MP:GNO:GROW:*` markers appear this time.
If output still cuts off short of the target markers, investigate the
USB serial transport itself (baud rate, buffering, capture tool
timing) or design an even narrower, explicitly justified diagnostic
profile, before modifying the allocator or the compiler arena/VM-stack
sizes this investigation has already reduced.
