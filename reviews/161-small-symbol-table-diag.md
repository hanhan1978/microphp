# Stage 161 (reviews/160 next stage) — small initial EG(symbol_table) capacity diagnostic

Date: 2026-09-28

Status: `patches/046-small-symbol-table-diag.patch` (new, `php-src`)
adds `MICROPHP_DIAG_SMALL_SYMBOL_TABLE`, a new off-by-default
diagnostic touching two files. In `Zend/zend_execute_API.c`'s
`init_executor()`, it replaces
`zend_hash_init(&EG(symbol_table), 64, NULL, ZVAL_PTR_DTOR, 0)` with
the same call using capacity 8. In `main/php_variables.c`'s
`php_hash_environment()`, it adds one allocation-free compact marker,
`MP:HE:AUTOGLOBALS`, immediately after `zend_activate_auto_globals()`
returns. No HashTable allocation, lookup, insertion, resize,
destruction, or bucket layout is modified; no other table's initial
size is touched. The candidate (the twenty Stage 157 flags plus this
new one, twenty-one total) builds cleanly with zero unresolved
symbols; the ELF carries all twenty-one macros, all three executor/
request markers (`MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, and the new
`MP:HE:AUTOGLOBALS`) exactly once each, and all seven
previously-established compiler markers. **Per reviews/160's explicit
instruction, no hardware flash was performed in this implementation
stage.**

## Result

- `Zend/zend_execute_API.c`'s `init_executor()`: the single
  `zend_hash_init(&EG(symbol_table), 64, NULL, ZVAL_PTR_DTOR, 0);`
  statement is wrapped in `#ifdef MICROPHP_DIAG_SMALL_SYMBOL_TABLE /
  #else / #endif`. Under the diagnostic, the call becomes
  `zend_hash_init(&EG(symbol_table), 8, NULL, ZVAL_PTR_DTOR, 0);`; under
  `#else`, unchanged. No marker is added at this call site — per
  reviews/160's instruction, the confirming marker belongs after
  `zend_activate_auto_globals()`.
- `main/php_variables.c`'s `php_hash_environment()`: immediately after
  the existing `zend_activate_auto_globals();` call, one `#ifdef
  MICROPHP_DIAG_SMALL_SYMBOL_TABLE`-guarded block adds a
  self-sufficient `extern void microphp_compact_marker(const char
  *marker);` declaration (the first diagnostic patch to touch this
  translation unit) and one
  `microphp_compact_marker("MP:HE:AUTOGLOBALS")` call.
- All forty-six patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-one-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 157's hardware
  milestone (`init_executor()` and `zend_activate()` fully completing
  on real hardware) and this stage, and its patch-count/list bullet
  updated from 45 to 46 patches (twenty-eight temporary diagnostic
  patches, `patches/019`-`046`).

## Starting point

`reviews/158-...` (approval) accepted Stage 157 (the small initial
Zend object-store capacity, patches/045) for hardware validation.
`reviews/160-codex-review-stage-157-hardware.md` reported the real
hardware transcript (`reviews/159-stage-157-raw-serial.log`): the
established compiler sequence completed through `MP:ZA:IC:A`, both
executor discriminators (`MP:IE:VMSTACK`, `MP:IE:OBJSTORE`) appeared
in order, and the transcript continued through `zend_activate: after
init_executor` and `zend_activate: success exit` — proving the
256-byte initial object-store array succeeded and the whole of
`init_executor()` and `zend_activate()` completed on real hardware.
Request startup then advanced through SAPI activation, timeout setup,
response header initialization, and output-buffer initialization. The
last boundary was `request RINIT: before php_hash_environment`
followed by `malloc 2048 failed to allocate memory`, with no matching
`after` report.

Source localization in the review traced this to
`zend_activate_auto_globals()`, called from `php_hash_environment()`:
`$_GET`, `$_POST`, and `$_COOKIE` are registered as eager auto
globals, and the first callback calls
`zend_hash_update(&EG(symbol_table), ...)` against the lazily
initialized `EG(symbol_table)`, triggering
`zend_hash_real_init_mixed_ex()`. On this 32-bit target: `sizeof(zval)`
is 16, `sizeof(zend_ulong)` and `sizeof(zend_string *)` are each 4, so
`sizeof(Bucket)` is 24 and the hash index area uses two 4-byte entries
per table slot: `HT_SIZE_EX(64, HT_SIZE_TO_MASK(64)) = 64 * (24 + 8) =
2,048` bytes, exactly matching the failure. Zend's normal HashTable
resize path already doubles `nTableSize` when necessary, so reducing
only the initial capacity preserves growth behavior.

## Verification performed this stage

- Rebuilt the candidate (forty-six patches applied, the twenty
  Stage 157 flags plus `MICROPHP_DIAG_SMALL_SYMBOL_TABLE`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly twenty-one macros: the twenty Stage 157 flags plus the new
  one; both detailed telemetry flags remain absent.
- Confirmed via `strings` on the final ELF that `"MP:IE:VMSTACK"`,
  `"MP:IE:OBJSTORE"`, and the new `"MP:HE:AUTOGLOBALS"` each appear
  **exactly once** (exact-line matches).
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present, alongside
  the three executor/request markers — ten `MP:*` strings total.
- FLASH `text` 2,321,388 bytes / `bss` 93,460 bytes (dec 2,414,848, hex
  `0x24d900`) — only 16 bytes larger than Stage 157's own candidate
  (2,321,372 bytes), consistent with one integer-literal change (64 →
  8) plus one short marker-string call and its extern declaration,
  with no other code-size effect.
- `microphp.uf2`: size `4,635,648` bytes (512 bytes larger than Stage
  157's `4,635,136` — crossing one additional flash-page boundary,
  consistent with the small size increase landing just past a page
  edge); SHA-256 (64 hex characters, verified via `awk '{print
  length($1)}'` on the raw `sha256sum` output before transcribing):
  `bfd8d3ff888a0c1a84fdba074e85ed55f1f75715a5c8ef0b6c7bba1f5954e18a`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. `patches/046`'s functional-path change in
  `Zend/zend_execute_API.c` is a pure `#ifdef`/`#else`/`#endif` wrap
  around one pre-existing statement, with that statement preserved
  verbatim in `#else`; the `main/php_variables.c` addition is a pure
  insertion between two unchanged statements
  (`zend_activate_auto_globals();` and `return SUCCESS;`), adding no
  declaration visible outside its own guarded block. With
  `MICROPHP_DIAG_SMALL_SYMBOL_TABLE` undefined, both files are
  byte-for-byte identical to their pre-patches/046 state.

## Chosen change

`patches/046-small-symbol-table-diag.patch`, two files: wraps
`EG(symbol_table)`'s initial `zend_hash_init()` call in
`Zend/zend_execute_API.c` so the diagnostic build reduces its capacity
from 64 to 8, while `#else` reproduces the original call
byte-for-byte; and adds one guarded `MP:HE:AUTOGLOBALS` marker call
(with its own self-sufficient extern declaration) in
`main/php_variables.c`, immediately after
`zend_activate_auto_globals()` returns, so hardware can confirm the
reduced table survived the first eager auto-global registration.
Reuses the existing `microphp_compact_marker()` facility; introduces
no new reporter.

## Patch dependencies

Layered on top of `patches/001`-`045` (all kept active, unchanged).
First patch to touch `main/php_variables.c`; touches the same file as
`patches/044` and `patches/045` (`Zend/zend_execute_API.c`), but a
disjoint region — confirmed by `patch --fuzz=0` applying all
forty-six patches cleanly in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/160's explicit prohibitions: no HashTable allocation,
lookup, insertion, resize, destruction, or bucket layout is modified;
no other table's initial size is touched; the Stage 101 compiler
arena, the Stage 153/157 VM-stack and object-store diagnostics,
allocator behavior, and the stack boundary are all unchanged. No
hardware flash was performed and no runtime success is claimed in
this stage.

## Next stage

Per reviews/160's expected hardware discriminator: flash the
candidate UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged
serial reader already active, capture at least 180 seconds of
transcript, and confirm the sequence again reaches `MP:IE:VMSTACK`,
`MP:IE:OBJSTORE`, and `zend_activate: success exit`. If the reduced
symbol table crosses the current boundary, `MP:HE:AUTOGLOBALS` and the
existing `request RINIT: after php_hash_environment` report should
appear. Continue recording through request startup, PHP evaluation,
successful runtime output, or the next exact failure. Do not combine
this change with another memory reduction.
