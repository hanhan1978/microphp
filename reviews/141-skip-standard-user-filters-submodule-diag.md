# Stage 141 (reviews/140 next stage) — standard user_filters submodule omission diagnostic

Date: 2026-09-25

Status: `patches/042-skip-standard-user-filters-submodule-diag.patch`
(new, `php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE`,
a new off-by-default diagnostic that skips `ext/standard`'s
`BASIC_MINIT_SUBMODULE(user_filters)` call, replacing it with one
allocation-free heap report, and guards the matching
`BASIC_RSHUTDOWN_SUBMODULE(user_filters)` call with the same flag so
it is never invoked without its MINIT. `ext/standard/user_filters.c`
itself remains fully compiled and unmodified. The candidate (the
sixteen Stage 137 flags plus this new one, seventeen total) builds
cleanly with zero unresolved symbols; the ELF carries all seventeen
macros, the new marker string exactly once, and all seven compact
compiler markers. **Per reviews/140's explicit instruction, no
hardware flash was performed in this implementation stage.**

## Result

- `ext/standard/basic_functions.c`:
  - `PHP_MINIT_FUNCTION(basic)`'s `BASIC_MINIT_SUBMODULE(user_filters)`
    call is wrapped in `#ifdef
    MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE / #else /
    #endif`, mirroring the pattern patches/036 established for
    `user_streams`: under the diagnostic, the submodule MINIT call is
    skipped entirely and replaced by one
    `microphp_heap_report("standard MINIT: skipped user_filters
    (diagnostic)")` call (with a local `extern void
    microphp_heap_report(const char *phase);` declared at this site,
    since neither `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` nor
    `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` is active in this
    candidate); under `#else`, the original
    `BASIC_MINIT_SUBMODULE(user_filters)` line is unchanged.
  - `PHP_RSHUTDOWN_FUNCTION(basic)`'s
    `BASIC_RSHUTDOWN_SUBMODULE(user_filters)` call is wrapped in the
    same `#ifdef`/`#else`/`#endif`: under the diagnostic, the call is
    skipped entirely (no replacement statement — this is the key
    difference from `user_streams`, which has no matching RSHUTDOWN
    call to guard); under `#else`, the original call is unchanged.
  - All other MINIT/RSHUTDOWN submodule calls, every previously
    accepted diagnostic, the Stage 101 4 KiB compiler arena, and the
    compact compiler markers are untouched.
- All forty-two patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current seventeen-flag combination (it had been left at Stage 129's
  sixteen-flag list through Stages 133 and 137; this stage also
  catches that comment up to Stage 137's actual candidate before
  adding the new flag).
- `PORTING.md`'s changelog updated to narrate Stages 129 through 141
  and its patch-count/list bullet updated from 38 to 42 patches
  (twenty-four temporary diagnostic patches, `patches/019`-`042`).

## Starting point

`reviews/138-codex-review-...` (approval) accepted Stage 137 (the
embed SAPI `dl()` additional-function omission, patches/041) for
hardware validation. `reviews/140-codex-review-stage-137-hardware.md`
reported the real hardware transcript (`reviews/139-stage-137-raw-serial.log`):
the `dl()` omission executed and retained one page (break
`0x2007f000`, 4,096 bytes remaining, 43 `sbrk` calls unchanged through
standard MINIT completion, embed MINIT completion, request-startup
entry, interned-string activation, output activation,
`zend_activate()` entry, and `gc_reset()` completion), `MP:ZA:IC:B`
then appeared, but the unchanged 4 KiB compiler arena
(`zend_arena_create(4 * 1024)`, patches/034) still failed to allocate
(`malloc 4096 failed`; `MP:IC:ARENA` absent).

The review concluded a 4,096-byte `malloc` against exactly 4,096
reported bytes remaining cannot succeed once allocator
bookkeeping/alignment and the strict heap/stack boundary are
accounted for, and directed recovering one additional 4 KiB page
rather than shrinking the arena again or weakening the stack limit.
Two independent earlier RP2350 hardware transcripts
(`reviews/099-stage-097-raw-serial.log` lines 97-102,
`reviews/103-stage-101-raw-serial.log` lines 97-102) reproducibly show
standard's `user_filters` MINIT is the operation that obtains this
project's fourth-from-last 4 KiB heap page (break `0x2007e000` with
8,192 bytes remaining before `user_filters`, break `0x2007f000` with
4,096 bytes remaining after). Source inspection confirmed
`PHP_MINIT_FUNCTION(user_filters)` registers the `php_user_filter`
class, the `StreamBucket` class, two resource destructors, and the six
`PSFS_*` constants — none of its PHP-visible functions are present in
this build's active curated function table. Unlike `user_streams`,
`user_filters` has a matching `BASIC_RSHUTDOWN_SUBMODULE(user_filters)`
call, so reviews/140 directed guarding both call sites with the same
flag.

## Verification performed this stage

- Rebuilt the candidate (forty-two patches applied, the sixteen
  Stage 137 flags plus `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE`,
  via `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly seventeen macros: the sixteen Stage 137 flags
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
  `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`,
  `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`) plus the new
  `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE`;
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` are both confirmed absent.
- Confirmed via `strings` on the final ELF that the new marker string
  `"standard MINIT: skipped user_filters (diagnostic)"` appears
  **exactly once**.
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the
  binary.
- FLASH `text` 2,322,876 bytes / `bss` 93,460 bytes (dec 2,416,336, hex
  `0x24ded0`) — 1,712 bytes smaller (and 12 bytes less `bss`) than
  Stage 137's own candidate (2,324,588 bytes / 93,472 bytes),
  consistent with `--gc-sections` discarding `user_filters.c`'s
  now-unreachable class/resource-registration code and static data
  once its MINIT/RSHUTDOWN registration calls are both skipped.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `78076a01cce3992bdfffdd296012143611da6d85c49d6dadb45cebcaa5d3ccdf`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage; `patches/042`'s only functional-path hunks are two
  `#ifdef`/`#else`/`#endif` wraps, each around one pre-existing
  statement with that statement preserved verbatim in `#else`,
  matching every prior omission-diagnostic stage's established
  zero-cost-when-off pattern.

## Chosen change

`patches/042-skip-standard-user-filters-submodule-diag.patch`, one
file (`ext/standard/basic_functions.c`): wraps
`BASIC_MINIT_SUBMODULE(user_filters)` so the diagnostic build replaces
it with one heap report, and wraps the matching
`BASIC_RSHUTDOWN_SUBMODULE(user_filters)` so the diagnostic build
skips it entirely (no report needed), while `#else` reproduces both
original calls byte-for-byte. Reuses the existing
`microphp_heap_report()` facility; introduces no new reporter and
touches no other file. `ext/standard/user_filters.c` is untouched.

## Patch dependencies

Layered on top of `patches/001`-`041` (all kept active, unchanged).
Touches the same file as `patches/023`, `024`, `028`, `029`, `030`,
`031`, `036` (`ext/standard/basic_functions.c`), but disjoint regions
in each — confirmed by `patch --fuzz=0` applying all forty-two patches
cleanly in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/140's explicit prohibitions: `ext/standard/user_filters.c`
is not modified — no function, class, constant, source entry, or
generated arginfo removed; no other module/submodule, wrapper, SAPI
registration, allocator behavior, stack boundary, compiler-arena size,
compact marker, or previously accepted diagnostic is changed. The
compiler arena was not shrunk further and the stack limit was not
weakened. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/140's acceptance criteria: flash the candidate UF2
(SHA-256 above) to the RP2350 Pico 2 W with a privileged serial reader
already active, capture at least 180 seconds of transcript, and
confirm the focused `"standard MINIT: skipped user_filters
(diagnostic)"` marker appears with break `0x2007e000` and
approximately 8,192 bytes remaining through request startup. The
decisive success criterion is whether `MP:IC:ARENA` now appears for
the first time, proving the unchanged 4 KiB compiler arena was
finally allocated. If it does, continue through `MP:IC:DATA`,
`MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, `MP:ZA:IC:A`, script
evaluation, and whether `MICROPHP_RUNTIME_OK` appears. If the break
remains `0x2007f000`, first verify the new branch executed and that
both detailed telemetry flags were absent before proposing a second
memory reduction.
