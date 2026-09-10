# Stage 058 (reviews/057 next stage) — Ini interval split and standard-registration A/B diagnostic

Date: 2026-09-10

Status: `patches/023-ini-split-and-standard-diag.patch` (new, `php-src`)
splits reviews/057's bundled 147,456-byte "config and ini-entry
registration" interval into three independently measured checkpoints,
and adds a reversible, off-by-default diagnostic
(`MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS`) that skips `ext/standard`'s
~700-entry function-table registration entirely, to measure its real
heap cost in isolation. `scripts/build.sh` gained an optional,
empty-by-default `MICROPHP_DIAG_CFLAGS` hook to enable it without
changing normal build behavior. Both the normal (diagnostic-off)
baseline and the diagnostic-enabled candidate build cleanly with zero
unresolved symbols and no new warnings. **The diagnostic candidate UF2
has not yet been flashed or observed on real hardware** — the connected
Pico 2 W is in application-USB mode (`2e8a:0009`), and the
flash-and-capture cycle is the next action for whoever has physical
hardware access. Per reviews/057's own item 8, only this one candidate
(diagnostic enabled) is prepared for the next flash — no exclusion is
implemented in this evidence-collection stage.

## Result

- `main/main.c`: two new `microphp_heap_report()` checkpoints
  (`after php_init_config`, `after zend_register_ini_entries_ex (core
  ini)`) inserted between the existing `after main-symbol/binary init`
  and the renamed `after zend_register_standard_ini_entries (zend ini)`
  checkpoint — splitting the previously bundled interval into three.
- `main/main.c`: a new, off-by-default `#ifdef
  MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` block adds
  `microphp_diag_maybe_skip_standard_functions()`, called from
  `php_register_extensions()` immediately before registering each
  module, which sets `standard`'s `zend_module_entry.functions` to
  `NULL` when the macro is defined — otherwise fully inert.
- `scripts/build.sh`: `MICROPHP_DIAG_CFLAGS` (empty by default) appended
  to `prepare-php`'s `CFLAGS`, so the diagnostic macro (or a future one)
  can be enabled per-build without editing the script.
- All twenty-three patches apply cleanly. Both variants build with zero
  new warnings (the one warning present in both,
  `OnSetFacility`'s pre-existing `facility` unused-variable warning, is
  confirmed present since Stage 42) and zero unresolved symbols; the
  compile log confirms `-DMICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS=1` is
  actually present in the diagnostic build's compile commands.
- Baseline (diagnostic off): FLASH text 2,702,020 bytes. Diagnostic
  build: FLASH text 2,702,052 bytes (32 bytes larger, from the added
  diagnostic function itself — this experiment removes a *runtime*
  registration step, not any compiled code, so no FLASH reduction is
  expected or claimed).
- Diagnostic candidate: FLASH usage 2,697,996/4,194,304 bytes (64.3%,
  1,496,308 bytes free); main-bank RAM (static, link-time) usage
  104,868/524,288 bytes (20.0%, 419,420 bytes free) — both essentially
  unchanged from Stage 55, as expected (this experiment only affects
  *runtime* heap consumption during MINIT, which the static link-time
  RAM figure does not capture). No FLASH/RAM overflow diagnostic
  appeared for either variant.
- Diagnostic candidate `microphp.uf2` SHA-256:
  `b89e67521568a8d761d2d17b82c5fc48a4d6c1b0d3be1db3a42056e2cbbf7fef`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS=1"
  docker compose run --rm -e MICROPHP_DIAG_CFLAGS builder ./scripts/build.sh prepare-php`
  then `... build.sh php`).
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.

## Starting point

`reviews/057-codex-review-pre-core-hardware-accounting.md` accepted
Stage 55's hardware verification and reported a measured table that
reconciled the full 392,796-byte pre-Core high-water mark exactly across
checkpoints, identifying three dominant growth intervals:
`zend_startup()` (151,552 bytes), the bundled ini-registration interval
(147,456 bytes, including one single 69,632-byte `_sbrk` request whose
origin among its three sub-calls could not be attributed), and internal
extension registration culminating in `standard` (86,016 bytes; every
other extension showed a zero `_sbrk` delta). The review explicitly
cautioned that a zero delta does not prove zero cost (newlib's allocator
may satisfy a later request from space already obtained earlier) and
directed: split the ini interval into independently measured operations,
build explicit A/B configurations to measure `ext/standard`'s
recoverable heap, and inventory its function/dependency surface — all
without implementing any exclusion yet.

## Investigation (per the review's required work)

- **Why the ini interval matters**: `main/main.c`'s own `PHP_INI_BEGIN()`
  table (read in full) has 85 directives; `Zend/zend_ini.c`'s adds
  roughly another two dozen. Each registered `zend_ini_entry` costs a
  struct plus a hash bucket plus (for non-`NULL` string defaults) a
  duplicated `zend_string` — a rough estimate of a few KB total for
  ~110 entries, nowhere near the observed 147,456 bytes. This mismatch,
  plus the isolated single 69,632-byte `_sbrk` request reviews/057
  flagged, is why splitting the interval matters: it very plausibly
  attributes to newlib's own allocator requesting a larger-than-strictly-
  needed chunk from the OS at the first sufficiently large allocation
  (unrelated to how many ini directives exist), not to the ini table
  size itself — but this cannot be confirmed without the split
  checkpoints' `sbrk_calls`/`last_sbrk_incr` data from a real capture.
  Deliberately not guessing an ini-suppression list yet: implementing
  one now, before knowing whether `php_init_config()`,
  `zend_register_ini_entries_ex()`, or
  `zend_register_standard_ini_entries()` is actually responsible for the
  single large request, risks the same "obscures the real cause"
  mistake this investigation has been correcting stage over stage.
- **`ext/standard`'s function-table registration cost, isolated**:
  confirmed via `Zend/zend_API.c`'s `zend_register_module_ex()`
  (`if (module->functions && zend_register_functions(...))`) that a
  `NULL` `functions` pointer skips the entire registration call, not a
  partial/best-effort skip. `zend_register_internal_module()` inserts
  the *pointer* passed to it into `module_registry` (`zend_hash_add_ptr`),
  not a copy, so mutating `phpext_standard_ptr`'s (declared in
  `ext/standard/basic_functions.c`) `functions` field via this
  diagnostic mutates the single shared static instance for the rest of
  the process's lifetime — acceptable for a one-shot diagnostic boot
  with no expectation of needing the original value back.
- **`ext/standard` dependency inventory (review item 6)**: confirmed via
  direct source inspection that **both `strtoupper()` and `count()` are
  implemented in `ext/standard`** (`ext/standard/string.c` and
  `ext/standard/array.c:661`'s `PHP_FUNCTION(count)` respectively, not a
  Zend/core builtin) — so the current embedded test script
  (`platform/pico/main_php.c`) requires `ext/standard`'s PHP-visible
  function table for both of its non-trivial checks; a real (non-
  diagnostic) removal of `standard`'s functions would break the script
  as it stands today. Separately, `grep -rl 'ext/standard/'` across
  `Zend/*.c` and `main/*.c`/`main/streams/*.c` found eighteen core files
  including at least one `ext/standard/` header (`Zend/zend_system_id.c`;
  `main/fopen_wrappers.c`, `main/main.c`, `main/network.c`,
  `main/output.c`, `main/php_ini.c`, `main/php_variables.c`,
  `main/snprintf.c`, `main/spprintf.c`; every file in
  `main/streams/`). These are **C-level dependencies on `ext/standard`'s
  internal APIs** (e.g. stream wrapper implementations, `php_mail()`,
  string/URL-encoding helpers) called directly by symbol name — this
  diagnostic's `functions = NULL` mutation does not affect any of them,
  since C function calls do not go through the PHP function table at
  all. This confirms the review's own framing: `ext/standard`'s function
  table (PHP-script-visible names) and its internal C API (core-code
  dependencies) are two separate things, and this diagnostic isolates
  the cost of only the former.

## Chosen change

`patches/023-ini-split-and-standard-diag.patch`, one file
(`main/main.c`):

- Two new `microphp_heap_report()` calls (see Result above) splitting
  the ini interval into: `after php_init_config`, `after
  zend_register_ini_entries_ex (core ini)`, and the renamed `after
  zend_register_standard_ini_entries (zend ini)`.
- `#ifdef MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` guards a new static
  helper and its one call site inside `php_register_extensions()`'s
  existing loop (added by `patches/022`), immediately before the
  existing before/after heap-report pair for each module — so the
  diagnostic build's `register_extensions: before/after standard` report
  reflects the *reduced* registration, letting the delta be read
  directly from the same transcript format already established.

`scripts/build.sh`: `MICROPHP_DIAG_CFLAGS` (default empty) appended to
`prepare-php`'s `CFLAGS` construction; unset or empty reproduces the
exact prior build.

Neither change alters module registration order, MINIT/RINIT lifecycle,
return-value handling, or any PHP-visible behavior when the diagnostic
macro is undefined (the default) — confirmed by the clean,
warning-identical baseline rebuild.

## Patch dependencies

Layered on top of `patches/019`-`022` (all kept active, unchanged).
Independent of every other patch.

## Before / after evidence

### Build/link outcome

| | Baseline (diagnostic off) | Diagnostic candidate |
|---|---|---|
| Patches applied | 23 | 23 |
| `MICROPHP_DIAG_CFLAGS` | unset | `-DMICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS=1` |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| FLASH usage (text) | 2,702,020 bytes | 2,702,052 bytes (+32) |
| RAM usage (static, through heap end) | unchanged from Stage 55 | 104,868 bytes (20.0%, 419,420 free) |
| New compiler warnings | none | none |

The 32-byte FLASH growth is the diagnostic helper function itself; this
experiment targets *runtime* heap, which the static link-time RAM figure
above does not measure — the actual recovered heap can only be read from
the diagnostic build's own `register_extensions: before/after standard`
`used`/`sbrk_calls` telemetry on real hardware.

### Real-hardware state at the end of this stage

Not yet observed. The connected Pico 2 W (application USB `2e8a:0009`,
same board identified in every prior hardware stage) has not yet had
this stage's diagnostic UF2 transferred to it.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive,
   USB ID `2e8a:000f`).
2. Verify the UF2's SHA-256 is
   `b89e67521568a8d761d2d17b82c5fc48a4d6c1b0d3be1db3a42056e2cbbf7fef`
   immediately before copying `build/platform/microphp.uf2` (built with
   `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS=1`) onto that drive; the board
   flashes and reboots automatically into the new firmware (application
   USB `2e8a:0009`, serial `74CBADE893B9FB1E`).
3. Capture serial from the earliest available boot output through
   `Out of mem` (or further, if enough heap was recovered) or through
   `MICROPHP_RUNTIME_OK`. Preserve the complete raw transcript in the
   repository — do not summarize away any `HEAP[...]`/
   `register_extensions:`/`malloc`/`calloc`/`realloc` line.
4. Read the three new ini-sub-interval checkpoints
   (`after php_init_config`, `after zend_register_ini_entries_ex (core
   ini)`, `after zend_register_standard_ini_entries (zend ini)`) to
   attribute the previously bundled 147,456 bytes and the single
   69,632-byte `_sbrk` request to one of the three specific calls.
5. Compare `register_extensions: before standard`'s `used` against
   `register_extensions: after standard`'s `used` to read the exact heap
   recovered by skipping the function-table registration, and compare
   against Stage 55's 86,016-byte baseline figure for the same interval.
6. If enough heap was recovered to get past `zend_register_default_exception()`
   (Stage 52's failure point) and further into or past Core's remaining
   registrations, note exactly how far startup now advances — this
   would be the first evidence of a viable path toward
   `MICROPHP_RUNTIME_OK`, though this diagnostic build's total removal
   of `standard`'s functions is not itself a shippable configuration
   (see the dependency inventory above).

## Scope limits observed

Per the review's explicit prohibitions: no exclusion is implemented in
this evidence-collection commit — the standard-skip diagnostic is
off-by-default and framed throughout as measurement only, not a proposed
final design; the 88-byte failing allocation and Core's exception
semantics are untouched; no ini entry was actually suppressed yet
(deliberately deferred pending the new split-checkpoint data, per the
reasoning above); `date`, `pcre`, `hash`, `json`, `random`, `reflection`,
`spl`, and `uri` are all unchanged.

## Next stage

Once the real transcript attributes the ini interval's 69,632-byte
`_sbrk` request to one of its three sub-calls and reports the exact heap
recovered by skipping `standard`'s function-table registration, the
following stage should: (a) if the ini interval's large request
attributes to a specific, provably-unnecessary cause, address it
directly; (b) design a curated minimal `ext/standard` function set
(retaining the module's lifecycle and internal C API, per the review's
explicit preference) sized to cover the current script's needs
(`strtoupper`, `count`) plus whatever other core/stream dependencies are
confirmed necessary, rather than the all-or-nothing skip used for
measurement here; and (c) re-run the full runtime test toward
`MICROPHP_RUNTIME_OK` once a heap-fitting, still-functional configuration
is identified.
