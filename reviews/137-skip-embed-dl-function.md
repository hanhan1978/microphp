# Stage 137 (reviews/136 next stage) — embed SAPI dl() additional-function omission diagnostic

Date: 2026-09-25

Status: `patches/041-skip-embed-dl-function.patch` (new, `php-src`)
adds `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`, a new off-by-default
diagnostic that sets `php_embed_module.additional_functions` to `NULL`
instead of the embed SAPI's one-entry `dl()` function table, with one
allocation-free marker reusing `microphp_heap_report()`. The
`additional_functions` table and `dl()`'s own implementation remain
fully compiled; `php_module_startup()`'s generic additional-functions
block (patches/040) is untouched and naturally takes its existing
"skipped" branch because the SAPI pointer is now `NULL`. This
candidate swaps `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` out for the
new flag, per reviews/136's explicit instruction that the detailed
post-MINIT telemetry completed its purpose — sixteen diagnostic
definitions total, the same count as Stage 129/133. The candidate
builds cleanly with zero unresolved symbols; the ELF carries all
sixteen macros, the new marker string exactly once, and all seven
compact compiler markers. **Per reviews/136's explicit instruction, no
hardware flash was performed in this implementation stage.**

## Result

- `sapi/embed/php_embed.c`:
  - The `microphp_heap_report()` extern declaration (added by
    patches/039, previously guarded solely by
    `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`) is now guarded by
    `defined(MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS) ||
    defined(MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION)`, so either
    diagnostic can use it independently without a duplicate
    declaration. No other change to the declaration or its comment's
    substance (one sentence appended noting the reuse).
  - In `php_embed_init()`, the single
    `php_embed_module.additional_functions = additional_functions;`
    statement is wrapped in `#ifdef
    MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION / #else / #endif`. Under the
    diagnostic, the assignment becomes `NULL` and one
    `microphp_heap_report("embed_init: skipped dl() additional
    function (diagnostic)")` call follows, before the MINIT
    (`php_embed_module.startup()`) call a few lines below. Under
    `#else`, the line is byte-for-byte the original.
- All forty-one patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- With both `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION` and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` undefined, this file is
  byte-for-byte identical to its patches/039 state except for the one
  widened `#if` guard line (a no-op when neither flag is defined).

## Starting point

`reviews/134-codex-review-extended-post-minit-heap-reports.md`
accepted Stage 133 (the fourteen new post-MINIT heap reports
bracketing `zend_startup_extensions()`,
`zend_collect_module_handlers()`, the `additional_functions` block,
`zend_disable_functions()`, the Core module lookup, `zend_observer_post_startup()`,
and `zend_init_internal_run_time_cache()`) for hardware validation.
`reviews/136-codex-review-stage-133-hardware.md` reported the real
hardware transcript (`reviews/135-stage-133-raw-serial.log`, 127
records): the heap is unchanged through `zend_startup_extensions()`
and `zend_collect_module_handlers()` (`brk=0x2007f000`,
`remaining_to_stack_limit=4096`, `sbrk_calls=43` before and after
both), but the optional additional-functions branch runs and crosses
the page boundary:

```
before additional_functions: brk=0x2007f000, sbrk_calls=43
after additional_functions (taken): brk=0x20080000, sbrk_calls=44
```

Every later operation leaves the break unchanged (the Core-module
branch is also taken but is not the initial boundary). Source
inspection in the review found the embed SAPI's `additional_functions`
table contains exactly one entry, `dl()`, assigned in
`php_embed_init()` and registered persistently by
`php_module_startup()`'s generic additional-functions block. Dynamic
extension loading is unavailable and out of scope for this bare-metal
target; the candidate already links its PHP extensions statically.

reviews/136 directed adding one off-by-default diagnostic,
`MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`, that sets
`php_embed_module.additional_functions` to `NULL` instead of the
table (leaving the original assignment unchanged in the `#else`
path), with one allocation-free marker reusing
`microphp_heap_report()` placed before module startup, leaving the
table and `dl()`'s implementation compiled, and not touching
`php_module_startup()`'s generic block. The candidate should keep the
same 16-flag count by swapping in this new flag for
`MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`.

## Verification performed this stage

- Rebuilt the candidate (forty-one patches applied, the fifteen
  Stage 125 flags plus `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly sixteen macros: the fifteen Stage 125 flags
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
  `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`) plus the new
  `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`; `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`
  and `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` are both confirmed
  absent.
- Confirmed via `strings` on the final ELF that the new marker string
  `"embed_init: skipped dl() additional function (diagnostic)"`
  appears **exactly once**.
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the
  binary.
- FLASH `text` 2,324,588 bytes / `bss` 93,472 bytes (dec 2,418,060, hex
  `0x24e58c`) — 352 bytes **smaller** than Stage 125's own
  fifteen-flag candidate (2,324,940 bytes), consistent with dropping
  the heavier post-MINIT telemetry call sites and strings in favor of
  one new report call plus a `NULL` assignment, and with
  `--gc-sections` now able to discard `dl()`'s registration glue since
  no code takes the address of the `additional_functions` table via
  the SAPI struct in this build.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `a38453123eca7631215e4a065789dbaa0b96ec36eb4bace1bd96d47cb67d2c15`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage; `patches/041`'s only functional-path hunk is a straight
  `#ifdef`/`#else`/`#endif` wrap around one pre-existing assignment
  with the original line preserved verbatim in `#else`, matching every
  prior omission-diagnostic stage's established zero-cost-when-off
  pattern.

## Chosen change

`patches/041-skip-embed-dl-function.patch`, one file
(`sapi/embed/php_embed.c`): widens the existing
`microphp_heap_report()` extern declaration's guard to cover the new
flag, and wraps the `additional_functions` assignment in
`#ifdef MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION` so the diagnostic build
assigns `NULL` and emits one marker, while `#else` reproduces the
original assignment byte-for-byte. Reuses the existing
`microphp_heap_report()` facility; introduces no new reporter and
touches no other file.

## Patch dependencies

Layered on top of `patches/001`-`040` (all kept active, unchanged).
Touches the same file as `patches/019` and `patches/039`
(`sapi/embed/php_embed.c`), but disjoint regions — confirmed by
`patch --fuzz=0` applying all forty-one patches cleanly in sequence
with no fuzz or offset warnings.

## Scope limits observed

Per reviews/136's explicit prohibitions: the `additional_functions`
table and `dl()`'s own implementation remain fully compiled and are
not removed from source; `php_module_startup()`'s generic
additional-functions block (`main/main.c`, patches/040) is not
touched — it takes its existing "skipped" branch unmodified because
the SAPI pointer is now `NULL`; no other function, module, wrapper,
finalization phase, observer phase, or cache phase is omitted. The
Stage 101 4 KiB compiler arena and compact compiler markers are
unchanged. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/136's acceptance criteria: flash the candidate UF2
(SHA-256 above) to the RP2350 Pico 2 W with a privileged serial reader
already active, capture at least 180 seconds of transcript, and
confirm the focused `"embed_init: skipped dl() additional function
(diagnostic)"` marker appears, then follow the quiet compact path. The
decisive success criterion is whether `MP:IC:ARENA` now appears,
proving the unchanged 4 KiB compiler arena acquires the retained page.
If it does, continue through `MP:IC:DATA`, `MP:IC:RSRC`,
`MP:IC:STREAM`, `MP:IC:EXIT`, `MP:ZA:IC:A`, script evaluation, and
whether `MICROPHP_RUNTIME_OK` appears; if `MP:IC:ARENA` is still
absent, preserve the next exact failure before proposing another
omission.
