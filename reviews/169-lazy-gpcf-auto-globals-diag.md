# Stage 169 (reviews/168 next stage) — lazy $_GET/$_POST/$_COOKIE/$_FILES auto-global diagnostic

Date: 2026-09-28

Status: `patches/048-lazy-gpcf-auto-globals-diag.patch` (new,
`php-src`) adds `MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS`, a new
off-by-default diagnostic that changes only the `jit` argument of the
`_GET`, `_POST`, `_COOKIE`, and `_FILES` `zend_register_auto_global()`
calls in `main/php_variables.c`'s `php_startup_auto_globals()` from
`0` to `1`, deferring their creation to first PHP-visible access
rather than eagerly creating them (and, for `$_COOKIE`, allocating an
unnecessary empty `HashTable`) during `zend_activate_auto_globals()`.
The `_SERVER`/`_ENV`/`_REQUEST` registrations in between, their
callbacks, registration order, `PG(auto_globals_jit)`, symbol-table
capacity, HashTable code, allocator behavior, and the stack boundary
are all untouched. The candidate (all twenty-two Stage 165 flags plus
this new one, twenty-three total) builds cleanly with zero unresolved
symbols; the ELF carries all twenty-three macros and every
previously-established marker exactly once. **Per reviews/168's
explicit instruction, no hardware flash was performed in this
implementation stage.**

## Result

- `main/php_variables.c`'s `php_startup_auto_globals()`: each of the
  four `zend_register_auto_global()` calls for `_GET`, `_POST`,
  `_COOKIE`, and `_FILES` is independently wrapped in `#ifdef
  MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS / #else / #endif`. Under the
  diagnostic, each call's `jit` argument becomes `1`; under `#else`,
  each call is byte-for-byte the original (`jit` `0`). The three
  calls between them (`_SERVER`, `_ENV`, `_REQUEST`) are completely
  untouched, preserving their exact position and
  `PG(auto_globals_jit)`-driven expressions.
- No new marker was added — per reviews/168's explicit instruction,
  Stage 165's existing `MP:HE:AUTOGLOBALS` marker and the existing
  `request RINIT: after php_hash_environment` report remain this
  stage's hardware discriminator.
- All forty-eight patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-three-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 165's decisive
  hardware result ($_GET/$_POST succeeding, $_COOKIE's empty
  HashTable allocation failing) and this stage, and its
  patch-count/list bullet updated from 47 to 48 patches (thirty
  temporary diagnostic patches, `patches/019`-`048`).

## Starting point

`reviews/166-...` (approval) accepted Stage 165 (the allocation-free
auto-global boundary markers, patches/047) for hardware validation.
`reviews/168-codex-review-stage-165-hardware.md` reported the real
hardware transcript (`reviews/167-stage-165-raw-serial.log`): the
established path completed through `zend_activate: success exit`, and
the new markers localized request initialization exactly:

```
MP:HE:ARGV, MP:HE:AG:B, MP:AG:B, _GET, MP:AG:G:B, MP:AG:G:ARR,
MP:AG:G:UP:B, MP:AG:G:UP:A, MP:AG:A, MP:AG:B, _POST, MP:AG:A,
MP:AG:B, _COOKIE, malloc 48 failed to allocate memory, *** PANIC ***
```

`MP:AG:G:UP:A` proved the initial-capacity-8 `EG(symbol_table)`
completed its first real allocation and `_GET`'s insertion; `_POST`
also returned. The failure occurred inside `_COOKIE`, before its
callback returned.

Source localization in the review traced this to
`php_auto_globals_create_cookie()` calling
`sapi_module.treat_data(PARSE_COOKIE, NULL, NULL)`; the default
handler's `PARSE_COOKIE` case immediately calls `array_init(&array)`,
which expands to `zend_new_array(0)`, and `_zend_new_array_0()`
performs `HashTable *ht = emalloc(sizeof(HashTable))`. The observed
48-byte allocation is this empty `$_COOKIE` `HashTable` object itself.
There is no cookie data on this embed target; the allocation only
happens because `$_GET`, `$_POST`, `$_COOKIE`, and `$_FILES` are
registered with hard-coded `jit = 0`, making them eager, even though
Zend already supports callback-backed JIT auto globals —
`$_SERVER`/`$_ENV`/`$_REQUEST` already use `PG(auto_globals_jit)` for
exactly this purpose. reviews/168 directed changing only the `jit`
argument of these four registrations to `1`, deferring creation rather
than removing the superglobals: Zend's existing auto-global lookup
still invokes the same callback on first access.

## Verification performed this stage

- Rebuilt the candidate (forty-eight patches applied, the twenty-two
  Stage 165 flags plus `MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly twenty-three macros: the twenty-two Stage 165 flags plus the
  new one; both detailed telemetry flags remain absent.
- Confirmed via `strings` on the final ELF that all eleven prior
  marker strings (`MP:HE:ARGV`, `MP:HE:AG:B`, `MP:AG:B`, `MP:AG:A`,
  `MP:AG:G:B`, `MP:AG:G:ARR`, `MP:AG:G:UP:B`, `MP:AG:G:UP:A`,
  `MP:HE:AUTOGLOBALS`, `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`) each appear
  **exactly once**, alongside all seven compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) — this patch adds no new
  marker, so the full established set is simply confirmed unchanged.
- FLASH `text` 2,321,612 bytes / `bss` 93,460 bytes (dec 2,415,072, hex
  `0x24d9e0`) — **identical** to Stage 165's own candidate, exactly as
  expected: changing an integer-literal function argument from `0` to
  `1` at four call sites produces no measurable code-size difference.
- `microphp.uf2`: size `4,635,648` bytes (unchanged from Stage 165's);
  SHA-256 (64 hex characters, verified via `awk '{print length($1)}'`
  on the raw `sha256sum` output before transcribing):
  `5ec9562e4663cdf0f98a4bdce04a7fda1a435e968ed411c527e0f62d149841b4`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Each of the four touched call sites in `patches/048`'s diff
  is a pure `#ifdef`/`#else`/`#endif` wrap around one pre-existing
  statement, with that statement preserved verbatim in `#else`; the
  three untouched registrations between them are byte-for-byte
  unchanged. With `MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS` undefined,
  this file is byte-for-byte identical to its pre-patches/048 state.

## Chosen change

`patches/048-lazy-gpcf-auto-globals-diag.patch`, one file
(`main/php_variables.c`): wraps each of the four
`zend_register_auto_global()` calls for `_GET`, `_POST`, `_COOKIE`,
and `_FILES` so the diagnostic build passes `jit = 1` instead of `0`,
while `#else` reproduces each original call byte-for-byte. Introduces
no new reporter, no new marker, and no reordering — the three
untouched registrations between them keep their exact position.

## Patch dependencies

Layered on top of `patches/001`-`047` (all kept active, unchanged).
Touches the same file as `patches/046` and `patches/047`
(`main/php_variables.c`), but a disjoint region (`php_startup_auto_globals()`
vs. `php_hash_environment()`/`php_auto_globals_create_get()`) —
confirmed by `patch --fuzz=0` applying all forty-eight patches cleanly
in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/168's explicit prohibitions: the names, callbacks, callback
bodies, and registration order of all seven auto globals are
unchanged; the `_SERVER`/`_ENV`/`_REQUEST` registrations,
`PG(auto_globals_jit)`, symbol-table capacity, HashTable code,
allocator behavior, and the stack boundary are all untouched; no
superglobal is removed — Zend's existing auto-global lookup still
invokes the same callback on first PHP-visible access. No hardware
flash was performed and no runtime success is claimed in this stage.

## Next stage

Per reviews/168's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture at least 195 seconds of transcript, and
confirm the eager callback loop skips `_GET`, `_POST`, `_COOKIE`, and
`_FILES` while the already-JIT `_SERVER`/`_ENV`/`_REQUEST` remain
deferred under the current configuration. `zend_activate_auto_globals()`
should therefore return, producing `MP:HE:AUTOGLOBALS` followed by
`request RINIT: after php_hash_environment`. Continue recording
through the rest of request startup, PHP evaluation, success output,
or the next exact failure. Do not combine this with another memory
reduction.
