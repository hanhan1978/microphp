# Stage 077 (reviews/076 next stage) — standard-MINIT fine-grained heap telemetry

Date: 2026-09-11

Status: `patches/028-standard-minit-heap-reports.patch` (new, `php-src`)
adds `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`, a new off-by-default
diagnostic that instruments `PHP_MINIT_FUNCTION(basic)` in
`ext/standard/basic_functions.c` with before/after
`microphp_heap_report()` checkpoints around every independent startup
task it performs — no source behavior is removed, bypassed, or
reordered. Both the diagnostics-off baseline and the combined six-flag
candidate (date omitted + standard curated + Reflection omitted +
minimal uri + SPL omitted + standard-MINIT telemetry) build cleanly
with zero unresolved symbols; the compile log confirms all six
diagnostic macros are actually present in the candidate's compile
commands. **The candidate UF2 has not yet been flashed or observed on
real hardware** — performing that flash-and-capture cycle is the next
action for whoever has physical hardware access.

## Result

- `ext/standard/basic_functions.c`:
  - The existing `BASIC_MINIT_SUBMODULE(module)` macro is now defined
    twice, split on `#ifdef MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`.
    The diagnostic variant wraps the exact same
    `if (PHP_MINIT(module)(...) != SUCCESS) { return FAILURE; }` body
    with a `"standard MINIT: before %s"` report (stringifying `module`
    via `#module`) beforehand and a `"standard MINIT: after %s"` report
    afterward — the "after" report is only reached if the submodule's
    own MINIT succeeded, so a submodule's own MINIT failure remains
    distinguishable on the transcript from an allocation failure
    occurring in code between two submodules. Since every one of
    `PHP_MINIT_FUNCTION(basic)`'s `BASIC_MINIT_SUBMODULE(...)` call
    sites (`var`, `file`, `browscap`, `standard_filters`,
    `user_filters`, `password`, `image`, the conditionally-compiled
    `localeconv`/`string_intrin`/`crc32_x86_intrin`/`base64_intrin`,
    `crypt`, `dir`, the conditionally-compiled `syslog`, `array`,
    `assert`, `url_scanner_ex`, the conditionally-compiled `proc_open`,
    `exec`, and `user_streams`) uses this one macro, instrumenting the
    macro definition covers all of them without touching any call site.
    The diagnostics-off `#else` branch is the original macro body,
    unchanged.
  - `PHP_MINIT_FUNCTION(basic)` itself gained explicit
    `#ifdef`-guarded before/after `microphp_heap_report()` calls around:
    `basic_globals_ctor()` (this target is NTS, so the plain `#else`
    branch of the existing `#ifdef ZTS` runs), `register_basic_functions_symbols()`,
    `register_class___PHP_Incomplete_Class()` plus
    `php_register_incomplete_class_handlers()`,
    `register_class_AssertionError()`, `register_class_RoundingMode()`,
    and each of the six `php_register_url_stream_wrapper()` calls
    (`php`, `file`, the conditionally-compiled `glob` — its reports are
    nested inside that wrapper's own existing
    `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)` guard so they
    only compile when the wrapper itself does — `data`, `http`, `ftp`).
  - All diagnostic labels are either fixed compile-time string literals
    or built into a 96-byte on-stack buffer via `snprintf()`, matching
    the existing convention in `main/main.c` and `Zend/zend_API.c` — no
    diagnostic label is ever allocated from the PHP heap, so the
    instrumentation itself cannot perturb the heap budget it measures.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full six-flag combination as the current proven/candidate
  invocation.
- All twenty-eight patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 73's own baseline — this patch adds no code to the
  diagnostics-off path beyond comments.
- Candidate (all six diagnostics on): FLASH text 2,359,252 bytes / bss
  93,636 bytes (dec 2,452,888, hex 0x256d98) — 1,792 bytes larger than
  Stage 73's five-flag candidate, entirely from the new telemetry code
  (23 additional `microphp_heap_report()` call sites plus their
  `snprintf()` format strings).
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `7e067b99c1d02820e28f809970d7714763a0aafb30fa03cdd17c87f9796c26b4`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1"`).

## Starting point

`reviews/074-codex-review-spl-omission.md` accepted Stage 73 (SPL
omission) for hardware validation. `reviews/076-codex-review-stage-073-hardware.md`
reported the real hardware transcript (`reviews/075-stage-073-raw-serial.log`):
with date omitted, standard's function table curated, Reflection
omitted, uri's lifecycle reduced to a no-op, and SPL omitted, `Core`,
`pcre`, `hash`, `json`, `random`, and minimal `uri` all completed (`uri`
again with zero heap growth) —

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,996 | 364,340 | 57,344 | 57,344 |
| pcre MINIT | 368,436 | 368,436 | 0 | 53,248 |
| hash MINIT | 368,436 | 376,628 | 8,192 | 45,056 |
| json MINIT | 376,628 | 393,012 | 16,384 | 28,672 |
| random MINIT | 393,012 | 405,300 | 12,288 | 16,384 |
| uri MINIT | 405,300 | 405,300 | 0 | 16,384 |
| standard MINIT | 405,300 | incomplete | 16,384 requested | allocation failed |

— then `standard` MINIT started with only 16,384 bytes remaining and
failed exactly a 16,384-byte allocation (`malloc 16384 failed to
allocate memory`, followed by `*** PANIC ***` / `Out of memory`).
`MICROPHP_RUNTIME_OK` was not reached. The review concluded `standard`
cannot be omitted — the embedded validation script deliberately
requires `count()` and `strtoupper()`, and the function table is
already curated — but `PHP_MINIT_FUNCTION(basic)` performs many
independent startup tasks before returning, and the transcript does not
yet identify which one requests the failing 16 KiB block. It explicitly
directed adding detailed standard-MINIT telemetry only, with **no**
submodule removal in this stage.

## Investigation (per the review's required work)

- **Full read of `PHP_MINIT_FUNCTION(basic)`**: it runs, in order,
  `basic_globals_ctor()` (this target has no `ZTS`, confirmed by the
  existing `#ifdef ZTS`/`#else` split already in the function),
  `register_basic_functions_symbols()`, three explicit class
  registrations (`__PHP_Incomplete_Class` plus its handlers,
  `AssertionError`, `RoundingMode`), the full `BASIC_MINIT_SUBMODULE`
  sequence listed above, and finally six
  `php_register_url_stream_wrapper()` calls. Every one of these steps
  now has a bracketing before/after heap report under the diagnostic
  flag.
- **Macro-vs-call-site design choice**: per the review's own suggestion
  ("a diagnostic-only wrapper macro using stringification (`#module`)
  is appropriate for the repeated `BASIC_MINIT_SUBMODULE` calls"),
  redefining the macro itself (rather than editing all seventeen call
  sites individually) covers every submodule — including the four
  conditionally-compiled ones (`localeconv`, `string_intrin`,
  `crc32_x86_intrin`, `base64_intrin`) and the two others gated on
  `HAVE_SYSLOG_H`/`PHP_CAN_SUPPORT_PROC_OPEN` — without needing to know
  in advance which of those are actually active in this cross-compiled
  target.
- **Preserving the `FAILURE`-return contract**: verified directly from
  preprocessed output (`arm-none-eabi-gcc -E`, same flags as the actual
  candidate build) that `BASIC_MINIT_SUBMODULE(var)` expands to:

  ```c
  { char microphp_basic_minit_phase_buf[96];
    ap_php_snprintf(microphp_basic_minit_phase_buf, sizeof(microphp_basic_minit_phase_buf), "standard MINIT: before %s", "var");
    microphp_heap_report(microphp_basic_minit_phase_buf);
    if (zm_startup_var(type, module_number) != SUCCESS) { return FAILURE; }
    ap_php_snprintf(microphp_basic_minit_phase_buf, sizeof(microphp_basic_minit_phase_buf), "standard MINIT: after %s", "var");
    microphp_heap_report(microphp_basic_minit_phase_buf); }
  ```

  confirming the submodule's own `return FAILURE;` path is untouched
  and structurally identical to the original macro, and that the
  "after" report is unreachable on that path — exactly the requirement
  in reviews/076's pre-handback checklist item 4. (`snprintf` is
  aliased to `ap_php_snprintf` by PHP's own headers; this is pre-existing
  PHP internal naming, not introduced by this patch.)
- **No diagnostic-label heap allocation**: every phase string is either
  a literal (e.g. `"standard MINIT: before basic_globals_ctor"`) or
  built into a fixed 96-byte on-stack buffer via `snprintf()` — the same
  pattern already used in `main/main.c` and `Zend/zend_API.c` since
  patches/019-020. No `zend_string`, `emalloc`, or other PHP-heap
  allocation is introduced by this instrumentation, so it cannot itself
  change the very allocation pattern it is measuring.

## Chosen change

`patches/028-standard-minit-heap-reports.patch`, one file
(`ext/standard/basic_functions.c`): the `BASIC_MINIT_SUBMODULE` macro
gains a diagnostic variant selected by
`#ifdef MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`, and
`PHP_MINIT_FUNCTION(basic)` gains matching `#ifdef`-guarded
before/after `microphp_heap_report()` calls around every operation not
already covered by that macro. No operation is removed, bypassed, or
reordered; the diagnostics-off path is textually identical to before
except for the inert `#ifdef`/`#endif` guards themselves.

## Patch dependencies

Layered on top of `patches/019`-`027` (all kept active, unchanged).
Touches the same file as `patches/024`
(`ext/standard/basic_functions.c`'s `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS`
block), but a disjoint region of it (the curated-function-table literal
near the top of the file vs. `PHP_MINIT_FUNCTION(basic)`'s body further
down) — confirmed by `patch --fuzz=0` applying both cleanly in sequence
with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (five prior switches + standard-MINIT telemetry) |
|---|---|---|
| Patches applied | 28 | 28 |
| `MICROPHP_DIAG_CFLAGS` | unset | all six macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,359,252 bytes |
| bss | 93,788 bytes | 93,636 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's six-flag candidate rebuild shows exactly
the same two lines already documented in reviews/069
(`ext/uri/php_uri.c:1044:21` and `ext/uri/php_uri.c:45:29`) — the new
standard-MINIT telemetry itself introduces zero new warnings.

### Real-hardware state at the end of this stage

Not yet observed. The candidate UF2 has not yet been transferred to the
connected Pico 2 W.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive).
2. Verify the UF2's SHA-256 is
   `7e067b99c1d02820e28f809970d7714763a0aafb30fa03cdd17c87f9796c26b4`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware.
3. Capture serial from the earliest available boot output through
   `Out of mem`/`Out of memory`, or `MICROPHP_RUNTIME_OK`. Preserve the
   complete raw transcript in the repository.
4. Confirm `Core`, `pcre`, `hash`, `json`, `random`, and `uri`'s MINITs
   still show heap readings consistent with reviews/076's table, then
   record every new `"standard MINIT: before/after <step>"` line inside
   `standard`'s own MINIT, with its before/after heap reading and delta.
5. Identify the exact `"standard MINIT: before <step>"` marker that has
   no matching `"after <step>"` line — that is the operation requesting
   the failing 16,384-byte allocation. If a `BASIC_MINIT_SUBMODULE` step
   completed with a large delta instead of failing outright, its "after"
   marker quantifies that step's own cost even if the failure occurs
   later.
6. Do not propose a specific standard-runtime reduction until this
   transcript is captured — per reviews/076's own instruction, this
   stage's role is measurement only. The following stage should use
   this evidence to select the smallest targeted change to that one
   operation.
7. If `MICROPHP_RUNTIME_OK` is somehow printed despite the report
   showing standard MINIT did not fully complete (unexpected given the
   Stage 73 transcript), report that discrepancy rather than assuming
   success.

## Scope limits observed

Per the review's explicit prohibitions: no `BASIC_MINIT_SUBMODULE` call,
class registration, or URL stream-wrapper registration was removed,
bypassed, or reordered; `json`, `random`, `pcre`, `hash`, the Stage 69
minimal-uri diagnostic, and the Stage 73 SPL omission are all unchanged.
Diagnostic labels use only fixed strings or stack buffers, never PHP-heap
allocation. No runtime success is claimed without a real hardware
transcript, and no specific standard-runtime reduction is proposed.

## Next stage

Once the real transcript identifies the exact `standard`-MINIT operation
responsible for the 16,384-byte allocation failure, the following stage
should propose and implement the smallest targeted change to that one
operation (e.g. skipping it, deferring it, or substituting a lighter
equivalent), without combining it with any other module change in the
same implementation stage, per this project's established
evidence-first localization discipline.
