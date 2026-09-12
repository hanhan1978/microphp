# Stage 089 (reviews/088 next stage) — standard directory-submodule lifecycle omission diagnostic

Date: 2026-09-12

Status: `patches/031-skip-standard-dir-submodule-diag.patch` (new,
`php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE`, a new
off-by-default diagnostic that skips `ext/standard`'s `dir` submodule
lifecycle — both `BASIC_MINIT_SUBMODULE(dir)` in
`PHP_MINIT_FUNCTION(basic)` and its matching
`BASIC_RINIT_SUBMODULE(dir)` in `PHP_RINIT_FUNCTION(basic)` — guarded
by the same macro name on both sides so they cannot go out of sync. No
`user_streams`, other standard submodule, class registration, URL
wrapper, or other module was touched. Both the diagnostics-off baseline
and the combined nine-flag candidate (date omitted + standard curated +
Reflection omitted + minimal uri + SPL omitted + standard-MINIT
telemetry + standard-symbols skipped + file submodule skipped + dir
submodule skipped) build cleanly with zero unresolved symbols; the
compile log confirms all nine diagnostic macros are actually present in
the candidate's compile commands. **Per reviews/088's explicit
instruction, no hardware flash was performed in this implementation
stage** — the candidate UF2 has not yet been observed on real hardware;
that flash-and-capture cycle is the next action for whoever has
physical hardware access, after an independent rebuild review.

## Result

- `ext/standard/basic_functions.c`:
  - A new file-scope block, guarded by
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE`, is inserted
    immediately after `patches/030`'s own file-scope block and before
    `PHP_MINIT_FUNCTION(basic)`. It declares
    `extern void microphp_heap_report(const char *phase);` once, at
    file scope, so the declaration is visible to both
    `PHP_MINIT_FUNCTION(basic)` and `PHP_RINIT_FUNCTION(basic)` later in
    the file, independent of whether
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` or
    `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE` are also active.
  - In `PHP_MINIT_FUNCTION(basic)`, the call site
    `BASIC_MINIT_SUBMODULE(dir)` is wrapped in
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE / #else / #endif`.
    Under the diagnostic, the call is skipped and replaced by three
    unconditional `microphp_heap_report()` calls — `"standard MINIT:
    before dir"`, `"standard MINIT: skipped dir (diagnostic)"`, and
    `"standard MINIT: after dir"` — using the identical `"standard
    MINIT: before/after dir"` text `patches/028`'s
    `BASIC_MINIT_SUBMODULE` macro would already emit under
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`, so a hardware
    transcript stays directly comparable. Under `#else`, the code is
    byte-for-byte the original `BASIC_MINIT_SUBMODULE(dir)` line.
  - In `PHP_RINIT_FUNCTION(basic)`, the call site
    `BASIC_RINIT_SUBMODULE(dir)` is wrapped the same way; under the
    diagnostic it is skipped and replaced by one
    `microphp_heap_report("standard RINIT: skipped dir (diagnostic)")`
    marker; under `#else` it is byte-for-byte the original line.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full nine-flag combination as the current proven/candidate
  invocation.
- All thirty-one patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 85's own baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (all nine diagnostics on): FLASH text 2,346,900 bytes / bss
  93,520 bytes (dec 2,440,420, hex 0x253ce4) — **1,320 bytes of FLASH
  and 116 bytes of bss smaller** than Stage 85's eight-flag candidate,
  consistent with `--gc-sections` discarding `dir`'s own generated code
  and per-request state now that nothing calls
  `PHP_MINIT(dir)`/`PHP_RINIT(dir)`.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `e114a3b9c4fd670fbd5bf4fc4e61daba0c41efc9350934008447144e727c601f`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1
  -DMICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1"`).

## Starting point

`reviews/086-codex-review-standard-file-submodule-skip.md` accepted
Stage 85 (file-submodule lifecycle omission) for hardware validation.
`reviews/088-codex-review-stage-085-hardware.md` reported the real
hardware transcript (`reviews/087-stage-085-raw-serial.log`, 117
lines): the file-submodule skip marker appeared in the expected
location, and the before/skipped/after `file` readings remained at
413,492 bytes used with 8,192 bytes of headroom — the 8 KiB `file`
MINIT had consumed in the preceding run was fully retained. Startup
then advanced:

- `browscap` and `standard_filters` completed without heap growth.
- `user_filters` (the prior failure site) completed after consuming one
  4 KiB heap page. Headroom fell from 8,192 to 4,096 bytes.
- `password`, `image`, and `crypt` completed without heap growth.
- `dir` consumed the final 4 KiB heap page. Headroom fell from 4,096
  bytes to zero.
- `array`, `assert`, `url_scanner_ex`, and `exec` completed without
  another heap-page allocation.
- The final line was `"standard MINIT: before user_streams"` with no
  matching after marker, allocator diagnostic, standard-MINIT
  completion, or runtime marker during the 60-second capture.

The review's interpretation: the file omission recovered exactly the
predicted 8 KiB and resolved the previous `user_filters` boundary.
`user_streams` is the new unmatched marker, but it begins with zero
reported headroom, so skipping only `user_streams` would leave the
runtime unable to satisfy the next allocation. `dir` is the smallest
currently measured optional unit that still provides useful headroom
(exactly 4 KiB); directory- and filesystem-facing PHP functionality is
outside the current `count()`/`strtoupper()` validation script and the
no-filesystem milestone. The review also identified that `dir` has a
second lifecycle call, `BASIC_RINIT_SUBMODULE(dir)` in
`PHP_RINIT_FUNCTION(basic)`, with no MSHUTDOWN or RSHUTDOWN hook, so any
diagnostic omitting `dir`'s MINIT must keep its RINIT pair consistent —
otherwise request startup would initialize a submodule whose class and
symbols were never registered. It directed adding exactly this one
diagnostic, again as a build-only implementation stage (no hardware
flash), so the following review can independently rebuild it before the
next Pico run.

## Investigation and verification (per the review's required work)

- **Confirming `dir` has exactly two lifecycle call sites (review item
  6 — no unguarded site remains).** `grep -n 'SUBMODULE(dir)'
  ext/standard/basic_functions.c` against the pristine (30-patch) tree
  finds exactly `BASIC_MINIT_SUBMODULE(dir)` and
  `BASIC_RINIT_SUBMODULE(dir)` — no `BASIC_MSHUTDOWN_SUBMODULE(dir)` or
  `BASIC_RSHUTDOWN_SUBMODULE(dir)` exists anywhere in the file,
  confirming the review's own claim that `dir` has no MSHUTDOWN or
  RSHUTDOWN hook.
- **Lifecycle pair consistency.** Both the MINIT-side and RINIT-side
  skip are guarded by the identical macro name,
  `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE` — there is no second name
  either side could be guarded by, so the pair cannot diverge by
  construction. Verified directly: `grep -c
  MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE ext/standard/basic_functions.c`
  finds all six occurrences (the file-scope guard and its `#endif`, the
  MINIT site's `#ifdef`/`#else`/`#endif`, and the RINIT site's
  `#ifdef`/`#else`/`#endif`) using that one name.
- **Unrelated lifecycle calls remain present (review item 6,
  continued).** Counting only actual
  `BASIC_MINIT_SUBMODULE(...)`/`BASIC_RINIT_SUBMODULE(...)` call-site
  lines (a precise regex anchored to whole lines, excluding this
  patch's own explanatory comment which mentions both macro names in
  prose) gives **20 MINIT call sites and 2 RINIT call sites both before
  and after this patch** — no submodule call was added, removed, or
  duplicated; only `dir`'s two existing call sites gained a diagnostic
  bypass.
- **Diagnostics-off path unchanged.** Re-read the freshly re-applied
  source: both `#else` branches are the original
  `BASIC_MINIT_SUBMODULE(dir)`/`BASIC_RINIT_SUBMODULE(dir)` lines,
  textually unchanged; the new file-scope extern block is entirely
  inside its own `#ifdef`, contributing nothing when the flag is
  undefined. The baseline rebuild's FLASH size (2,702,140 bytes) is
  identical to Stage 85's own baseline.
- **Scope discipline.** `user_streams` and every other standard
  submodule remain fully initialized; the curated function table
  (`patches/024`) is unchanged; no class registration or URL stream
  wrapper was touched; no directory-related source file was removed
  from the build.

## Chosen change

`patches/031-skip-standard-dir-submodule-diag.patch`, one file
(`ext/standard/basic_functions.c`): a file-scope
`MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE`-guarded extern declaration,
plus matching `#ifdef`/`#else`/`#endif` wraps around exactly the two
`dir`-submodule call sites (one in MINIT, one in RINIT — the same
MINIT/lifecycle-pair pattern `patches/030` established for `file`,
where the paired call was MSHUTDOWN rather than RINIT). The MINIT skip
emits explicit before/skipped/after markers unconditionally, using text
identical to what `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` would
already produce. The RINIT skip emits its own explicit marker.

## Patch dependencies

Layered on top of `patches/019`-`030` (all kept active, unchanged).
Touches the same file as `patches/024`, `patches/028`, `patches/029`,
and `patches/030` (`ext/standard/basic_functions.c`), but disjoint
regions of each — confirmed by `patch --fuzz=0` applying all five
cleanly in sequence with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (eight prior switches + dir-submodule skip) |
|---|---|---|
| Patches applied | 31 | 31 |
| `MICROPHP_DIAG_CFLAGS` | unset | all nine macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,346,900 bytes |
| bss | 93,788 bytes | 93,520 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's nine-flag candidate rebuild shows exactly
the same two lines already documented in reviews/069 — the new
dir-submodule skip introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/088's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with all nine flags and confirm the ELF size and UF2 hash reported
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
5. Confirm the `"standard MINIT: skipped dir (diagnostic)"` marker
   appears in place of `dir`'s prior single-page allocation, and that
   `Core`, `pcre`, `hash`, `json`, `random`, `uri`, the standard
   classes, and the `var`/`file`/`browscap`/`standard_filters`/
   `user_filters`/`password`/`image`/`crypt` submodules still show heap
   readings consistent with reviews/088's table.
6. Record every subsequent `"standard MINIT: before/after <step>"`
   marker (`array`, `assert`, `url_scanner_ex`, `exec`, `user_streams`,
   and onward) with its before/after heap reading and delta, through to
   either standard MINIT's completion or the next allocation failure.
7. If standard MINIT completes, record whether request startup and
   script evaluation proceed, and whether `MICROPHP_RUNTIME_OK` appears.
8. If a new boundary appears, identify the exact marker with no matching
   after marker, per the same evidence-first pattern used at every
   prior boundary — do not combine a fix for that boundary with any
   further reduction in the same stage.

## Scope limits observed

Per the review's explicit prohibitions: `user_streams` was not skipped,
the curated function table is unchanged, no directory-related source
file was removed from the build, and no other standard submodule was
changed. The detailed standard-MINIT telemetry from `patches/028`, the
standard-symbols skip from `patches/029`, and the file-submodule skip
from `patches/030` all remain fully active and unmodified. No hardware
flash was performed and no runtime success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript shows whether skipping `dir`'s lifecycle is sufficient to
let standard MINIT complete `user_streams` and beyond (and, if so,
whether the firmware reaches `MICROPHP_RUNTIME_OK`) or exposes a further
boundary, the following stage should either (a) finalize the proven
diagnostic selections into permanent, documented build configuration
and retire the temporary `MICROPHP_DIAG_*` switches and phase-marker
patches, or (b) continue the same narrow, evidence-first localization
pattern for whatever boundary is found next, without combining it with
any other reduction in the same implementation stage.
