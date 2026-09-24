# Stage 129 (reviews/128 next stage) — post-MINIT heap telemetry diagnostic

Date: 2026-09-24

Status: `patches/039-post-minit-heap-reports.patch` (new, `php-src`)
adds `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`, a new off-by-default
diagnostic that reports allocation-free heap state at seven points
between the last previously-measured module-MINIT report and the
existing `request RINIT: entry` report, exactly as reviews/128
specified. Both the diagnostics-off path and the combined
sixteen-flag candidate (Stage 125's fifteen flags plus this new one,
still omitting `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) build
cleanly with zero unresolved symbols; the candidate ELF carries all
sixteen diagnostic macros and every new phase-marker string exactly
once. **Per reviews/128's explicit instruction, no hardware flash was
performed in this implementation stage** — the candidate UF2 has not
yet been observed on real hardware; that flash-and-capture cycle is
the next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `main/main.c`'s `php_module_startup()`: four new
  `#ifdef MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`-guarded
  `microphp_heap_report()` calls, interleaved between unchanged
  statements — immediately after `zend_startup_modules()` returns;
  immediately before and after the `zend_finalize_system_id()` /
  `module_initialized` phase; and immediately before and after
  `zend_post_startup()`. This file's own unconditional
  `extern void microphp_heap_report(const char *phase);` declaration
  (from patches/020/024) already covers it, so no new declaration was
  added here.
- `sapi/embed/php_embed.c`'s `php_embed_init()`: two new guarded
  `microphp_heap_report()` calls — immediately after
  `php_embed_module.startup()` (the MINIT call) returns successfully,
  and immediately before calling `php_request_startup()`, after the
  SAPI's own `SG(request_info)` field assignments. This is the first
  diagnostic patch to touch this file, so a new, self-sufficient
  file-scope `extern void microphp_heap_report(const char *phase);`
  declaration was added under the same flag, since `main/main.c`'s
  declaration lives in a separate translation unit.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full sixteen-flag combination as the current proven/candidate
  invocation for the next build.
- All thirty-nine patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- Every changed hunk in both files is a pure, `#ifdef`-guarded
  addition with no `#else` branch and zero removed lines — confirmed
  directly from the diff. No operation in either function is skipped,
  reordered, or altered.

## Starting point

`reviews/126-codex-review-skip-standard-ftp-url-wrapper.md` accepted
Stage 125 (the FTP URL-wrapper omission, alongside the already-accepted
HTTP omission) for hardware validation.
`reviews/128-codex-review-stage-125-hardware.md` reported the real
hardware transcript (`reviews/127-stage-125-raw-serial.log`, 112
records): both focused skips executed with the final page still free
(`brk=0x2007f000`, `remaining_to_stack_limit=4096`, `sbrk_calls=43`),
and the page was still free at `"module MINIT: after standard
(completed)"`. But by the existing `"request RINIT: entry"` report, one
page had already been acquired (`brk=0x20080000`,
`remaining_to_stack_limit=0`, `sbrk_calls=44`). Request startup then
reached `MP:ZA:IC:B` and failed the unchanged 4 KiB compiler arena
exactly as before, with `MP:IC:ARENA` absent.

This disproved the expectation that retaining the page through standard
MINIT alone was sufficient, but did not by itself identify which of
several unmeasured operations between those two points is responsible:
the remainder of `php_module_startup()`
(`zend_startup_extensions()`, `zend_collect_module_handlers()`,
additional-function registration, `zend_disable_functions()`, Core's
MINFO wiring, `zend_observer_post_startup()`,
`zend_init_internal_run_time_cache()`, `zend_finalize_system_id()`,
`zend_post_startup()`), the return through `php_embed_init()`, and this
SAPI's own request-field assignments before calling
`php_request_startup()`.

reviews/128 directed adding one off-by-default, observation-only
diagnostic bracketing five exact points across `main/main.c` and
`sapi/embed/php_embed.c` with allocation-free `microphp_heap_report()`
calls, reusing the existing reporter, with no change to operation
order, allocator behavior, stack limit, or the compiler arena, and no
further functional omission in the same patch.

## Verification performed this stage

- Rebuilt the candidate (39 patches applied, all sixteen
  `MICROPHP_DIAG_*` flags set via `MICROPHP_DIAG_CFLAGS`): the firmware
  link completed (93/93 objects), and `arm-none-eabi-nm -u` on the
  final ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly the sixteen requested macros
  (`MICROPHP_DIAG_SKIP_DATE_MODULE`, `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS`,
  `MICROPHP_DIAG_SKIP_REFLECTION_MODULE`, `MICROPHP_DIAG_MINIMAL_URI_MODULE`,
  `MICROPHP_DIAG_SKIP_SPL_MODULE`, `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS`,
  `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE`,
  `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE`,
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`,
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS`,
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA`,
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`,
  `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE`,
  `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`,
  `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`, and the new
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`); `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
  is confirmed absent everywhere.
- Confirmed via `strings` on the final ELF that each of the seven new
  phase strings appears **exactly once**:
  `"php_module_startup: after zend_startup_modules"`,
  `"php_module_startup: before zend_finalize_system_id"`,
  `"php_module_startup: after zend_finalize_system_id/module_initialized"`,
  `"php_module_startup: before zend_post_startup"`,
  `"php_module_startup: after zend_post_startup"`,
  `"embed_init: after php_embed_module.startup (MINIT)"`, and
  `"embed_init: before php_request_startup (RINIT)"`.
- Confirmed the compact compiler markers (`MP:IC:ARENA`,
  `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the binary.
- FLASH `text` 2,325,396 bytes / `bss` 93,472 bytes (dec 2,418,868, hex
  `0x24e8b4`) — 456 bytes larger than Stage 125's own fifteen-flag
  candidate (2,324,940 bytes), consistent with seven new
  allocation-free report call sites and their format strings; no other
  size-affecting change is expected or observed.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `8fc1747e1d89c9ef9d01a8159f17fea46104990392115f27f634b210a28774e1`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every hunk in `patches/039`'s diff is a pure `#ifdef`-guarded
  addition with no `#else` branch and zero removed lines, matching the
  pattern every prior telemetry-only stage in this series (e.g.
  Stage 77, 93, 97) has already confirmed contributes zero bytes to the
  diagnostics-off path; an independent baseline rebuild remains
  advisable before hardware validation.

## Chosen change

`patches/039-post-minit-heap-reports.patch`, two files
(`main/main.c`, `sapi/embed/php_embed.c`): a new
`MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`-guarded set of seven
allocation-free `microphp_heap_report()` calls bracketing the
unmeasured boundary reviews/128 identified. Reuses the existing
`microphp_heap_report()` facility; introduces no new reporter and
changes no operation order.

## Patch dependencies

Layered on top of `patches/001`-`038` (all kept active, unchanged).
Touches the same file as `patches/007`, `008`, `019`, `022`, `023`,
`024`, `025`, `027`, `028`, `032`, and `033` (`main/main.c`), and the
same file as `patches/019` (`sapi/embed/php_embed.c`), but disjoint
insertion points in each.

## Scope limits observed

Per reviews/128's explicit prohibitions: no operation in
`php_module_startup()` or `php_embed_init()` is skipped, reordered, or
altered; the Stage 101 4 KiB compiler arena, the HTTP/FTP URL-wrapper
omissions, and every other previously accepted diagnostic are
untouched; no other reduction or functional omission was combined into
this patch. No hardware flash was performed and no runtime success is
claimed in this stage.

Not yet done, left for a follow-up: PORTING.md's changelog still needs
updating to record this as the sixteen-flag current candidate, and an
independent diagnostics-off baseline rebuild is still outstanding.

## Next stage

Per reviews/128's acceptance criteria: flash the candidate UF2
(SHA-256 above) to the RP2350 Pico 2 W with a privileged serial reader
already active, capture at least 180 seconds of transcript, and
identify the first adjacent telemetry pair where `brk` changes from
`0x2007f000` to `0x20080000` and `sbrk_calls` changes from 43 to 44.
Preserve the later compact-compiler-marker result as a control. Do not
propose another functional omission until that boundary is measured.
