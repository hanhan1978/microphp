# Stage 109 (reviews/108 next stage) — compact init_compiler breadcrumb markers

Date: 2026-09-24

Status: `patches/035-compact-init-compiler-markers.patch` (new,
`php-src`, touching two files: `Zend/zend.c` and `Zend/zend_compile.c`)
adds `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`, a new off-by-default
diagnostic built on a new `microphp_compact_marker()` helper added
directly to this project's own `platform/pico/heap_probe.c` (not a
php-src patch). Neither change alters any PHP runtime behavior,
allocation size, or operation ordering — both diffs contain zero
removed lines. Both the diagnostics-off baseline and the combined
twelve-flag "quiet" candidate (the ten functional/telemetry diagnostics
from Stage 105's quiet configuration, plus the Stage 101 4 KiB compiler
arena, plus this new flag — `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
still deliberately omitted) build cleanly with zero unresolved symbols;
the compile log confirms all twelve diagnostic macros are actually
present in the candidate's compile commands and confirms
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` is still absent everywhere.
**Per reviews/108's explicit instruction, no hardware flash was
performed in this implementation stage** — the candidate UF2 has not
yet been observed on real hardware; that flash-and-capture cycle is the
next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `platform/pico/heap_probe.c`: adds
  `void microphp_compact_marker(const char *marker)`, a new function
  with external linkage that prints exactly one short, fixed-prefix
  line (`"MicroPHP: %s\n"`) and immediately `fflush(stdout)`s. It does
  not allocate, query `_sbrk`, or call `microphp_heap_report()` — the
  three properties reviews/108 explicitly required, chosen because the
  existing `microphp_heap_report()`'s long, formatted line (heap
  address, used/remaining byte counts, `_sbrk` call/fail counters) is
  the specific write that has now twice failed to complete reliably at
  the zero-headroom boundary.
- `Zend/zend.c`: a new file-scope block, guarded by
  `#ifdef MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`, declares
  `extern void microphp_compact_marker(const char *marker);` (a second,
  self-sufficient declaration in this translation unit, alongside the
  existing `microphp_heap_report()` declaration from `patches/033`).
  Inside `zend_activate()`: the existing
  `microphp_heap_report("zend_activate: before init_compiler")` call is
  now wrapped so that, when the new flag is active, it is replaced by
  `microphp_compact_marker("MP:ZA:IC:B")`; when inactive, the original
  long report is unchanged. The existing
  `microphp_heap_report("zend_activate: after init_compiler")` call is
  kept unconditionally in both configurations (for compatibility, per
  the review's explicit instruction), but gains an additional
  `microphp_compact_marker("MP:ZA:IC:A")` immediately before it when the
  new flag is active — a decisive success signal that does not depend
  on that following long report completing.
- `Zend/zend_compile.c`: inside `init_compiler()`, a
  `#ifdef`-guarded local `extern void microphp_compact_marker(const char
  *marker);` declaration (scoped to this one function, since no other
  function in this file needs it), plus five short markers added
  immediately after each of the function's existing operations, with no
  operation reordered:
  - `MP:IC:ARENA` after the complete `CG(arena) = zend_arena_create(...)`
    assignment (placed after the whole `#ifdef
    MICROPHP_DIAG_SMALL_COMPILER_ARENA`/`#else`/`#endif` block, never
    between arena creation and the assignment, per the review's explicit
    requirement).
  - `MP:IC:DATA` after `zend_init_compiler_data_structures()`.
  - `MP:IC:RSRC` after `zend_init_rsrc_list()`.
  - `MP:IC:STREAM` after `zend_stream_init()`.
  - `MP:IC:EXIT` as the function's final statement, immediately before
    the closing brace.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to
  reflect the "quiet" twelve-flag combination as the current
  proven/candidate invocation for hardware testing, explicitly noting
  the deliberate omission of
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` and why.
- All thirty-five patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to every prior stage's baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (the quiet twelve-flag combination): FLASH text 2,347,580
  bytes / bss 93,520 bytes (dec 2,441,100, hex 0x253f8c) — 160 bytes
  larger than Stage 105's quiet eleven-flag candidate (2,347,420
  bytes), entirely from the new `microphp_compact_marker()` function and
  its seven short string literals.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `9d3ee2aaa0dc197a56468768729bb1dec3a18fffeab6438ef268ea0d111d1d2a`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1
  -DMICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1
  -DMICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1
  -DMICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SMALL_COMPILER_ARENA=1
  -DMICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS=1"`,
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` deliberately omitted).

## Starting point

`reviews/106-codex-review-quiet-stage-101-candidate.md` accepted Stage
105 (the quiet Stage 101 build configuration, no source change) for
hardware validation. `reviews/108-codex-review-stage-105-hardware.md`
reported the real hardware transcript (`reviews/107-stage-105-raw-serial.log`,
103 lines, down from Stage 101's own 145-line transcript): the quiet
build's reduced output confirmed
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` was truly absent, all
configured module MINITs still completed, request startup again reached
`zend_activate()`, and `gc_reset()` completed. The final output again
truncated during `"MicroPHP: HEAP[zend_activate: before
init_compiler]: ..."` — the identical boundary as before removing
roughly forty earlier records, which the review stated "disproves the
hypothesis that cumulative serial-output volume caused the stall."

The review traced this specifically to
`platform/pico/heap_probe.c::microphp_heap_report()`'s own long,
formatted `printf()` immediately followed by `fflush(stdout)`: the
truncated record shows that this particular long diagnostic write does
not complete reliably at the zero-headroom boundary. It explicitly
stated this "does not prove whether the following 4 KiB arena
allocation succeeds" — i.e., Stage 101's actual experiment (the small
compiler arena) remains untested by either hardware run so far. It
directed adding compact, minimal breadcrumbs that avoid the failure
mode of the long report, to distinguish reaching `init_compiler()` at
all from failing inside one specific internal operation, without
changing any PHP runtime behavior, allocation size, or operation
ordering.

## Investigation and verification (per the review's required work)

- **Read the exact source of the truncation.** Confirmed
  `microphp_heap_report()`'s body in `platform/pico/heap_probe.c`: a
  single `printf()` call with eight interpolated fields (phase string,
  pointer, two longs, two longs, an int, and a pointer) followed by
  `fflush(stdout)` — a meaningfully longer, more complex write than any
  simple fixed string, consistent with the review's hypothesis that
  this specific call is what fails to complete at the boundary.
- **Designed the compact helper to avoid every property implicated in
  the failure.** `microphp_compact_marker()` takes no heap-state
  arguments, performs no `_sbrk` query, and calls no other diagnostic
  function — it is the simplest possible `printf()`/`fflush()` pair,
  printing one short literal string per call site.
- **Confirmed placement rule for the arena marker (review item 5).**
  `MP:IC:ARENA` is placed textually after the complete
  `#ifdef MICROPHP_DIAG_SMALL_COMPILER_ARENA / #else / #endif` block
  that performs the `CG(arena) = zend_arena_create(...)` assignment —
  never between the call to `zend_arena_create()` and the assignment of
  its result to `CG(arena)`, which is a single atomic C statement in
  either configuration and cannot be split regardless.
- **Telemetry-only verification (review's implicit requirement, matching
  every prior telemetry stage's discipline).** Generated the
  zero-context diff between the pristine (35-patch, before this change)
  `Zend/zend.c` and `Zend/zend_compile.c` and their edited versions:
  both contain **zero removed lines** — every changed hunk is a pure
  addition of `#ifdef`-guarded declarations and
  `microphp_compact_marker()` calls interleaved between the original,
  unchanged statements. This directly confirms no `zend_activate()` or
  `init_compiler()` operation was skipped, reordered, or altered, and
  that the Stage 101 4 KiB compiler arena, `zend_arena_create()` itself,
  generic arena growth behavior, and the separate 32 KiB AST arena in
  `Zend/zend_language_scanner.c` are all untouched.
- **Confirmed the markers are actually linked into the candidate
  binary.** `strings` on the built ELF finds all seven expected marker
  literals (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`), and `arm-none-eabi-nm`
  confirms `microphp_compact_marker` itself is defined and linked (not
  merely declared) in the final ELF. `microphp_compact_marker()`'s own
  definition in `platform/pico/heap_probe.c` is unconditionally
  compiled (it is not guarded by any `#ifdef`), but rebuilding and
  re-checking the plain diagnostics-off baseline confirmed
  `--gc-sections` discards it there as genuinely unreachable code,
  since no call site references it unless
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS` is defined — the same
  dead-code-elimination behavior already documented for other
  diagnostic-only symbols in reviews/069.

## Chosen change

`patches/035-compact-init-compiler-markers.patch`, two files
(`Zend/zend.c` and `Zend/zend_compile.c`), plus a direct edit to this
project's own `platform/pico/heap_probe.c` (not a php-src patch, since
that file lives outside the pinned submodule): the new helper function,
its two independent extern declarations (file-scope in `zend.c`,
function-local in `zend_compile.c`, matching each file's actual scope
of use), and the compact markers themselves, all guarded by
`MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`.

## Patch dependencies

Layered on top of `patches/019`-`034` (all kept active, unchanged).
Touches the same two files as `patches/033` (`Zend/zend.c`) and the
`patches/034`/`patches/100`-directed diagnostic in `Zend/zend_compile.c`
(`patches/034-small-compiler-arena-diag.patch`), but disjoint regions of
each — confirmed by `patch --fuzz=0` applying all relevant patches
cleanly in sequence with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Quiet twelve-flag candidate (Stage 105's eleven flags + compact markers) |
|---|---|---|
| Patches applied | 35 | 35 |
| `MICROPHP_DIAG_CFLAGS` | unset | exactly the twelve requested macros (confirmed present in `Zend/zend.c`'s and `Zend/zend_compile.c`'s actual compile commands); `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` confirmed absent from the entire build log |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| `__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit` present | yes, all four | yes, all four |
| `microphp_compact_marker` present | no — `--gc-sections` discards it as unreachable, since nothing calls it when the new flag is off | yes — called from the candidate's `zend_activate()`/`init_compiler()` call sites |
| FLASH usage (text) | 2,702,140 bytes | 2,347,580 bytes |
| bss | 93,788 bytes | 93,520 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's quiet twelve-flag candidate rebuild shows
exactly the same two lines already documented in reviews/069 — the new
compact-marker diagnostic introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/108's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with the quiet twelve-flag combination and confirm the ELF size and
   UF2 hash reported here (or record any difference, consistent with
   this project's known build-reproducibility debt).
2. Establish a privileged serial reader for the board's serial device
   *before* rebooting it into the new firmware, per reviews/104/108's
   own note, so the earliest output is not lost.
3. Load the UF2 via `picotool` while the board is in BOOTSEL mode and
   reboot into application mode.
4. Capture serial for at least 180 seconds. Preserve the complete raw
   transcript under `reviews/`.
5. Confirm `"MicroPHP: MP:ZA:IC:B"` appears in place of the previous
   unreliable long "before init_compiler" report.
6. The decisive evidence is the *last complete compact marker* reached:
   - No `MP:IC:ARENA`: the 4 KiB arena allocation did not complete.
   - `MP:IC:ARENA` but no `MP:IC:DATA`: failure is inside
     `zend_init_compiler_data_structures()`.
   - `MP:IC:DATA` but no `MP:IC:RSRC`: failure is inside
     `zend_init_rsrc_list()`.
   - `MP:IC:RSRC` but no `MP:IC:STREAM`: failure is inside
     `zend_stream_init()`.
   - `MP:IC:STREAM` but no `MP:IC:EXIT`: failure is in the remaining
     field initializations at the end of `init_compiler()` (unlikely,
     since they perform no allocation).
   - `MP:IC:EXIT` and `MP:ZA:IC:A`: `init_compiler()` completed
     successfully; continue through the existing `zend_activate()`
     phase markers (`init_executor()` onward) and request-startup
     markers to the next unmatched operation.
7. If a report call still truncates before any decisive compact marker
   is reached, the next stage should replace additional boundary
   reports with compact fixed strings rather than change any PHP
   runtime behavior, per reviews/108's own fallback guidance.
8. If `MICROPHP_RUNTIME_OK` appears, preserve the full successful run
   and stop adding reduction diagnostics.
9. Do not combine the hardware-evidence commit with a source change.

## Scope limits observed

Per the review's explicit prohibitions: no PHP behavior, allocation
size, or operation ordering was changed anywhere in this stage — both
edited files' diffs contain zero removed lines. The Stage 101 4 KiB
compiler arena, `zend_arena_create()` itself, generic arena growth
behavior, and the separate 32 KiB AST arena in
`Zend/zend_language_scanner.c` are all untouched. The quiet Stage 105
eleven-flag configuration (still omitting
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) remains unchanged. No
hardware flash was performed and no runtime success is claimed in this
stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript identifies the last complete compact marker reached before
the next boundary (or confirms `init_compiler()` completes and later
phase markers advance further, or that `MICROPHP_RUNTIME_OK` is
reached), the following stage should respond to exactly that evidence:
recovering startup memory elsewhere if the 4 KiB arena itself proves
insufficient, continuing the same narrow, evidence-first localization
pattern through the next unmatched operation if it succeeds, or
compacting further boundary reports if truncation persists. If
`MICROPHP_RUNTIME_OK` is reached, the appropriate next stage is instead
to convert the proven feature selection into permanent, maintained
build configuration and retire the temporary `MICROPHP_DIAG_*` switches
and phase-marker patches.
