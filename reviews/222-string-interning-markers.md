# Stage 222: string-interning boundary markers

## Status

Build-only implementation stage. No hardware flash performed, per
reviews/221's explicit instruction that this stage implement the next
diagnostic and wait for a further hardware capture before any more
source-level changes. All verification below is build/tooling
verification (patch application, symbol tables, string tables, section
sizes, artifact hashes) on the cross-compiled result; no device
interaction was attempted this stage.

## Result

`patches/058-string-interning-markers.patch` adds a new off-by-default
flag, `MICROPHP_DIAG_STRING_INTERNING_MARKERS`, targeting
`Zend/zend_string.c`. With the flag undefined, the file is
byte-for-byte identical to its pre-patch state. With it defined:

- `zend_add_interned_string()`: `MP:AIS:HASH:B` / `MP:AIS:HASH:A`
  bracket the existing `zend_hash_add_new(interned_strings, str,
  &val)` call. This helper is shared by both the permanent and request
  interning paths (and by `zend_string_init_interned_permanent()`); the
  markers apply identically regardless of caller.
- `zend_new_interned_string_request()`: `MP:NSR:B` immediately after
  the existing `ZSTR_IS_INTERNED(str)` early return; `MP:NSR:PERM:HIT`
  or `MP:NSR:PERM:MISS` immediately after the permanent-table lookup,
  before its existing early-return check; `MP:NSR:REQ:HIT` or
  `MP:NSR:REQ:MISS` immediately after the request-table lookup, before
  its existing early-return check; `MP:NSR:COPY:B` / `MP:NSR:COPY:A`
  around the conditional `zend_init_string_for_interning()` copy
  (only when `GC_REFCOUNT(str) > 1`); and `MP:NSR:ADD:B` /
  `MP:NSR:ADD:A` around the `zend_add_interned_string()` call.

## Starting point

reviews/221 accepted Stage 218's hardware evidence
(reviews/220-stage-218-raw-serial.log, complete, 15,847 bytes/141
lines): `MP:EOT:GETOP:A`, `MP:EOT:OP1:B`, `MP:EOT:OP1:CONST`,
`MP:AL:INS:B`, and `MP:IL:STR:B` all appeared, then `malloc 32768
failed to allocate memory` and panic. `MP:IL:STR:A`, `MP:AL:INS:A`,
`MP:EOT:OP1:A`, and `MICROPHP_RUNTIME_OK` did not appear. No
`MP:AL:GROW:B` occurred in the failing true-arm insertion (an earlier
pair completed while compiling the condition), ruling out
literal-array growth for this run. The failure lies inside
`zval_make_interned_string()`, entered but not returned. Source
inspection traced that call into
`zend_new_interned_string_request()`'s permanent/request lookups,
optional copy, and `zend_add_interned_string()` → `zend_hash_add_new()`
chain, and found the request intern table's lazily-allocated,
1024-entry initial capacity a plausible but unproven explanation —
the 32 KiB message may reflect a lower-level allocator chunk rather
than this exact hash-table request.

## Verification performed this stage

- Regenerated `build/php-src` fresh via `scripts/apply-patches.sh`;
  all 58 patches (including the new one) applied cleanly in order.
- `patch -p1 --fuzz=0 --dry-run` of the new patch's body against the
  pristine pre-patch `Zend/zend_string.c` applied cleanly; the
  applied result diffed byte-identical against the hand-verified
  working copy.
- `docker compose run --rm -e MICROPHP_DIAG_CFLAGS="..." builder
  scripts/build.sh prepare-php` then `... php`, passing the quiet
  32-flag profile (Stage 218's quiet 31 flags plus
  `MICROPHP_DIAG_STRING_INTERNING_MARKERS=1`) to both stages. Both
  succeeded on the first attempt with no compile errors.
- `python3 -c "json.load(open('build/platform/compile_commands.json'))..."`
  confirmed exactly 32 `-DMICROPHP_DIAG_*` flags reach `main_php.c`'s
  compile command, ending `...-DMICROPHP_DIAG_LITERAL_MARKERS=1
  -DMICROPHP_DIAG_STRING_INTERNING_MARKERS=1`.
- `arm-none-eabi-nm -u build/platform/microphp.elf | wc -l` → `0`
  (no unresolved symbols).
- `arm-none-eabi-nm --size-sort build/platform/microphp.elf | grep -i
  MICROPHP_SCRIPT` → unchanged, `0x4d` (77 bytes).
- `strings build/platform/microphp.elf | grep -xc "<marker>"` for each
  of the 11 new markers (`MP:AIS:HASH:B`, `MP:AIS:HASH:A`, `MP:NSR:B`,
  `MP:NSR:PERM:HIT`, `MP:NSR:PERM:MISS`, `MP:NSR:REQ:HIT`,
  `MP:NSR:REQ:MISS`, `MP:NSR:COPY:B`, `MP:NSR:COPY:A`, `MP:NSR:ADD:B`,
  `MP:NSR:ADD:A`) → exactly `1` each. Total `MP:*` strings in the ELF:
  `66` (up from Stage 218's 55).
- `arm-none-eabi-size build/platform/microphp.elf`: text `2320276`,
  data `0`, bss `93464`, dec `2413740`, hex `24d4ac` — 280 bytes
  larger than Stage 218's 31-flag candidate (`2319996`), consistent
  with 11 new markers plus branch conditions in both functions.
- UF2 size: `4633088` bytes (512 bytes larger than Stage 218's
  `4632576`, i.e. one additional 512-byte flash page).
- `sha256sum build/platform/microphp.uf2`:
  `53a6df5a86384683b4f3465fc0b12b0fee508b1d3cc724e9f9d706ab94b76cbb`
  (64 hex characters confirmed).
- `stat -c '%Y %n'` on the ELF/UF2 vs. `date +%s` confirmed both
  artifacts were freshly produced by this stage's build (within
  seconds of completion).

## Chosen change

`patches/058-string-interning-markers.patch`, adding
`MICROPHP_DIAG_STRING_INTERNING_MARKERS` as described above. No
existing behavior changes when the flag is undefined.

## Patch dependencies

Applies directly on top of `patches/057-literal-markers.patch` in
`patches/series`; no reordering of earlier patches.

## Scope limits observed

Only the two functions directly implicated by reviews/221's source
inspection were touched, and only at the call sites it named: both
intern-table lookups, the conditional copy, and the
`zend_add_interned_string()`/`zend_hash_add_new()` pair. No lookup,
copy, or insertion call was reordered, removed, or had its arguments
or return value altered; the request intern table's capacity and
allocation timing are unchanged, per reviews/221's explicit
instruction not to shrink the table or change the hash implementation
before the hardware trace confirms the insertion boundary.

## Next stage

Awaiting a hardware capture of this thirty-two-flag build. If
`MP:NSR:PERM:MISS` and `MP:NSR:REQ:MISS` both appear (confirming the
string is genuinely new) followed by `MP:AIS:HASH:B` without a
following `:A`, `zend_hash_add_new()`'s underlying allocation is the
failing 32,768-byte request. If instead the failure occurs before
`MP:NSR:ADD:B` (e.g. during `MP:NSR:COPY:B`/`:A`), the copy path in
`zend_init_string_for_interning()` is responsible instead. If this
capture again truncates before reaching a decisive marker, reverting
to a quiet profile (dropping this stage's markers too) remains the
established fallback.
