# Stage 069 (reviews/068 next stage) — URI minimal-module diagnostic

Date: 2026-09-11

Status: `patches/026-uri-minimal-module-diag.patch` (new, `php-src`) adds
`MICROPHP_DIAG_MINIMAL_URI_MODULE`, a new off-by-default diagnostic in
`ext/uri/php_uri.c` that keeps the `uri` module registered under its
normal name (satisfying `ext/standard`'s required dependency on it) while
replacing `PHP_MINIT_FUNCTION(uri)` and `PHP_MSHUTDOWN_FUNCTION(uri)`
with the smallest safe no-op lifecycle for this embedded test. Both the
diagnostics-off baseline and the combined four-flag candidate (date
omitted + standard curated + Reflection omitted + minimal uri) build
cleanly with zero unresolved symbols; the compile log confirms all four
diagnostic macros are actually present in the candidate's compile
commands for `main.c`, `basic_functions.c`, and `php_uri.c`. **The
candidate UF2 has not yet been flashed or observed on real hardware** —
performing that flash-and-capture cycle is the next action for whoever
has physical hardware access.

## Result

- `ext/uri/php_uri.c`: `PHP_MINIT_FUNCTION(uri)` and
  `PHP_MSHUTDOWN_FUNCTION(uri)` are each wrapped in
  `#ifdef MICROPHP_DIAG_MINIMAL_URI_MODULE / #else / #endif`. Under the
  diagnostic, MINIT does nothing but `return SUCCESS` (no class
  registration, no object-handler setup, no `zend_hash_init(&uri_parsers,
  ...)`, no parser registration) and MSHUTDOWN does nothing but `return
  SUCCESS` (no `zend_hash_destroy(&uri_parsers)`). Under `#else`, both
  functions are byte-for-byte identical to the pre-existing code. The
  `uri_module_entry` struct literal itself is untouched — both
  configurations wire `PHP_MINIT(uri)`/`PHP_MSHUTDOWN(uri)`, `uri_deps`,
  and the literal name `"uri"` exactly as before.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show the
  full four-flag combination as the current proven/candidate invocation.
- All twenty-six patches apply cleanly to a clean checkout of the pinned
  `php-src` submodule (`git -C php-src status --porcelain` is empty
  throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 65's own baseline — this patch adds no code to the
  diagnostics-off path beyond a comment, and the rebuilt baseline
  reproduced the exact same size and the exact same pre-existing warning
  set (see below).
- Candidate (all four diagnostics on): FLASH text 2,357,444 bytes / data
  0 bytes / bss 93,636 bytes (dec 2,451,080, hex 0x256688). Two rebuilds
  of the candidate from a clean `prepare-php` produced the identical
  size both times.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `d3d85acd35990d69f78ffbb44c4c51e8df897f5362fbbfb4d4cc107e375499c1`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1"`).

## Starting point

`reviews/066-codex-review-reflection-omission.md` accepted Stage 65 for
hardware validation. `reviews/068-codex-review-stage-065-hardware.md`
reported the real hardware transcript (`reviews/067-stage-065-raw-serial.log`):
with date omitted, standard's function table curated, and Reflection
omitted, `Core`, `pcre`, `hash`, `json`, and `random`'s MINITs all
completed with the exact same page-granular heap readings as Stage 61 —

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,848 | 368,288 | 61,440 | 53,248 |
| pcre MINIT | 368,288 | 372,384 | 4,096 | 49,152 |
| hash MINIT | 372,384 | 376,480 | 4,096 | 45,056 |
| json MINIT | 376,480 | 396,960 | 20,480 | 24,576 |
| random MINIT | 396,960 | 409,248 | 12,288 | 12,288 |
| uri MINIT | 409,248 | incomplete | at least 256 requested | allocation failed |

— then `uri` MINIT started with only 12,288 bytes remaining and failed a
256-byte allocation. `MICROPHP_RUNTIME_OK` was not reached. The review
explicitly ruled out reusing the `date`/`Reflection` registration-skip
pattern for `uri`, because `ext/standard/basic_functions.c` declares
`ZEND_MOD_REQUIRED("uri")` — omitting `uri`'s module registration
entirely would leave `standard`'s required dependency unsatisfied and
would test a different failure mode. The review directed adding one
off-by-default diagnostic, `MICROPHP_DIAG_MINIMAL_URI_MODULE`, that keeps
a module named `uri` registered while replacing its runtime lifecycle
with the smallest safe no-op, and stated six explicit requirements plus
a preference for small diagnostic-only callbacks over changes spread
through class-registration functions.

## Investigation (per the review's required work)

- **Full read of `ext/uri/php_uri.c`'s lifecycle functions.**
  `PHP_MINIT_FUNCTION(uri)` registers the RFC3986 URI class
  (`Uri\Rfc3986\Uri`) and its object handlers; when `HAVE_LEXBOR` is
  defined, also the WHATWG URL class and its object handlers; then the
  comparison-mode enum and the exception/error classes; then
  `zend_hash_init(&uri_parsers, 4, NULL, NULL, true)` followed by
  `php_uri_parser_register()` for the RFC3986 parser, the WHATWG parser
  (only under `HAVE_LEXBOR`), and the legacy `php_parse_url`-compatible
  parser. `PHP_MSHUTDOWN_FUNCTION(uri)`'s entire body is
  `zend_hash_destroy(&uri_parsers); return SUCCESS;`. `PHP_RINIT_FUNCTION(uri)`
  and `ZEND_MODULE_POST_ZEND_DEACTIVATE_D(uri)` each have a single
  `#ifdef HAVE_LEXBOR` block calling into the WHATWG parser's own
  RINIT/deactivate hook, with a plain `return SUCCESS;` otherwise.
- **`HAVE_LEXBOR` is undefined in this pinned tree.** Confirmed directly:
  `main/php_config.h` contains `/* #undef HAVE_LEXBOR */` (patches/017
  excludes `ext/lexbor` entirely, per
  reviews/039-codex-review-link-reachability.md and
  reviews/040-exclude-uri-lexbor.md). This means `PHP_RINIT_FUNCTION(uri)`
  and the post-deactivate callback are *already* unconditional no-ops in
  this build — their only body compiles away to nothing, and neither
  ever touches `uri_parsers`. No change was needed to either for this
  diagnostic: requirement 4 ("Request startup and post-deactivate
  callbacks must be safe when the diagnostic is active") is satisfied
  for free.
- **Every call site into the parser table.** Grepped the whole tree for
  `php_uri_get_parser`, `php_uri_parse_to_struct`, `php_uri_struct_free`,
  and `php_stream_context_get_uri_parser`. Matches exist in
  `ext/filter/logical_filters.c`, `ext/openssl/xp_ssl.c`,
  `ext/soap/php_http.c`, `ext/soap/soap.c`, `ext/zend_test/test.c`,
  `main/streams/php_stream_context.h`, `main/streams/streams.c`,
  `ext/standard/ftp_fopen_wrapper.c`, and
  `ext/standard/http_fopen_wrapper.c`. `filter`, `openssl`, `soap`, and
  `zend_test` are not part of this firmware's build at all (this pinned
  build only compiles `date`, `pcre`, `hash`, `json`, `random`,
  `Reflection`, `standard`, `spl`, and `uri` as internal extensions — see
  `php_builtin_extensions[]`), so only `main/streams/streams.c`'s
  `php_stream_context_get_uri_parser()` and the ftp/http stream wrappers'
  direct calls remain live in the linked binary. Read
  `php_stream_context_get_uri_parser()` (`main/streams/streams.c`): it is
  called only from stream-open code paths in the ftp/http wrapper
  implementations, never from module startup, request startup, or any
  other unconditional path. The retained embedded validation script
  opens no streams and calls no URI API (no `parse_url()`, no `Uri\*`
  classes) — per reviews/068's own observation — so no call into the
  parser table is reachable during this diagnostic's actual runtime path.
  Skipping `uri_parsers`' population is therefore safe *for the scope of
  this embedded test*, provided MSHUTDOWN is also made a no-op so it
  cannot destroy the uninitialized table (requirement 3).
- **Chosen shape.** Per the review's own stated preference for small
  diagnostic-only callbacks over changes spread through
  class-registration functions: wrap the entire body of
  `PHP_MINIT_FUNCTION(uri)` and `PHP_MSHUTDOWN_FUNCTION(uri)` each in
  `#ifdef MICROPHP_DIAG_MINIMAL_URI_MODULE / #else`, giving each a
  trivial `return SUCCESS;` under the flag and leaving the original body
  untouched under `#else`. `uri_module_entry` itself needs no edit at
  all — both configurations still assign `PHP_MINIT(uri)` and
  `PHP_MSHUTDOWN(uri)` to the same struct fields, so the diagnostics-off
  path recompiles to the same code as before (requirement 5), and no
  conditional-field duplication is needed in the module_entry literal.

## Chosen change

`patches/026-uri-minimal-module-diag.patch`, one file
(`ext/uri/php_uri.c`): `PHP_MINIT_FUNCTION(uri)` and
`PHP_MSHUTDOWN_FUNCTION(uri)` each split into an
`#ifdef MICROPHP_DIAG_MINIMAL_URI_MODULE` no-op body and an `#else`
branch containing the original, unmodified body. No other file in
`ext/uri` was changed; no class, object-handler, or parser
implementation code was deleted or excluded from the source list — it
remains compiled and linked, per the review's explicit instruction,
becoming unreachable (and, in two cases, `-Wunused-*`-flagged — see
below) only as a consequence of the diagnostic flag, not by removing it
from the build.

## Patch dependencies

Layered on top of `patches/019`-`025` (all kept active, unchanged).
Independent of every other patch; touches only `ext/uri/php_uri.c`,
which none of `019`-`025` modify.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (date + curated standard + Reflection + minimal uri) |
|---|---|---|
| Patches applied | 26 | 26 |
| `MICROPHP_DIAG_CFLAGS` | unset | all four macros (confirmed present in `main.c`, `basic_functions.c`, and `php_uri.c`'s actual compile commands) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,357,444 bytes |
| bss | 93,788 bytes | 93,636 bytes |
| New compiler warnings vs. baseline | — | 2 (see below) |

### New warnings, and why they are expected

Diffing the full unique warning sets of a clean baseline rebuild against
the candidate rebuild shows exactly two new lines, both in
`ext/uri/php_uri.c`, both `-Wunused-*`:

```
src/ext/uri/php_uri.c:1044:21: warning: 'php_uri_object_create_rfc3986' defined but not used [-Wunused-function]
src/ext/uri/php_uri.c:45:29: warning: 'object_handlers_rfc3986_uri' defined but not used [-Wunused-variable]
```

Both symbols are referenced *only* from inside the real
`PHP_MINIT_FUNCTION(uri)` body, which is compiled out under the
diagnostic flag (it lives in the `#else` branch). With that one caller
removed from this translation unit, the compiler correctly flags both as
dead within the file. This is a direct, explainable consequence of the
review's own preferred design (compiling out the whole real MINIT body)
and matches the same pattern already accepted in Stage 61, where curating
`ext/standard`'s function table made a previously-reachable table (and
everything only it referenced) newly unreachable. No other warning
differs from the baseline; the ten other warnings present in both builds
(three `_compile.c` incompatible-pointer-type warnings, one
`zend_compile.c` type-limits warning, `zend_execute_API.c`'s
`zend_timeout_handler` unused-function warning, `zend_virtual_cwd.c`'s
implicit `php_sys_readlink` declaration, `ext/standard/hrtime.c`'s
unused `t` variable, `main/main.c`'s pre-existing `OnSetFacility`
unused-variable warning, `main/php_glob.c`'s unused `match` function, and
`main/streams/plain_wrapper.c`'s implicit `VCWD_UTIME` declaration) are
all pre-existing, unrelated to this patch, and already documented in
prior stages as cross-architecture PHP warnings.

### Real-hardware state at the end of this stage

Not yet observed. The candidate UF2 has not yet been transferred to the
connected Pico 2 W.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive).
2. Verify the UF2's SHA-256 is
   `d3d85acd35990d69f78ffbb44c4c51e8df897f5362fbbfb4d4cc107e375499c1`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware.
3. Capture serial from the earliest available boot output through
   `Out of mem`, a later module's MINIT failure, request-startup output,
   or `MICROPHP_RUNTIME_OK`. Preserve the complete raw transcript in the
   repository.
4. Confirm `Core`, `pcre`, `hash`, `json`, and `random`'s MINITs complete
   with heap readings consistent with the table above, and that `uri`
   MINIT now shows a small or zero heap delta rather than an allocation
   failure.
5. If startup advances past `uri`, record every subsequent
   `register_extensions:`/`module MINIT:` line (`standard`, `SPL`, and
   anything else without its own MINIT line still shows as registered)
   through to request startup and script evaluation.
6. If startup stops again, identify the exact module/phase and its
   before/after heap reading, per the same table format used above — do
   not combine a fix for that boundary with any further reduction in the
   same stage, per reviews/068's own explicit instruction.
7. If all embedded checks pass and `MICROPHP_RUNTIME_OK` is printed,
   report the exact remaining memory headroom and stop changing runtime
   behavior — a following stage would then convert the proven diagnostic
   selections into maintained build configuration and retire the
   temporary `MICROPHP_DIAG_*` switches and phase-marker patches.

## Scope limits observed

Per the review's explicit prohibitions: `json`, `random`, `standard`,
and `SPL` are unchanged in this stage; no other module was removed or
altered. `uri`'s own class, object-handler, and parser implementation
code remains fully compiled and linked (not excluded from the source
file list); only its MINIT/MSHUTDOWN callbacks gained a diagnostic-only
alternate body. No runtime success is claimed without a real hardware
transcript.

## Next stage

Once the real transcript shows whether the minimal-uri-module diagnostic
is sufficient to reach `MICROPHP_RUNTIME_OK` or exposes a further
boundary (`standard`, `SPL`, request startup, or script evaluation), the
following stage should either (a) finalize the proven diagnostic
selections into permanent, documented build configuration and retire the
temporary `MICROPHP_DIAG_*` switches and phase-marker patches, or (b)
continue the same narrow, evidence-first localization pattern for
whatever boundary is found next, without combining it with any other
reduction in the same implementation stage.
