# Stage 222 correction: scope MP:AIS:HASH to the request path only

## Status

Build-only correction stage, responding directly to reviews/223's
"changes requested before hardware testing" verdict on Stage 222. No
hardware flash performed in this stage either, consistent with every
prior build-only stage in this project.

## Finding accepted

reviews/223 found that `zend_add_interned_string()` in
`Zend/zend_string.c` is shared by the permanent intern table (callers
pass `flags == IS_STR_PERMANENT`) and the request intern table
(callers pass `flags == 0`). `patches/058-string-interning-markers.patch`'s
original `MP:AIS:HASH:B`/`MP:AIS:HASH:A` markers fired unconditionally
inside that shared helper, so they also fired during
`zend_interned_strings_init()`'s startup population of the permanent
table (the empty string, all 256 one-byte strings, and known
strings) -- 500+ extra serial lines before any request begins. That
defeats the quiet-profile purpose established in reviews/212/213 and
risks another truncated USB capture. This is accepted as correct and
is now fixed.

## Fix

Confirmed every caller of `zend_add_interned_string()` in the pinned
source and the `flags` value each passes:

| Caller | flags |
| --- | --- |
| `zend_new_interned_string_permanent()` | `IS_STR_PERMANENT` |
| `zend_new_interned_string_request()` | `0` |
| `zend_string_init_interned_permanent()` | `IS_STR_PERMANENT` |
| `zend_string_init_interned_request()` | `0` |

Guarded only the two marker calls on `flags == 0`, leaving
`zend_hash_add_new(interned_strings, str, &val)` itself unconditional,
unchanged, and in its original position:

```c
#ifdef MICROPHP_DIAG_STRING_INTERNING_MARKERS
extern void microphp_compact_marker(const char *marker);
	if (flags == 0) {
		microphp_compact_marker("MP:AIS:HASH:B");
	}
	zend_hash_add_new(interned_strings, str, &val);
	if (flags == 0) {
		microphp_compact_marker("MP:AIS:HASH:A");
	}
#else
	zend_hash_add_new(interned_strings, str, &val);
#endif /* MICROPHP_DIAG_STRING_INTERNING_MARKERS */
```

All other Stage 222 markers (`MP:NSR:*` in
`zend_new_interned_string_request()`) are untouched -- they already
lived only inside that request-path function, not inside a function
shared with permanent startup, so reviews/223 did not flag them.

## Permanent initialization produces no MP:AIS output under the new guard

This cannot be shown by `strings` on the linked ELF: the marker
strings remain present in the binary's string table regardless of
whether the `flags == 0` runtime condition is ever true (a string
literal referenced from dead-at-runtime-for-this-path code is still
linked in). The guard is a runtime behavior, not a link-time
presence/absence fact, so it is verified here directly from the
source instead: the four-caller table above was built by grep'ing
every call site of `zend_add_interned_string()` in
`build/php-src/Zend/zend_string.c` and reading each one's third
argument in context, confirming the two permanent-table callers both
pass `IS_STR_PERMANENT` (so `flags == 0` is false for them and the
markers do not fire) and the two request-table callers both pass `0`
(so the markers fire only for them).

## Verification performed this stage

- Regenerated `build/php-src` fresh via `scripts/apply-patches.sh`;
  all 58 patches (including the corrected one) applied cleanly in
  order.
- `patch -p1 --fuzz=0 --dry-run` then a real apply of the corrected
  diff body against the pristine pre-patch `Zend/zend_string.c`
  applied cleanly; the applied result diffed byte-identical against
  the hand-verified working copy.
- `docker compose run --rm -e MICROPHP_DIAG_CFLAGS="..." builder
  scripts/build.sh prepare-php` then `... php`, passing the same
  quiet 32-flag profile as Stage 222 to both stages. Both succeeded
  on the first attempt with no compile errors.
- Confirmed via `build/php-src/Makefile`'s `CFLAGS_CLEAN` that
  `-DMICROPHP_DIAG_STRING_INTERNING_MARKERS=1` reaches the PHP
  library build, and via
  `python3 -c "json.load(open('build/platform/compile_commands.json'))..."`
  that exactly 32 `-DMICROPHP_DIAG_*` flags reach `main_php.c`'s
  compile command, ending the same as Stage 222.
- `arm-none-eabi-nm -u build/platform/microphp.elf | wc -l` → `0`
  (no unresolved symbols).
- `arm-none-eabi-nm --size-sort build/platform/microphp.elf | grep -i
  MICROPHP_SCRIPT` → unchanged, `0x4d` (77 bytes).
- `strings build/platform/microphp.elf | grep -xc "<marker>"` for all
  11 markers (the same set as Stage 222) → exactly `1` each, as
  expected per the note above (string presence, not runtime firing).
  Total `MP:*` strings in the ELF: `66`, unchanged from Stage 222.
- `arm-none-eabi-size build/platform/microphp.elf`: text `2320236`,
  data `0`, bss `93464`, dec `2413700`, hex `24d484` -- 40 bytes
  smaller than Stage 222's unguarded candidate (`2320276`), consistent
  with replacing two unconditional marker calls with two
  guarded (`if (flags == 0) { ... }`) ones in the compiled object.
- UF2 size: `4633088` bytes, unchanged from Stage 222 (same page
  count).
- `sha256sum build/platform/microphp.uf2`:
  `f74e380dd2ecb7ca125def25014cbef532dcd00516ff1a4d72fa3585171ed4f5`
  (64 hex characters confirmed; differs from Stage 222's hash as
  expected, since the object code changed).
- `stat -c '%Y %n'` on the ELF/UF2 vs. `date +%s` confirmed both
  artifacts were freshly produced by this stage's build.

## Scope limits observed

Only the two marker calls reviews/223 identified were guarded. The
`zend_hash_add_new()` call itself was not touched, moved, or made
conditional. No other Stage 222 marker, no literal-array growth
marker, and no allocation size anywhere in the quiet 32-flag profile
was changed.

## Next stage

Awaiting Codex re-review of this corrected candidate
(`patches/058-string-interning-markers.patch`, revised) before any
hardware flash is considered.
