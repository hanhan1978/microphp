# Stage 085 (reviews/084 next stage) — standard file-submodule lifecycle omission diagnostic

Date: 2026-09-11

Status: `patches/030-skip-standard-file-submodule-diag.patch` (new,
`php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE`, a new
off-by-default diagnostic that skips `ext/standard`'s `file` submodule
lifecycle — both `BASIC_MINIT_SUBMODULE(file)` in
`PHP_MINIT_FUNCTION(basic)` and its matching
`BASIC_MSHUTDOWN_SUBMODULE(file)` in `PHP_MSHUTDOWN_FUNCTION(basic)` —
guarded by the same macro name on both sides so they cannot go out of
sync. No class registration, other standard submodule, URL wrapper, or
other module was touched. Both the diagnostics-off baseline and the
combined eight-flag candidate (date omitted + standard curated +
Reflection omitted + minimal uri + SPL omitted + standard-MINIT
telemetry + standard-symbols skipped + file submodule skipped) build
cleanly with zero unresolved symbols; the compile log confirms all
eight diagnostic macros are actually present in the candidate's compile
commands. **Per reviews/084's explicit instruction, no hardware flash
was performed in this implementation stage** — the candidate UF2 has
not yet been observed on real hardware; that flash-and-capture cycle is
the next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `ext/standard/basic_functions.c`:
  - A new file-scope block, guarded by
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE`, is inserted
    immediately before `PHP_MINIT_FUNCTION(basic)`. It declares
    `extern void microphp_heap_report(const char *phase);` once, at
    file scope, so the declaration is visible to both
    `PHP_MINIT_FUNCTION(basic)` and `PHP_MSHUTDOWN_FUNCTION(basic)`
    later in the file regardless of whether
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` is also active (that
    flag's own extern declaration from `patches/028` is function-scoped
    inside its macro, not visible to `PHP_MSHUTDOWN_FUNCTION(basic)`).
  - In `PHP_MINIT_FUNCTION(basic)`, the call site
    `BASIC_MINIT_SUBMODULE(file)` is wrapped in
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE / #else / #endif`.
    Under the diagnostic, the call is skipped and replaced by three
    unconditional `microphp_heap_report()` calls — `"standard MINIT:
    before file"`, `"standard MINIT: skipped file (diagnostic)"`, and
    `"standard MINIT: after file"` — using the identical
    `"standard MINIT: before/after file"` text `patches/028`'s
    `BASIC_MINIT_SUBMODULE` macro would already emit under
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`, so a hardware
    transcript stays directly comparable whether or not that separate
    telemetry diagnostic is also enabled. Under `#else`, the code is
    byte-for-byte the original `BASIC_MINIT_SUBMODULE(file)` line.
  - In `PHP_MSHUTDOWN_FUNCTION(basic)`, the call site
    `BASIC_MSHUTDOWN_SUBMODULE(file)` is wrapped the same way; under the
    diagnostic it is skipped and replaced by one
    `microphp_heap_report("standard MSHUTDOWN: skipped file
    (diagnostic)")` marker; under `#else` it is byte-for-byte the
    original line.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full eight-flag combination as the current proven/candidate
  invocation.
- All thirty patches apply cleanly to a clean checkout of the pinned
  `php-src` submodule (`git -C php-src status --porcelain` is empty
  throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 81's own baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (all eight diagnostics on): FLASH text 2,348,220 bytes / bss
  93,636 bytes (dec 2,441,856, hex 0x254280) — **3,296 bytes smaller**
  than Stage 81's seven-flag candidate, consistent with
  `--gc-sections` discarding `file`'s own generated code now that
  nothing calls `PHP_MINIT(file)`/`PHP_MSHUTDOWN(file)`.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `28988527b8dc9e892f6fb0141a48b02669454e5eaa819b78a94e2a7e404a8b8e`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1"`).

## Starting point

`reviews/082-codex-review-standard-symbol-skip.md` accepted Stage 81
(standard-symbols skip) for hardware validation.
`reviews/084-codex-review-stage-081-hardware.md` reported the real
hardware transcript (`reviews/083-stage-081-raw-serial.log`, 102 lines):
with date omitted, standard's function table curated, Reflection
omitted, uri's lifecycle reduced to a no-op, SPL omitted,
standard-MINIT telemetry active, and standard-symbols skipped, the
standard-symbol registration skip marker appeared after
`basic_globals_ctor`, and startup continued through the standard
classes and the `var`, `file`, `browscap`, and `standard_filters`
submodules:

- `register_class___PHP_Incomplete_Class` consumed one 4 KiB heap page.
- `register_class_RoundingMode` consumed one 4 KiB heap page.
- `BASIC_MINIT_SUBMODULE(file)` consumed **two** 4 KiB heap pages,
  reducing reported headroom from 8,192 bytes to zero.
- `browscap` and `standard_filters` completed without another heap-page
  allocation.
- `BASIC_MINIT_SUBMODULE(user_filters)` then attempted a 32-byte
  allocation and failed because the heap break had already reached
  `0x20080000` (`__StackLimit`).

Standard MINIT, request startup, and the embedded script were not
reached. The review's interpretation: the failure is no longer inside
bulk standard-symbol registration; merely skipping `user_filters` would
leave zero bytes of headroom and only move the failure to the next
allocator request; `file` is the smallest currently measured optional
unit that recovers useful headroom (exactly 8 KiB); file- and
stream-facing PHP functionality is outside the current minimum embedded
script (`count()`/`strtoupper()` only) and outside the current
no-filesystem milestone; and `PHP_MSHUTDOWN_FUNCTION(basic)`
unconditionally calls `BASIC_MSHUTDOWN_SUBMODULE(file)`, so any
diagnostic omitting `file`'s MINIT must keep its MSHUTDOWN pair
consistent. It directed adding exactly this one diagnostic, as a
build-only implementation stage (no hardware flash), so the following
review can independently rebuild it before the next Pico run.

## Investigation and verification (per the review's required work)

- **Lifecycle pair consistency (review item 6 — "source-level
  verification").** Both the MINIT-side and MSHUTDOWN-side skip are
  guarded by the identical macro name,
  `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE` — there is no second
  name either side could be guarded by, so the pair cannot diverge by
  construction. Verified directly: `grep -c
  MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE ext/standard/basic_functions.c`
  finds all six occurrences (the file-scope extern's guard and its
  `#endif`, the MINIT site's `#ifdef`/`#else`/`#endif`, and the
  MSHUTDOWN site's `#ifdef`/`#else`/`#endif`) using that one name.
- **Unrelated lifecycle calls remain present (review item 6,
  continued).** Counting only actual
  `BASIC_MINIT_SUBMODULE(...)`/`BASIC_MSHUTDOWN_SUBMODULE(...)`
  call-site lines (a precise regex anchored to whole lines, excluding
  this patch's own explanatory comment text which mentions both macro
  names in prose) gives **20 MINIT call sites and 10 MSHUTDOWN call
  sites both before and after this patch** — no submodule call was
  added, removed, or duplicated; only `file`'s two existing call sites
  gained a diagnostic bypass. (A naive substring `grep -c` count shows
  22→23 and 11→12, but that delta is entirely the patch's own comment
  prose mentioning `BASIC_MINIT_SUBMODULE(file)`/
  `BASIC_MSHUTDOWN_SUBMODULE(file)` by name once each — confirmed by
  re-running the count with comment lines excluded.)
- **Diagnostics-off path unchanged (review item 5).** Re-read the
  freshly re-applied source: both `#else` branches are the original
  `BASIC_MINIT_SUBMODULE(file)`/`BASIC_MSHUTDOWN_SUBMODULE(file)` lines,
  textually unchanged; the new file-scope extern block is entirely
  inside its own `#ifdef`, contributing nothing when the flag is
  undefined. The baseline rebuild's FLASH size (2,702,140 bytes) is
  identical to Stage 81's own baseline, confirming no behavior change.
- **Scope discipline.** No file-related source file was removed from
  the build; the curated function table (`patches/024`) is unchanged;
  `user_filters` and every other standard submodule remain fully
  initialized; no class registration or URL stream wrapper was touched.

## Chosen change

`patches/030-skip-standard-file-submodule-diag.patch`, one file
(`ext/standard/basic_functions.c`): a file-scope
`MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE`-guarded extern declaration,
plus matching `#ifdef`/`#else`/`#endif` wraps around exactly the two
`file`-submodule call sites (one in MINIT, one in MSHUTDOWN). The MINIT
skip emits explicit before/skipped/after markers unconditionally (not
gated behind `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) using text
identical to what that macro would already produce, so the transcript
stays directly comparable across configurations. The MSHUTDOWN skip
emits its own explicit marker.

## Patch dependencies

Layered on top of `patches/019`-`029` (all kept active, unchanged).
Touches the same file as `patches/024`, `patches/028`, and `patches/029`
(`ext/standard/basic_functions.c`), but disjoint regions of each —
confirmed by `patch --fuzz=0` applying all four cleanly in sequence
with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (seven prior switches + file-submodule skip) |
|---|---|---|
| Patches applied | 30 | 30 |
| `MICROPHP_DIAG_CFLAGS` | unset | all eight macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,348,220 bytes |
| bss | 93,788 bytes | 93,636 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's eight-flag candidate rebuild shows exactly
the same two lines already documented in reviews/069 — the new
file-submodule skip introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/084's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with all eight flags and confirm the ELF size and UF2 hash reported
   here (or record any difference, consistent with this project's known
   build-reproducibility debt).
2. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive).
3. Copy the independently built `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware.
4. Capture serial from the earliest available boot output through
   `Out of mem`/`Out of memory`, or `MICROPHP_RUNTIME_OK`. Preserve the
   complete raw transcript in the repository.
5. Confirm the `"standard MINIT: skipped file (diagnostic)"` marker
   appears in place of `file`'s prior two-page allocation, and that
   `Core`, `pcre`, `hash`, `json`, `random`, `uri`, and the earlier
   standard classes/`var` submodule still show heap readings consistent
   with reviews/084's table.
6. Record every subsequent `"standard MINIT: before/after <step>"`
   marker (`browscap`, `standard_filters`, `user_filters`, `password`,
   `image`, and onward) with its before/after heap reading and delta,
   through to either standard MINIT's completion or the next allocation
   failure.
7. If standard MINIT completes, record whether request startup and
   script evaluation proceed, and whether `MICROPHP_RUNTIME_OK` appears.
8. If a new boundary appears, identify the exact marker with no matching
   after marker, per the same evidence-first pattern used at every
   prior boundary — do not combine a fix for that boundary with any
   further reduction in the same stage.

## Scope limits observed

Per the review's explicit prohibitions: no file-related source file was
removed from the build, the curated function table is unchanged,
`user_filters` and every other standard submodule remain fully
initialized, and no class registration, URL wrapper, or other module
was removed or bypassed. The detailed standard-MINIT telemetry from
`patches/028` and the standard-symbols skip from `patches/029` remain
fully active and unmodified. No hardware flash was performed and no
runtime success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript shows whether skipping `file`'s lifecycle is sufficient to
let standard MINIT complete (and, if so, whether the firmware reaches
`MICROPHP_RUNTIME_OK`) or exposes a further boundary among the
remaining standard-MINIT steps (starting with `user_filters`), the
following stage should either (a) finalize the proven diagnostic
selections into permanent, documented build configuration and retire
the temporary `MICROPHP_DIAG_*` switches and phase-marker patches, or
(b) continue the same narrow, evidence-first localization pattern for
whatever boundary is found next, without combining it with any other
reduction in the same implementation stage.
