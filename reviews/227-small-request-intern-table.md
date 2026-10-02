# Stage 227: reduce the request intern table's initial capacity

## Status

Build-only implementation stage. No hardware flash performed, per
reviews/226's explicit instruction that this stage implement the next
experiment and wait for a further hardware capture before any more
source-level changes. All verification below is build/tooling
verification (patch application, symbol tables, string tables, section
sizes, artifact hashes) on the cross-compiled result; no device
interaction was attempted this stage.

## Result

`patches/059-small-request-intern-table.patch` adds a new
off-by-default flag, `MICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE`,
targeting `Zend/zend_string.c`. With the flag undefined, the file is
byte-for-byte identical to its pre-patch state. With it defined,
`zend_init_interned_strings_ht()`'s `zend_hash_init()` call receives
capacity `16` instead of `1024` whenever `permanent == false` (the
request-table path) and unchanged `1024` whenever `permanent == true`
(the permanent-table path). This is this project's first *reduction*
for this allocation, rather than a marker: a narrowly scoped,
reversible experiment directed by reviews/226.

## Starting point

reviews/226 accepted the Stage 222 correction's hardware evidence
(reviews/225-stage-222fix-raw-serial.log, complete, 16,017 bytes/147
lines): `MP:IL:STR:B`, `MP:NSR:B`, `MP:NSR:PERM:MISS`,
`MP:NSR:REQ:MISS`, `MP:NSR:COPY:B`, `MP:NSR:COPY:A`, `MP:NSR:ADD:B`,
and `MP:AIS:HASH:B` all appeared — `MP:AIS:HASH:B` exactly once,
confirming the Stage 222 correction suppressed the permanent-startup
log flood — then `malloc 32768 failed to allocate memory` and panic.
`MP:AIS:HASH:A`, `MP:NSR:ADD:A`, `MP:IL:STR:A`, and
`MICROPHP_RUNTIME_OK` did not appear. Both intern-table lookups
missed, the optional string copy completed, and the failure happened
specifically during `zend_hash_add_new()`'s request-table insertion.
Source inspection traced this to `zend_init_interned_strings_ht()`:
the request table (`CG(interned_strings)`) is initialized with a
1024-entry initial capacity via `zend_hash_init()`, with backing
storage allocated lazily on first insertion — plausibly explaining why
the first request-table insertion cannot fit into the remaining heap,
though the `malloc 32768` message may reflect a lower-level allocator
chunk rather than an exact `HT_SIZE_EX(1024, ...)` accounting.

## Verification performed this stage

- Regenerated `build/php-src` fresh via `scripts/apply-patches.sh`;
  all 59 patches (including the new one) applied cleanly in order.
- `patch -p1 --fuzz=0 --dry-run` then a real apply of the new patch's
  body against the pristine pre-patch `Zend/zend_string.c` applied
  cleanly; the applied result diffed byte-identical against the
  hand-verified working copy.
- `docker compose run --rm -e MICROPHP_DIAG_CFLAGS="..." builder
  scripts/build.sh prepare-php` then `... php`, passing the quiet
  33-flag profile (the prior 32 quiet flags plus
  `MICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE=1`) to both stages. Both
  succeeded on the first attempt with no compile errors.
- `python3 -c "json.load(open('build/platform/compile_commands.json'))..."`
  confirmed exactly 33 `-DMICROPHP_DIAG_*` flags reach `main_php.c`'s
  compile command, ending `...-DMICROPHP_DIAG_STRING_INTERNING_MARKERS=1
  -DMICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE=1`.
- `arm-none-eabi-nm -u build/platform/microphp.elf | wc -l` → `0`
  (no unresolved symbols).
- `arm-none-eabi-nm --size-sort build/platform/microphp.elf | grep -i
  MICROPHP_SCRIPT` → unchanged, `0x4d` (77 bytes).
- `strings build/platform/microphp.elf | grep -xc "<marker>"` for all
  11 existing markers from Stage 222/its correction → exactly `1`
  each, unchanged (this stage adds no new markers). Total `MP:*`
  strings in the ELF: `66`, unchanged.
- `arm-none-eabi-size build/platform/microphp.elf`: text `2320228`,
  data `0`, bss `93464`, dec `2413692`, hex `24d47c` — 8 bytes smaller
  than the Stage 222 correction's candidate (`2320236`), consistent
  with replacing a literal constant with a ternary expression at one
  call site.
- UF2 size: `4633088` bytes, unchanged.
- `sha256sum build/platform/microphp.uf2`:
  `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`
  (64 hex characters confirmed).
- `stat -c '%Y %n'` on the ELF/UF2 vs. `date +%s` confirmed both
  artifacts were freshly produced by this stage's build.

## Chosen change

`patches/059-small-request-intern-table.patch`, adding
`MICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE` as described above. No
existing behavior changes when the flag is undefined.

## Patch dependencies

Applies directly on top of `patches/058-string-interning-markers.patch`
in `patches/series`; no reordering of earlier patches.

## Scope limits observed

Only the one call site reviews/226 named was touched, and only its
capacity argument: `permanent ? 1024 : 16`. The permanent table's
capacity (`1024`), `zend_hash_add_new()` itself, Zend's hash growth
policy, string interning semantics, and every other memory size in
the quiet profile are unchanged. This reduces only the HashTable's
*initial* capacity — it can still grow later via Zend's normal growth
policy if a request interns more than 16 strings; this is not a fixed
ceiling, per reviews/226's explicit framing.

## Next stage

Awaiting a hardware capture of this thirty-three-flag build. If
`MP:AIS:HASH:A` now appears (followed eventually by
`MICROPHP_RUNTIME_OK` or a later marker/failure further downstream),
the reduced initial capacity resolved this specific allocation
failure and the search moves to whatever comes next. If
`MP:AIS:HASH:B` still appears without a following `:A`, the 16-entry
capacity is still insufficient and either a smaller capacity or a
different allocation path is implicated — per this project's standing
rule, no further size change should be made without new hardware
evidence. If this capture truncates before reaching a decisive
marker, reverting to a quieter profile remains the established
fallback.
