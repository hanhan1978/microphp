# Stage 117 (reviews/116 next stage) — fourteen-flag URL-wrapper telemetry build

Date: 2026-09-24

Status: No source change and no new patch were made in this stage.
This stage builds and verifies a fourteen-flag candidate configuration
from the existing, unmodified 36-patch series: Stage 113's thirteen
flags (including `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE`)
plus `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` re-enabled, specifically
to observe the six `php_register_url_stream_wrapper()` calls'
before/after heap deltas that reviews/116 identified as the region
between the now-skipped `user_streams` MINIT and the still-failing
compiler-arena allocation. **The fourteen-flag candidate UF2 has not
yet been flashed or observed on real hardware** — performing that
flash-and-capture cycle is the next action for whoever has physical
hardware access, after an independent rebuild review.

## Result

- Confirmed by direct source inspection, before building anything, that
  the instrumentation reviews/116 asked for already exists in full: all
  six `php_register_url_stream_wrapper()` call sites inside
  `PHP_MINIT_FUNCTION(basic)` (`php`, `file`, `glob`, `data`, `http`,
  `ftp`) already have complete, correctly `#ifdef
  MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`-guarded before/after
  `microphp_heap_report()` calls — added back in `patches/028`
  (Stage 77) and unmodified by any of the later `patches/029`-`036`
  diagnostics. No missing report was found and no new heap-report call
  was added, per reviews/116's own conditional instruction ("If any
  boundary is missing, add only the missing allocation-free heap
  reports").
- Built from a clean pinned PHP 8.5 tree with all 36 existing patches
  (no series change) using the fourteen flags:
  `MICROPHP_DIAG_SKIP_DATE_MODULE=1`,
  `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`,
  `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`,
  `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`,
  `MICROPHP_DIAG_SKIP_SPL_MODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1`,
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1`,
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1`,
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA=1`,
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1`, and
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1` (the one flag added back
  for this stage's investigation).
- Confirmed the actual `ext/standard/basic_functions.c` compile command
  contains exactly these fourteen `-DMICROPHP_DIAG_*` definitions.
- Confirmed via `strings` on the linked ELF that all ten expected
  before/after marker strings for the five URL wrappers this cross
  build actually compiles (`php`, `file`, `data`, `http`, `ftp`) are
  present. The `glob` wrapper's own before/after markers are absent
  from the binary, but this is expected and pre-existing: `patches/012`
  (an early, permanent porting patch, unrelated to this diagnostic
  series) ensures `HAVE_DIRENT_H` is never defined for this
  cross-compiled target, so the entire
  `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)` block containing
  the `glob` wrapper registration and its telemetry compiles out
  entirely — not a gap introduced or left by this stage.
- `arm-none-eabi-nm -u` on the final ELF: empty (zero unresolved
  symbols). Required symbols `__StackLimit`, `__wrap__sbrk`,
  `__wrap_malloc`, `microphp_heap_report`, and `microphp_compact_marker`
  are all present.
- ELF size: FLASH text 2,348,188 bytes / data 0 bytes / bss 93,516
  bytes (dec 2,441,704, hex 0x2541e8) — 1,536 bytes larger than Stage
  113's own quiet thirteen-flag candidate (2,346,652 bytes), consistent
  with re-enabling `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`'s
  telemetry code (its `microphp_heap_report()` call sites and
  `snprintf()` format strings throughout `PHP_MINIT_FUNCTION(basic)`).
- Warning status: the full unique warning set from this build is the
  same twelve lines already established across every candidate build in
  this series (ten pre-existing cross-architecture warnings plus the
  two `ext/uri/php_uri.c` dead-code warnings documented in reviews/069)
  — re-enabling `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` introduces
  zero new warnings, as already established in Stage 105's equivalent
  check (in reverse).
- Fourteen-flag candidate `microphp.uf2` SHA-256 (64 hex characters,
  verified via `python3 -c "print(len(h))"` on the raw `sha256sum`
  output before transcribing):
  `a78b4196b00e8fbce7805942f07aa5b380f47db7c3d10f7eab21b5a72df69c11`.
- `git status --porcelain` and `git -C php-src status --porcelain` are
  both empty throughout — confirming no source change, no new patch,
  and no modification to the pinned submodule.

## Starting point

`reviews/114-codex-review-skip-standard-user-streams.md` accepted Stage
113 (the `user_streams` MINIT omission) for hardware validation.
`reviews/116-codex-review-stage-113-hardware.md` reported the real
hardware transcript (`reviews/115-stage-113-raw-serial.log`, 109 lines):
the new skip branch executed exactly as intended — at
`"standard MINIT: skipped user_streams (diagnostic)"`, `brk=2007F000`,
`used=417708`, `remaining_to_stack_limit=4096`, `sbrk_calls=43` — the
final 4 KiB page was still free at that exact point. However, by
`"module MINIT: after standard (completed)"`, one additional 4 KiB
page had already been consumed (`brk=20080000`, `used=421804`,
`remaining_to_stack_limit=0`, `sbrk_calls=44`), and request startup
later failed at the unchanged compiler-arena boundary exactly as before
(`"MP:ZA:IC:B"` followed by `malloc 4096 failed`, no `"MP:IC:ARENA"`).

The review concluded its own prior hypothesis — that
`PHP_MINIT(user_streams)` itself consumed the final page — was too
strong: earlier hardware transcripts had only bracketed the region
broadly enough that the allocation appeared to follow that submodule.
This run proves the `user_streams` call can be skipped while
subsequent standard-MINIT work still consumes the page. Direct source
inspection in the review narrowed the remaining candidate region to
exactly the six `php_register_url_stream_wrapper()` calls between
`user_streams`' (now-skipped) call site and `PHP_MINIT_FUNCTION(basic)`'s
return — one of these registrations (or their cumulative cost) triggers
the page allocation, but the review stated the hardware evidence did
not yet justify choosing one wrapper to omit. It directed one
instrumentation-only run before any further behavior change: re-enable
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` (already fully
instrumenting this exact region since Stage 77/`patches/028`) as a
fourteenth flag alongside Stage 113's existing thirteen, explicitly
prohibiting any new omission, wrapper removal, arena change, stack
change, or allocator change in this stage.

## Investigation detail

- **Confirmed no instrumentation gap exists (review's own conditional
  requirement).** Read the exact call sequence for all six URL wrapper
  registrations in the freshly re-applied 36-patch source: each of
  `php`, `file`, `glob`, `data`, `http`, and `ftp` already has a
  `#ifdef MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`-guarded `"standard
  MINIT: before url_stream_wrapper <name>"` report immediately before
  its `php_register_url_stream_wrapper()` call and a matching `"...
  after url_stream_wrapper <name>"` report immediately after — added in
  `patches/028` (Stage 77) and never modified since. No source edit was
  needed or made.
- **No accidental behavior change from re-enabling the flag.** Because
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` only ever gates
  before/after `microphp_heap_report()` *telemetry* calls and never
  alters control flow, program logic, or MINIT/MSHUTDOWN/RINIT
  sequencing (the same property already relied upon when this flag was
  *removed* in Stage 105), re-enabling it changes only how much is
  printed, not what happens.
- **Confirmed the `glob` wrapper's absent telemetry is a pre-existing,
  unrelated exclusion, not a gap.** `patches/012-exclude-glob-wrapper.patch`
  (an early, permanent porting patch establishing that
  `HAVE_DIRENT_H` is never defined for this cross-compiled target) means
  the `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)` block
  containing both `glob`'s registration and its telemetry compiles out
  entirely in every build in this series, including every prior
  candidate — this stage does not change that.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the fourteen-flag candidate from a clean
   pinned PHP 8.5 tree with the unmodified 36-patch series and the
   fourteen flags listed above, and confirm the ELF size and UF2 hash
   reported here (or record any difference, consistent with this
   project's known build-reproducibility debt).
2. Establish a privileged serial reader for the board's serial device
   *before* rebooting it into the new firmware, so the earliest output
   is not lost.
3. Load the UF2 via `picotool` while the board is in BOOTSEL mode and
   reboot into application mode.
4. Capture serial for at least 180 seconds. Preserve the complete raw
   transcript under `reviews/`.
5. The decisive evidence, per reviews/116's own instruction, is the
   first before/after wrapper pair where `brk` moves from `0x2007f000`
   to `0x20080000` and `sbrk_calls` moves from 43 to 44 — record every
   `"standard MINIT: before/after url_stream_wrapper <name>"` marker in
   order (`php`, `file`, `data`, `http`, `ftp`; `glob` is compiled out
   in this target) with its exact heap reading, and identify which one
   wrapper's registration (or whether it only manifests once several
   have run) is responsible for that page allocation.
6. Confirm whether `"MP:IC:ARENA"` still fails to appear (the compiler
   arena boundary is unchanged in this stage, so it is expected to fail
   exactly as in reviews/116's own transcript) — this stage's evidence
   is about locating the URL-wrapper page cost, not about resolving the
   arena boundary itself.
7. Do not combine the hardware-evidence commit with a source change.

## Scope limits observed

Per the review's explicit prohibitions: no new omission flag was added,
no URL wrapper was removed, the Stage 101 4 KiB compiler arena was not
changed or shrunk further, the stack limit was not changed, and no
allocator behavior was altered. Stage 113's thirteen flags (including
the `user_streams` MINIT skip) remain exactly as committed. No hardware
flash was performed and no runtime success or failure is claimed in
this stage.

## Next stage

Once an independent rebuild confirms this fourteen-flag candidate and a
180-second (or longer) hardware capture identifies the exact
`url_stream_wrapper` registration (or cumulative point) responsible for
the final 4 KiB page allocation, the following stage should implement
one narrow, reversible diagnostic targeting exactly that finding —
skipping or deferring the specific responsible wrapper registration (or
investigating a different recovery target if the evidence points
elsewhere) — without combining it with any other reduction in the same
implementation stage, per this project's established evidence-first
localization discipline.
