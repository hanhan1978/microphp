# Stage 145 (reviews/144 next stage) — eighteen-flag standard-MINIT telemetry build

Date: 2026-09-25

Status: No source change and no new patch were made in this stage.
This stage builds and verifies an eighteen-flag candidate configuration
from the existing, unmodified 42-patch series (implementation commit
`34a96fe`, Stage 141's `user_filters` omission): the seventeen
Stage 141 flags plus `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
re-enabled, per reviews/144's explicit instruction, specifically to
observe the before/after heap deltas of every remaining `standard`
submodule MINIT call between the `dir` submodule and the existing
`user_streams` skip marker — the interval reviews/144 identified as
containing the still-unlocalized operation that now consumes the page
Stage 141 recovered. **The eighteen-flag candidate UF2 has not yet
been flashed or observed on real hardware** — that flash-and-capture
cycle is the next action for whoever has physical hardware access,
after an independent rebuild review.

## Result

- Confirmed by direct source inspection that the instrumentation
  reviews/144 asked for already exists in full:
  `patches/028-standard-minit-heap-reports.patch`'s
  `BASIC_MINIT_SUBMODULE` macro (guarded by
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) wraps *every* submodule
  call in `PHP_MINIT_FUNCTION(basic)`, including `array`, `assert`,
  `url_scanner_ex`, and `exec`, with allocation-free before/after
  `microphp_heap_report()` calls using the stringified module name
  (`#module`). No missing report was found and no new heap-report call
  was added, per reviews/144's own instruction not to introduce a new
  source patch.
- Built from a clean pinned PHP 8.5 tree with all 42 existing patches
  (no series change) using the eighteen flags:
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
  `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER=1`,
  `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE=1`, and
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1` (the one flag added
  back for this stage's investigation).
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` was not set.
- Confirmed the actual `ext/standard/basic_functions.c` compile command
  in `logs/php-build.log` contains exactly these eighteen
  `-DMICROPHP_DIAG_*` definitions, and that
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` does not appear anywhere in
  the build log.
- `arm-none-eabi-nm -u` on the final linked ELF reports **zero**
  unresolved symbols.
- Confirmed via `strings` on the pre-link, per-translation-unit object
  file `build/php-src/ext/standard/basic_functions.o` (not the final
  `microphp.elf`) that the stringified module-name literals `"array"`,
  `"assert"`, `"url_scanner_ex"`, and `"exec"` each appear **exactly
  once**, alongside the shared format strings `"standard MINIT: before
  %s"` and `"standard MINIT: after %s"` (also exactly once each, since
  every submodule call site shares the same two format-string
  literals — the module name is filled in via `snprintf()` at runtime,
  so no combined `"standard MINIT: before array"`-style string ever
  exists as a static literal in either the object file or the final
  binary). The per-TU object file was used for this check instead of
  the final ELF because `url_scanner_ex` alone survives as an
  exact-line match in the final `microphp.elf`'s `strings` output;
  `array`, `assert`, and `exec` do not, consistent with the final
  whole-program link's mergeable-string-section tail-merging (a known
  `ld` optimization under `-ffunction-sections -fdata-sections`)
  folding these short, common literals into the tails of unrelated
  longer strings elsewhere in the binary — not evidence of a missing
  or miscompiled report call, which the object-file check confirms
  directly.
- FLASH `text` 2,324,140 bytes / `data` 0 bytes / `bss` 93,460 bytes
  (dec 2,417,600, hex `0x24e3c0`) — 5,264 bytes larger than Stage 141's
  own seventeen-flag candidate (2,322,876 bytes), consistent with the
  high-volume before/after telemetry this one flag adds across every
  `standard` submodule call plus their stringified module-name
  literals; `bss` is unchanged (93,460 bytes both), as expected for a
  purely additive, allocation-free diagnostic.
- `microphp.uf2`: size `4,640,768` bytes; SHA-256 (64 hex characters,
  verified via `awk '{print length($1)}'` on the raw `sha256sum`
  output before transcribing):
  `f4a8004b38759cea28ed699cb86b63b2b5a96bb5d50f6840f262aebb12a3aea9`.
- All seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the final
  ELF's `strings` output (their presence in the binary reflects
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS` compiling correctly;
  which of them are actually reached at runtime remains a hardware
  question, as with every prior stage).
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` reference comment and
  `PORTING.md`'s standing candidate description are deliberately left
  unchanged: this eighteen-flag combination is a one-off localization
  build for this single hardware run, not a new standing candidate,
  matching reviews/144's instruction to "update only reproducible
  build documentation if needed" and the precedent set by Stage 117's
  identical situation (reviews/117).

## Starting point

`reviews/142-...` (approval) accepted Stage 141 (the `user_filters`
submodule omission, patches/042) for hardware validation.
`reviews/144-codex-review-stage-141-hardware.md` reported the real
hardware transcript (`reviews/143-stage-141-raw-serial.log`): the new
`"standard MINIT: skipped user_filters (diagnostic)"` marker executed
correctly, with break `0x2007e000`, 8,192 bytes remaining, and 42
`sbrk` calls — proving Stage 141 recovered the page previously
consumed inside `user_filters`. That state held through the existing
`before dir`/skipped-`dir`/`after dir` reports, but by the next
existing marker (`"standard MINIT: skipped user_streams
(diagnostic)"`), the break had already moved to `0x2007f000` (4,096
bytes remaining, 43 `sbrk` calls) — unchanged from there through
completion of standard MINIT, module startup, request-startup entry,
interned-string activation, output activation, `zend_activate()`
entry, and `gc_reset()` completion. `MP:ZA:IC:B` then appeared,
followed by `malloc 4096 failed to allocate memory`, with `MP:IC:ARENA`
still absent.

This confirmed: the `user_filters` skip is effective and should stay
enabled; a later standard-MINIT operation consumes the newly available
page; the unresolved allocation lies strictly after `dir` and before
the existing `user_streams` skip marker; and the unchanged 4 KiB
compiler arena still cannot allocate. In the current PHP source, the
submodule calls in that interval are `array`, `assert`,
`url_scanner_ex`, and `exec` (with conditional entries depending on
configuration), and the existing quiet marker set cannot distinguish
which one crosses the allocator page boundary.

reviews/144 directed, explicitly, *not* adding a new source patch or
omitting another module in this stage, and instead re-enabling the
existing `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` flag
(`patches/028`, already covering this entire interval) for one
high-volume localization build, with `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`
continuing to be omitted.

## Patch dependencies

None — no patch was added or modified in this stage. The candidate is
the unmodified 42-patch series from Stage 141
(`patches/001`-`042`), built with one additional pre-existing flag.

## Scope limits observed

Per reviews/144's explicit instructions: no new patch was introduced;
no module or submodule was omitted; `patches/043` was not created
merely to toggle an existing build flag; the compiler arena, stack
limit, and every previously accepted diagnostic are unchanged. No
hardware flash was performed in this build/report stage.

## Next stage

Per reviews/144's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture at least 180 seconds of transcript
(high-volume output is expected and acceptable for this one
localization run), and preserve the complete unedited transcript.
Locate the single before/after pair where the break transitions from
`0x2007e000` (8,192 bytes remaining, 42 `sbrk` calls) to `0x2007f000`
(4,096 bytes remaining, 43 `sbrk` calls) among the `array`, `assert`,
`url_scanner_ex`, and `exec` submodule reports. That operation becomes
the only candidate for the following source decision — do not combine
this localization run with its omission in the same stage.
