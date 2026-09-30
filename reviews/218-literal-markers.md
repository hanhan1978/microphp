# Stage 218: literal/operand-setup boundary markers

## Status

Build-only implementation stage. No hardware flash performed, per
reviews/217's explicit instruction that Stage 218 should implement the
next diagnostic and wait for a further hardware capture before any
more source-level changes. All verification below is build/tooling
verification (patch application, symbol tables, string tables, section
sizes, artifact hashes) on the cross-compiled result; no device
interaction was attempted this stage.

## Result

`patches/057-literal-markers.patch` adds a new off-by-default flag,
`MICROPHP_DIAG_LITERAL_MARKERS`, targeting `Zend/zend_compile.c`. With
the flag undefined, every touched file is byte-for-byte identical to
its pre-patch state (verified via patch's own reversed dry-run and via
diffing the pristine and patched preprocessor output for the
non-defining build). With it defined:

- `zend_insert_literal()`: `MP:IL:STR:B` / `MP:IL:STR:A` bracket the
  `zval_make_interned_string(zv)` call, only inside the existing
  `if (Z_TYPE_P(zv) == IS_STRING)` branch.
- `zend_add_literal()`: `MP:AL:GROW:B` / `MP:AL:GROW:A` bracket the
  conditional `erealloc()` growth of `op_array->literals`, only when
  that growth branch (`i >= CG(context).literals_size`) is taken;
  `MP:AL:INS:B` / `MP:AL:INS:A` bracket the unconditional
  `zend_insert_literal(op_array, zv, i)` call that follows, at the
  function's outer scope.
- `zend_emit_op_tmp()`: inside `if (op1 != NULL) { SET_NODE(...); }`,
  scoped to `opcode == ZEND_QM_ASSIGN` only (matching Stage 207's
  precedent): `MP:EOT:OP1:B`, then `MP:EOT:OP1:CONST` or
  `MP:EOT:OP1:OTHER` depending on `op1->op_type == IS_CONST`, then
  (unchanged) `SET_NODE(opline->op1, op1)`, then `MP:EOT:OP1:A`.

## Starting point

reviews/214/reviews/217 reported Stage 213's quiet thirty-flag
hardware candidate reached further than any prior capture: `get_next_op()`
returned (`MP:EOT:GETOP:A` observed) and `MP:GNO:GROW:B` did not fire,
ruling out opcode-array growth as the failure. The capture then showed
`malloc 32768 failed` before `MP:EOT:OPERANDS:A`, meaning the failure
is somewhere in operand assignment for the true-arm string literal —
specifically inside `SET_NODE(opline->op1, op1)`'s call chain:
`zend_add_literal()` → (conditionally) `erealloc()`, then
`zend_insert_literal()` → (for a string zval) `zval_make_interned_string()`.
This stage narrows that chain with markers at each of those three
candidate points, plus a marker distinguishing whether `op1` is even
`IS_CONST` (ruling in/out the whole literal path at once if it turns
out not to be).

## Verification performed this stage

- `patch -p1 --fuzz=0 --dry-run` against the pristine Stage 056 base
  applied cleanly; the applied result diffed byte-identical against
  the hand-verified `/tmp/zc7.new` snapshot.
- An initial build attempt failed with a real compile error:
  `zend_compile.c:735:9: error: incompatible implicit declaration of
  function 'microphp_compact_marker'`. Root cause: the `extern void
  microphp_compact_marker(const char *marker);` declaration added for
  `MP:AL:GROW:B/A` was placed inside `zend_add_literal()`'s growth
  `if` block, which does not extend to the later `MP:AL:INS:B/A`
  marker calls sitting outside that block at the function's own
  scope — a sibling block, not visible from the inner one. Fixed by
  adding a second, independent `extern` declaration immediately before
  the `MP:AL:INS:B` call. The patch's prose documents this
  self-corrected error explicitly, matching this project's established
  transparency norm.
- Rebuilt cleanly after the fix. `python3 -c "json.load(...)"` against
  `build/platform/compile_commands.json` confirmed exactly 31
  `-DMICROPHP_DIAG_*` flags reach `main_php.c`'s compile command,
  ending `...-DMICROPHP_DIAG_OPARRAY_GROWTH_MARKERS=1
  -DMICROPHP_DIAG_LITERAL_MARKERS=1`.
- `arm-none-eabi-nm -u build/platform/microphp.elf | wc -l` → `0`
  (no unresolved symbols).
- `arm-none-eabi-nm --size-sort build/platform/microphp.elf | grep -i
  MICROPHP_SCRIPT` → unchanged, `0x4d` (77 bytes).
- `strings build/platform/microphp.elf | grep -xc "<marker>"` for each
  of the 10 new markers (`MP:EOT:OP1:B`, `MP:EOT:OP1:CONST`,
  `MP:EOT:OP1:OTHER`, `MP:EOT:OP1:A`, `MP:AL:GROW:B`, `MP:AL:GROW:A`,
  `MP:AL:INS:B`, `MP:AL:INS:A`, `MP:IL:STR:B`, `MP:IL:STR:A`) →
  exactly `1` each. Total `MP:*` strings in the ELF: `55`.
- `arm-none-eabi-size build/platform/microphp.elf`:
  text `2319996`, data `0`, bss `93464`, dec `2413460`, hex `24d394`
  — 360 bytes larger than Stage 213's 30-flag quiet candidate
  (`2319636`), consistent with 10 new markers plus one new branch
  condition.
- UF2 size: `4632576` bytes (512 bytes larger than Stage 213's
  `4632064`, i.e. one additional 512-byte flash page).
- `sha256sum build/platform/microphp.uf2`:
  `9eb14810841ec0e95797dda7adcb61a109dc6545b6da353e4df88a6e8861f3fa`
  (64 hex characters confirmed).
- `stat -c '%Y %n'` on the ELF/UF2 vs. `date +%s` confirmed both
  artifacts postdate the fixed patch's re-application, i.e. the
  verified build is not stale from the pre-fix attempt.

## Chosen change

`patches/057-literal-markers.patch`, adding
`MICROPHP_DIAG_LITERAL_MARKERS` as described above. No existing
behavior changes when the flag is undefined.

## Patch dependencies

Applies directly on top of `patches/056-oparray-growth-markers.patch`
in `patches/series`; no reordering of earlier patches.

## Scope limits observed

Only the three call sites directly implicated by reviews/217's
capture were touched. No allocation was resized, removed, or
bypassed — per this project's standing rule to only reduce an
allocation after hardware evidence proves which exact call site is
responsible. The self-corrected compile error was fixed by adding a
missing declaration only; no behavior of the markers themselves was
altered from what reviews/217 called for.

## Next stage

Awaiting a hardware capture of this thirty-one-flag build. If
`MP:AL:GROW:B` appears without a following `:A`, the literal-array
`erealloc()` is the failing 32,768-byte allocation. If instead
`MP:IL:STR:B` appears without a following `:A`,
`zval_make_interned_string()` is responsible. If `MP:EOT:OP1:OTHER`
appears (rather than `:CONST`), the literal path is not the cause at
all and the search should move elsewhere in `zend_emit_op_tmp()`'s
remaining steps. If this capture again truncates before reaching a
decisive marker, reverting to Stage 213's quiet profile (removing this
stage's markers too) is the established fallback.
