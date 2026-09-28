# Stage 165 (reviews/164 next stage) — allocation-free auto-global boundary markers

Date: 2026-09-28

Status: `patches/047-autoglobal-boundary-markers.patch` (new,
`php-src`) adds `MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES`, a new
off-by-default, **marker-only** diagnostic (no memory reduction) that
brackets three points of the auto-global registration path with eight
fixed, allocation-free `microphp_compact_marker()` calls across two
files: `main/php_variables.c`'s `php_hash_environment()` and
`php_auto_globals_create_get()`, and `Zend/zend_compile.c`'s
`zend_activate_auto_globals()`. No auto-global order, armed/JIT
decision, callback, array, the Stage 161 symbol-table capacity,
HashTable behavior, allocator behavior, the stack boundary, or any
other memory size is modified. The candidate (all twenty-one Stage
161 flags plus this new one, twenty-two total) builds cleanly with
zero unresolved symbols; the ELF carries all twenty-two macros, all
eight new marker strings exactly once each, and every established
prior marker. **Per reviews/164's explicit instruction, no hardware
flash was performed in this implementation stage.**

## Result

- `main/php_variables.c`'s `php_hash_environment()`: two new guarded
  markers inserted between unchanged statements —
  `"MP:HE:ARGV"` immediately after `php_build_argv(NULL, NULL)`
  returns, and `"MP:HE:AG:B"` immediately before
  `zend_activate_auto_globals()`. Patches/046's own
  `MICROPHP_DIAG_SMALL_SYMBOL_TABLE`-guarded `MP:HE:AUTOGLOBALS` block
  immediately after `zend_activate_auto_globals()` is untouched.
- `Zend/zend_compile.c`'s `zend_activate_auto_globals()`: around every
  armed, non-JIT callback invocation, three guarded markers in
  order — `"MP:AG:B"`, the callback's own existing interned name via
  `microphp_compact_marker(ZSTR_VAL(auto_global->name))` (no
  formatting, copying, or concatenation), then the unchanged callback
  call, then `"MP:AG:A"`. Neither foreach loop's iteration, the
  armed/jit computation, nor the callback invocation itself is
  reordered or altered.
- `main/php_variables.c`'s `php_auto_globals_create_get()`: four fixed
  guarded markers — `"MP:AG:G:B"` on entry; `"MP:AG:G:ARR"`
  immediately after the existing `treat_data(PARSE_GET, ...)`/
  `array_init()` branch completes; `"MP:AG:G:UP:B"` immediately before
  the existing `zend_hash_update(&EG(symbol_table), ...)` call;
  `"MP:AG:G:UP:A"` immediately after it returns. The function's
  existing branch condition, both branches' bodies, the update call,
  and the trailing `Z_ADDREF()`/`return` are all unchanged.
- All forty-seven patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-two-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 161's hardware
  result (a silent stop, not a proven failure) and this stage, and its
  patch-count/list bullet updated from 46 to 47 patches (twenty-nine
  temporary diagnostic patches, `patches/019`-`047`).

## Starting point

`reviews/162-...` (approval) accepted Stage 161 (the small initial
`EG(symbol_table)` capacity, patches/046) for hardware validation.
`reviews/164-codex-review-stage-161-hardware.md` reported the real
hardware transcript (`reviews/163-stage-161-raw-serial.log`): the
established startup path reproduced through all compiler markers,
`MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, `init_executor()`, and
`zend_activate: success exit`. Request startup again reached
`request RINIT: before php_hash_environment`. The previous Stage 157
run had then printed `malloc 2048 failed to allocate memory` and
panicked; Stage 161 printed neither that failure nor a panic, and also
printed none of `MP:HE:AUTOGLOBALS`, `request RINIT: after
php_hash_environment`, or `MICROPHP_RUNTIME_OK`. The serial transcript
remained unchanged for the rest of the 190-second capture, with the
USB CDC device still enumerated.

This was evidence that reducing `EG(symbol_table)` from 64 to 8
changed the former exact 2,048-byte failure path — not evidence that
`zend_activate_auto_globals()` returned. The board stopped silently
somewhere inside `php_hash_environment()`, and the single existing
post-autoglobals marker (patches/046) could not identify which of its
three broad operations (clearing `PG(http_globals)`,
`php_build_argv()`, or `zend_activate_auto_globals()` and its eager
callbacks) the silent stop occurred inside. reviews/164 explicitly
directed diagnosis before any further behavioral change: add
allocation-free boundary markers only, keep all twenty-one Stage 161
flags unchanged, and add no memory reduction in this stage.

## Verification performed this stage

- Rebuilt the candidate (forty-seven patches applied, the twenty-one
  Stage 161 flags plus `MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly twenty-two macros: the twenty-one Stage 161 flags plus the
  new one; both detailed telemetry flags remain absent.
- Confirmed via `strings` on the final ELF that all eight new marker
  strings (`"MP:HE:ARGV"`, `"MP:HE:AG:B"`, `"MP:AG:B"`, `"MP:AG:A"`,
  `"MP:AG:G:B"`, `"MP:AG:G:ARR"`, `"MP:AG:G:UP:B"`,
  `"MP:AG:G:UP:A"`) each appear **exactly once** (exact-line matches),
  alongside the prior `"MP:IE:VMSTACK"`, `"MP:IE:OBJSTORE"`, and
  `"MP:HE:AUTOGLOBALS"` markers (also each exactly once) and all seven
  compact compiler markers (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`,
  `MP:IC:STREAM`, `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`).
- Also checked the interned auto-global names this stage's markers
  reuse (`ZSTR_VAL(auto_global->name)`, no new literal added by this
  patch): `"_GET"`, `"_POST"`, `"_SERVER"`, `"_ENV"`, and `"_REQUEST"`
  each appear as an exact-line string in the final ELF; `"_COOKIE"`
  does not appear as its own exact-line match, consistent with the
  same final-link mergeable-string tail-merging artifact this project
  has already documented for other short, common literals (e.g.
  reviews/145) — these names are pre-existing PHP identifiers used
  pervasively elsewhere in the binary regardless of this diagnostic,
  not new content this patch introduces.
- FLASH `text` 2,321,612 bytes / `bss` 93,460 bytes (dec 2,415,072, hex
  `0x24d9e0`) — 224 bytes larger than Stage 161's own candidate
  (2,321,388 bytes), consistent with eight new allocation-free marker
  call sites and their short strings, with no other code-size effect.
- `microphp.uf2`: size `4,635,648` bytes (unchanged from Stage 161's);
  SHA-256 (64 hex characters, verified via `awk '{print length($1)}'`
  on the raw `sha256sum` output before transcribing):
  `31565b8411efcafe9f8505b9ef3c72e21a6d46fd81ff2c715aea6229a258fb35`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every functional-path hunk in `patches/047`'s diff is a pure
  `#ifdef`-guarded insertion between unchanged statements, or unchanged
  statements wrapped with guarded markers before and after; no
  existing statement is deleted, reordered, or modified, and no
  existing condition is changed. With
  `MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES` undefined, both touched files
  are byte-for-byte identical to their pre-patches/047 state.

## Chosen change

`patches/047-autoglobal-boundary-markers.patch`, two files: adds eight
fixed, allocation-free `microphp_compact_marker()` calls (each with a
flag-local extern declaration in the translation unit that needs one)
bracketing `php_build_argv()`, the auto-global callback loop's armed
non-JIT invocations (identified by their own interned name, not a
formatted string), and `php_auto_globals_create_get()`'s array-creation
and symbol-table-update steps. Introduces no new reporter, no memory
reduction, and no reordering of any existing operation.

## Patch dependencies

Layered on top of `patches/001`-`046` (all kept active, unchanged).
Touches the same files as `patches/046` (`main/php_variables.c`) and
`patches/035`/`034` (`Zend/zend_compile.c`), but disjoint regions in
each — confirmed by `patch --fuzz=0` applying all forty-seven patches
cleanly in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/164's explicit prohibitions: no auto-global order,
armed/JIT decision, callback, array, the Stage 161 symbol-table
capacity, HashTable behavior, allocator behavior, the stack boundary,
or any other memory size is modified; no marker text is allocated,
formatted, copied, or concatenated. No hardware flash was performed
and no runtime success is claimed in this stage.

## Next stage

Per reviews/164's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture at least 190 seconds of transcript, and
confirm at least `MP:HE:ARGV` and `MP:HE:AG:B` appear. The last
`MP:AG:B` plus the following auto-global name identifies which
callback was entered. The four GET-specific markers then distinguish
array creation/treatment from the first symbol-table update — if
`MP:AG:G:UP:A` appears, the reduced symbol-table allocation succeeded
and the stop belongs to a later auto-global. Preserve the full
transcript and stop for review before changing memory behavior again.
