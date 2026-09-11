# Stage 061 (reviews/060 next stage) — Generic MINIT heap reports, date omission, and curated standard functions

Date: 2026-09-11

Status: `patches/024-date-and-curated-standard-diag.patch` (new,
`php-src`) adds heap reports around every module's MINIT (not only
Core's own registration substeps), replaces Stage 58's all-or-nothing
`MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` with a curated, two-function
diagnostic table (`count()`, `strtoupper()`) built at compile time
inside `ext/standard/basic_functions.c` itself, and adds a new,
dependency-verified `MICROPHP_DIAG_SKIP_DATE_MODULE` diagnostic. Both
the normal (diagnostics-off) baseline and the combined diagnostic
candidate (date omitted + curated standard) build cleanly with zero
unresolved symbols and no new warnings; the candidate also recovers a
substantial, previously-unmeasured amount of **FLASH** (not just
runtime heap), a side effect of the curated table making `ext/standard`'s
~700 unused function bodies dead code for `--gc-sections` to discard.
**The diagnostic candidate UF2 has not yet been flashed or observed on
real hardware** — the connected Pico 2 W is in application-USB mode
(`2e8a:0009`), and the flash-and-capture cycle is the next action for
whoever has physical hardware access.

**Correction (added by Stage 63, per
`reviews/062-codex-review-date-curated-standard.md`):** the "Steps
needed for hardware verification" section below originally claimed the
embedded test script's closure/loop check would fail with an
undefined-function error under the curated standard table, since "most
standard functions were removed." This is wrong: the script's only
`ext/standard` dependencies are `strtoupper()` and `count()`, both
retained; the closure/loop check itself is pure PHP language (no
`ext/standard` call at all). This candidate can reach the exact
`MICROPHP_RUNTIME_OK` marker if startup completes. See the corrected
step 3 below and `reviews/064-codex-review-stage-061-hardware.md` for
the real hardware result (Reflection's MINIT is the next boundary, not
a script-level function-lookup failure).

## Result

- `Zend/zend_API.c`: an `extern void microphp_heap_report(const char
  *phase);` declaration and a before/after heap-report pair around the
  one call site every module's MINIT passes through
  (`module->module_startup_func(...)`, already instrumented with
  plain-text-only markers since `patches/020`) — giving every one of
  `date`/`pcre`/`hash`/`json`/`random`/`reflection`/`standard`/`spl`/`uri`
  the same heap-number visibility Core's own registration substeps
  already had.
- `main/main.c`: `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` (Stage 58's
  all-or-nothing runtime mutation) is retired — its measurement purpose
  is served, per reviews/060's own framing. A new
  `MICROPHP_DIAG_SKIP_DATE_MODULE` diagnostic, off by default, skips
  `date`'s entire module registration (not just its function table) in
  `php_register_extensions()`'s existing loop.
- `ext/standard/basic_functions.c`: `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS`,
  off by default, swaps `basic_functions_module`'s `functions` field at
  compile time to a new two-entry `zend_function_entry[]` (`count()`,
  `strtoupper()`) instead of the full `ext_functions[]` table.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to
  reference both new macros.
- All twenty-four patches apply cleanly. Both the baseline and the
  combined-diagnostic candidate compile with zero new warnings (every
  warning present in both, including `Zend/zend_API.c`'s several
  pre-existing `%d`/`uint32_t` format warnings, is confirmed present in
  earlier stages' saved build logs) and link with zero unresolved
  symbols; no FLASH/RAM overflow diagnostic appeared for either.
- Baseline: FLASH text 2,702,140 bytes. Diagnostic candidate
  (`MICROPHP_DIAG_SKIP_DATE_MODULE=1 MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`):
  FLASH usage 2,379,396/4,194,304 bytes (**56.7%, 1,814,908 bytes
  free** — 318,368 bytes less than baseline). This FLASH recovery was
  not anticipated from Stage 58's own all-or-nothing experiment (which
  only nulled `functions` at runtime, leaving `ext_functions[]` — and
  therefore every one of its ~700 referenced function bodies — still
  reachable and FLASH-resident): curating the table at compile time
  means nothing outside `ext/standard` references `ext_functions[]`
  anymore, so `--gc-sections` can discard both the array and every
  function body it alone kept alive. Main-bank RAM (static, link-time)
  usage: 104,800/524,288 bytes (20.0%, 419,488 bytes free) — essentially
  unchanged, as expected (module registration's *runtime* heap cost is
  not visible in this static figure).
- Diagnostic candidate `microphp.uf2` SHA-256:
  `f99c750abff6603bc41beebefc6acc7fba01446f63be54b92c0c8ae8620caa1e`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1 -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1"`).
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.

## Starting point

`reviews/059-codex-review-ini-standard-ab.md` accepted Stage 58's ini
split and standard A/B diagnostic for hardware flashing.
`reviews/060-codex-review-standard-ab-hardware.md` reported the captured
transcript: the ini interval attributes as PHP core ini entries (77,824
bytes, including a 69,632-byte `_sbrk` request) plus Zend ini entries
(another 69,632-byte `_sbrk` request) — `php_init_config()` itself is
not responsible. With `ext/standard`'s function table skipped, the
diagnostic recovered exactly 86,016 bytes and 21 fewer `_sbrk` calls,
leaving 114,688 bytes at Core MINIT entry — enough for **every** Core
registration to complete (interfaces +12,288, default exception
+32,768, iterator wrapper/closure/weakref/`stdClass` +0, generator
+8,192, attribute +12,288, enum +4,096), ending with 45,056 bytes free.
The transcript then reached `MINIT: module 'date' starting...` with no
completion marker — the next runtime boundary is inside `date`'s own
MINIT. The review directed: heap reports around every module's MINIT
(not only Core's), a reversible, dependency-verified date-omission
diagnostic, and replacing the all-or-nothing standard skip with a
curated function table retaining the current script's required
functions.

## Investigation (per the review's required work)

- **Generic module-MINIT heap reports**: confirmed (Stage 048's own
  investigation, re-verified) that `Zend/zend_API.c`'s
  `zend_startup_module_ex()` is the one function every module's MINIT
  passes through; adding the same before/after `microphp_heap_report()`
  pattern already used for Core's registration substeps required only
  one new `extern` declaration and two new calls, no restructuring.
- **`date` omission safety** (review item 3's explicit "verify"
  requirement):
  - Dependency check: `grep -rn 'MODULE_DEP.*date\|ZEND_MOD_REQUIRED("date")\|ZEND_MOD_OPTIONAL("date")'`
    across every `ext/*/php_*.c`/`ext/*/*.c` found exactly one match,
    `ext/soap/soap.c:321: ZEND_MOD_REQUIRED("date")` — and `ext/soap` is
    confirmed not built in this target (not part of
    `php_builtin_extensions[]`). None of the nine retained extensions
    declare any dependency on `date`.
  - Globals-initialization check: `ext/date/php_date.c`'s
    `PHP_GINIT_FUNCTION(date)` sets exactly three globals
    (`default_timezone`, `timezone`, `tzcache`) to `NULL` — since
    `php_date_globals date_globals;` is a plain static (non-ZTS)
    struct, its fields are already zero/`NULL` by the C runtime's own
    static initialization *before* GINIT would ever run; skipping
    GINIT changes nothing observable.
  - C-API call-site check: `main/main.c` (error-log timestamp
    formatting), `ext/standard/mail.c` (the retained `mail.log` audit
    block), and `ext/standard/head.c` (`header()`'s `Expires:` handling)
    all call `php_format_date()` directly by symbol — an ordinary,
    always-linked C function, reachable and compiled regardless of
    whether `date`'s module is ever registered. Read `php_format_date()`
    → `get_timezone_info()` → `guess_timezone()` in full:
    `guess_timezone()` checks `DATEG(timezone)` (NULL), then
    `DATEG(default_timezone)` (NULL, taking the `cfg_get_entry("date.timezone", ...)`
    branch, which returns nothing since that ini directive is normally
    registered by `date`'s own MINIT — also skipped), and falls through
    to the literal `return "UTC";`. This chain is NULL-safe end to end;
    omitting `date`'s registration cannot crash it, only changes its
    timezone-name fallback (already "UTC" in the common case where no
    explicit timezone was configured anyway).
- **Why the curated table must live in `ext/standard/basic_functions.c`,
  not `main/main.c`**: `zif_count`/`zif_strtoupper` (the plain C
  functions, via `ZEND_FUNCTION(name)` → `ZEND_NAMED_FUNCTION(zif_##name)`,
  which expands to an ordinary externally-linked function with no
  `static`) could be forward-declared and referenced from anywhere, but
  their matching arginfo tables (`arginfo_count`; `arginfo_strtoupper`,
  a `#define` alias for `arginfo_base64_encode`'s identical
  single-string-argument shape) are declared `static const
  zend_internal_arg_info` by the `ZEND_BEGIN_ARG_*` macro family in the
  generated `basic_functions_arginfo.h` — confirmed by reading
  `Zend/zend_API.h`'s macro definitions directly. A `static` array has
  no external linkage, so `main/main.c` cannot reference it; the curated
  `zend_function_entry[]` (which must pair a `zif_*` pointer with its
  matching `arginfo_*` pointer) has to be assembled inside the same
  translation unit where the arginfo is visible — i.e.
  `basic_functions.c` itself, swapped into
  `basic_functions_module.functions` at its own struct-literal
  definition, at compile time rather than as a `main.c`-side runtime
  mutation.
- **FLASH recovery, explained**: Stage 58's `functions = NULL` mutation
  happened at *runtime*, after `ext_functions[]` (and therefore every
  one of its ~700 referenced `zif_*` function bodies) was already
  compiled and linked — `--gc-sections` cannot know at link time that a
  runtime mutation will later make an array unused, so nothing was
  discarded, and Stage 58's own measurements (correctly) showed
  essentially no FLASH change. This stage's curated table changes which
  array is referenced from `basic_functions_module` at the *source*
  level, before the linker ever runs — once nothing outside
  `ext/standard` references `ext_functions[]`, `--gc-sections` discards
  the array and, transitively, every function body only it kept
  reachable, recovering 318,368 bytes of FLASH as an unplanned side
  benefit of the correct diagnostic design.

## Chosen change

`patches/024-date-and-curated-standard-diag.patch`, three files:

- **`Zend/zend_API.c`**: `extern void microphp_heap_report(const char
  *phase);` plus a `char microphp_minit_phase_buf[96]` local and two
  `snprintf`+`microphp_heap_report` calls bracketing the existing
  `module->module_startup_func(...)` call — the existing plain-text
  markers, `FAILURE` check, `zend_error_noreturn` call, and
  `EG(current_module)` reset are all unchanged.
- **`main/main.c`**: the `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` block
  and its `microphp_diag_maybe_skip_standard_functions()` helper are
  removed; a new `#ifdef MICROPHP_DIAG_SKIP_DATE_MODULE` block in
  `php_register_extensions()`'s loop reports a
  `"register_extensions: skipped date (diagnostic)"` phase and
  `continue`s past `date` entirely, before the existing before/after
  report pair would otherwise run for it.
- **`ext/standard/basic_functions.c`**: a new `#ifdef
  MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS` block defines
  `microphp_diag_curated_standard_functions[]` (`ZEND_RAW_FENTRY("count",
  zif_count, arginfo_count, ZEND_ACC_COMPILE_TIME_EVAL, NULL, NULL)`,
  the same for `strtoupper`, then `ZEND_FE_END`), and
  `basic_functions_module`'s `functions` field is `#ifdef`-swapped
  between this curated table and the original `ext_functions`.
  `standard_deps[]`, `PHP_MINIT(basic)`/`PHP_RINIT(basic)`/etc., and
  every other field are unchanged.

`scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment now shows both new
macros together as the example invocation.

No PHP feature, module lifecycle, dependency declaration, or default
(diagnostics-off) build behavior changed — confirmed by the
diagnostics-off baseline rebuild matching Stage 58's own baseline
figures closely (small growth from the added heap-report calls
themselves) and by zero new warnings in either configuration.

## Patch dependencies

Layered on top of `patches/019`-`023` (all kept active except the
specific `MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS` block this patch
retires). Independent of every other patch.

## Before / after evidence

### Build/link outcome

| | Baseline (both diagnostics off) | Combined candidate (date skipped + curated standard) |
|---|---|---|
| Patches applied | 24 | 24 |
| `MICROPHP_DIAG_CFLAGS` | unset | `-DMICROPHP_DIAG_SKIP_DATE_MODULE=1 -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1` |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| FLASH usage (text) | 2,702,140 bytes (64.3%) | 2,379,396 bytes (**56.7%**, −318,368 bytes) |
| RAM usage (static, through heap end) | ~104,868 bytes (20.0%) | 104,800 bytes (20.0%) |
| New compiler warnings | none | none |

### Real-hardware state at the end of this stage

Not yet observed. The connected Pico 2 W (application USB `2e8a:0009`,
same board identified in every prior hardware stage) has not yet had
this stage's diagnostic UF2 transferred to it.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive,
   USB ID `2e8a:000f`).
2. Verify the UF2's SHA-256 is
   `f99c750abff6603bc41beebefc6acc7fba01446f63be54b92c0c8ae8620caa1e`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware (application USB `2e8a:0009`, serial `74CBADE893B9FB1E`).
3. Capture serial from the earliest available boot output through
   `Out of mem`, a later module's MINIT failure, or
   `MICROPHP_RUNTIME_OK`. **Correction (added by Stage 63, per
   reviews/062-codex-review-date-curated-standard.md): the sentence
   originally here claiming the script's closure/loop check would fail
   with an undefined-function error was wrong.** The embedded test
   script's checks are arithmetic, `strtoupper()`, `count()`, a named
   function call, and a closure with a loop — only `strtoupper()` and
   `count()` call into `ext/standard` at all, and both are retained by
   the curated table; the closure/loop check itself uses only PHP
   language features (variables, a `for` loop, arithmetic), calling no
   `ext/standard` function whatsoever. This candidate can therefore
   reach the exact `MICROPHP_RUNTIME_OK` marker if startup completes,
   with no undefined-function error expected from the script itself.
   Preserve the complete raw transcript in the repository.
4. Read every `module MINIT: before/after <name>` line (now present for
   every module, not only Core) to see whether `date`'s omission is
   confirmed skipped cleanly and whether `pcre`/`hash`/`json`/`random`/
   `reflection`/`spl`/`uri`/`standard`'s MINITs all complete with the
   curated function table in place.
5. Compare the pre-`zend_startup_modules()` and post-Core totals against
   Stage 58's own hardware figures (114,688 bytes at Core MINIT entry,
   45,056 bytes free after Core) to quantify how much additional heap
   `date`'s omission and the curated table recover beyond Stage 58's own
   measurement.
6. Record the furthest phase reached — RINIT, script evaluation, or a
   specific check failure — as the next boundary to investigate.

## Scope limits observed

Per the review's explicit prohibitions: Core's classes and exception
semantics are untouched; `pcre`, `hash`, `json`, `random`, `reflection`,
`spl`, `standard`'s module lifecycle, and `uri` are all still registered
and unchanged (only `standard`'s PHP-visible function *table* is
curated, and only `date`'s module registration is skipped, both fully
reversible and off by default); no ini directive was suppressed this
stage (Stage 58's ini split remains the only ini-related
instrumentation; item 7's full ini curation is explicitly deferred,
matching reviews/060 item 8's own allowance: "ini behavior unchanged for
this next candidate unless the curated ini design is complete").

## Next stage

Once the real transcript confirms `date`'s omission is safe on hardware
and shows how far startup now advances with the curated standard table
in place, the following stage should: (a) if a new boundary appears
(e.g. inside another module's MINIT, RINIT, or script evaluation),
localize and address it using the same before/after checkpoint pattern;
(b) begin the ini-table curation work explicitly deferred here (mapping
every retained directive to its consumer/default, per review item 7);
(c) revisit whether `pcre`, `hash`, `json`, `random`, `reflection`,
`spl`, or `uri` have their own recoverable heap costs worth curating,
following the same dependency-evidence-first approach used for `date`
and `standard` here; and (d) continue toward `MICROPHP_RUNTIME_OK` once
enough heap is confirmed available end to end.
