# Stage 149 (reviews/148 next stage) — standard url_scanner_ex four-lifecycle omission diagnostic

Date: 2026-09-25

Status: `patches/043-skip-standard-url-scanner-submodule-diag.patch`
(new, `php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE`,
a new off-by-default diagnostic that skips `ext/standard`'s
`BASIC_MINIT_SUBMODULE(url_scanner_ex)` call, replacing it with one
allocation-free heap report, and guards the matching `MSHUTDOWN`,
`RINIT`, and `RSHUTDOWN` submodule calls with the same flag (no
markers on those three) so none is ever invoked without its MINIT.
`ext/standard/url_scanner_ex.re` and its generated build entry remain
fully compiled and unmodified. The candidate (the seventeen Stage 141
flags plus this new one, eighteen total) builds cleanly with zero
unresolved symbols; the ELF carries all eighteen macros, the new
marker string exactly once, and all seven compact compiler markers.
**Per reviews/148's explicit instruction, no hardware flash was
performed in this implementation stage.**

## Result

- `ext/standard/basic_functions.c`, all four lifecycle call sites
  wrapped in `#ifdef MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE
  / #else / #endif`, mirroring the pattern patches/042 established for
  `user_filters`:
  - `PHP_MINIT_FUNCTION(basic)`'s
    `BASIC_MINIT_SUBMODULE(url_scanner_ex)`: under the diagnostic,
    skipped and replaced by one `microphp_heap_report("standard
    MINIT: skipped url_scanner_ex (diagnostic)")` call (with a local
    `extern void microphp_heap_report(const char *phase);` declared
    at this site, since neither detailed telemetry flag is active in
    this candidate); under `#else`, unchanged.
  - `PHP_MSHUTDOWN_FUNCTION(basic)`'s
    `BASIC_MSHUTDOWN_SUBMODULE(url_scanner_ex)`: under the diagnostic,
    skipped entirely (no report — MSHUTDOWN must not run without its
    MINIT); under `#else`, unchanged.
  - `PHP_RINIT_FUNCTION(basic)`'s
    `BASIC_RINIT_SUBMODULE(url_scanner_ex)`: under the diagnostic,
    skipped entirely (no report); under `#else`, unchanged.
  - `PHP_RSHUTDOWN_FUNCTION(basic)`'s
    `BASIC_RSHUTDOWN_SUBMODULE(url_scanner_ex)`: under the diagnostic,
    skipped entirely (no report); under `#else`, unchanged.
  - All other MINIT/MSHUTDOWN/RINIT/RSHUTDOWN submodule calls, every
    previously accepted diagnostic, the Stage 101 4 KiB compiler
    arena, and the compact compiler markers are untouched.
- All forty-three patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current eighteen-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 141's hardware
  result, Stage 145's telemetry localization, and this stage, and its
  patch-count/list bullet updated from 42 to 43 patches (twenty-five
  temporary diagnostic patches, `patches/019`-`043`).

## Starting point

`reviews/146-...` (approval) accepted Stage 145 (the build-only
eighteen-flag standard-MINIT telemetry candidate, no source change)
for hardware validation. `reviews/148-codex-review-stage-145-hardware.md`
reported the real hardware transcript (`reviews/147-stage-145-raw-serial.log`):
the `user_filters` skip still executed, leaving the break at
`0x2007e000` (8,192 bytes remaining, 42 `sbrk` calls). The detailed
reports then showed before/after `dir`, `array`, and `assert` all
unchanged at `0x2007e000`, but before `url_scanner_ex` was
`0x2007e000`/8,192/42 and after `url_scanner_ex` was
`0x2007f000`/4,096/43 — uniquely identifying
`BASIC_MINIT_SUBMODULE(url_scanner_ex)` as the operation that obtains
the page Stage 141 recovered. `exec` then left the break unchanged.
The rest of startup again reached `MP:ZA:IC:B`, then failed the
unchanged 4 KiB compiler arena (`malloc 4096 failed`; `MP:IC:ARENA`
absent).

Source inspection in the review found `PHP_MINIT_FUNCTION(url_scanner_ex)`
(`ext/standard/url_scanner_ex.re`) registers the `url_rewriter.tags`
and `url_rewriter.hosts` INI entries for the automatic URL/form
rewriting subsystem (session-ID propagation via
`output_add_rewrite_var()` and `output_reset_rewrite_vars()`); neither
public function is in this build's active curated function table, and
the session extension is disabled in this minimal build, so no
internal caller reaches the URL scanner. Automatic URL rewriting is
outside the current minimum embedded PHP execution target. Unlike
`user_filters`, `url_scanner_ex` has all four lifecycle calls, so
reviews/148 directed guarding all four with the same flag.

## Verification performed this stage

- Rebuilt the candidate (forty-three patches applied, the seventeen
  Stage 141 flags plus `MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE`,
  via `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly eighteen macros: the seventeen Stage 141 flags plus the new
  one; both `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` are confirmed absent (Stage
  145's telemetry flag was correctly removed again, as instructed).
- Confirmed via `strings` on the final ELF that the new marker string
  `"standard MINIT: skipped url_scanner_ex (diagnostic)"` appears
  **exactly once**.
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the
  binary.
- FLASH `text` 2,321,348 bytes / `bss` 93,460 bytes (dec 2,414,808, hex
  `0x24d8d8`) — 1,528 bytes smaller than Stage 141's own candidate
  (2,322,876 bytes), consistent with `--gc-sections` discarding
  `url_scanner_ex`'s now-unreachable code once all four lifecycle
  registration calls are skipped.
- `microphp.uf2`: size `4,635,136` bytes; SHA-256 (64 hex characters,
  verified via `awk '{print length($1)}'` on the raw `sha256sum`
  output before transcribing):
  `8f20cad6dda71d2b421f4bf6f394c132bb5fcf5b46e6c8e62b7f51da44535624`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage; `patches/043`'s only functional-path hunks are four
  `#ifdef`/`#else`/`#endif` wraps, each around one pre-existing
  statement with that statement preserved verbatim in `#else`,
  matching every prior omission-diagnostic stage's established
  zero-cost-when-off pattern.

## Chosen change

`patches/043-skip-standard-url-scanner-submodule-diag.patch`, one file
(`ext/standard/basic_functions.c`): wraps
`BASIC_MINIT_SUBMODULE(url_scanner_ex)` so the diagnostic build
replaces it with one heap report, and wraps the matching `MSHUTDOWN`,
`RINIT`, and `RSHUTDOWN` calls so the diagnostic build skips each
entirely (no reports), while `#else` reproduces all four original
calls byte-for-byte. Reuses the existing `microphp_heap_report()`
facility; introduces no new reporter and touches no other file.
`ext/standard/url_scanner_ex.re` is untouched.

## Patch dependencies

Layered on top of `patches/001`-`042` (all kept active, unchanged).
Touches the same file as `patches/023`, `024`, `028`, `029`, `030`,
`031`, `036`, `042` (`ext/standard/basic_functions.c`), but disjoint
regions in each — confirmed by `patch --fuzz=0` applying all
forty-three patches cleanly in sequence with no fuzz or offset
warnings.

## Scope limits observed

Per reviews/148's explicit prohibitions: `ext/standard/url_scanner_ex.re`,
its generated C source/build entry, `url_scanner_ex.h`,
`main/output.c`'s functions, INI definitions, and all public/internal
URL-scanner functions are not modified; output activation, session
configuration, any other standard submodule, allocator behavior, the
stack boundary, the compiler-arena size, and compact markers are all
unchanged. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/148's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture at least 180 seconds of transcript, and
confirm break `0x2007e000` and roughly 8 KiB remaining hold through
standard MINIT and request startup. The decisive expected sequence is
the new `"standard MINIT: skipped url_scanner_ex (diagnostic)"`
marker, then `MP:ZA:IC:B`, then `MP:IC:ARENA` for the first time —
proving the unchanged 4 KiB compiler arena was finally allocated —
followed by later compact markers through `MP:ZA:IC:A`, script
evaluation, and ideally `MICROPHP_RUNTIME_OK`. Do not combine this
omission with another memory reduction.
