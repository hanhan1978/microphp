# Stage 125 (reviews/124 next stage) — standard FTP URL-wrapper omission diagnostic

Date: 2026-09-24

Status: `patches/038-skip-standard-ftp-url-wrapper-diag.patch` (new,
`php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`, a new
off-by-default diagnostic that skips `ext/standard`'s `"ftp"` URL
stream-wrapper register/unregister pair, mirroring exactly the pattern
`patches/037` already established for `"http"`. Both wrappers'
lifecycle pairs are now independently skippable while their stream
implementations remain fully compiled. No other URL wrapper, standard
submodule, class registration, or the Stage 101 4 KiB compiler arena
was touched. Both the diagnostics-off baseline and the combined
fifteen-flag candidate (Stage 121's fourteen flags plus this new one,
still omitting `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) build
cleanly with zero unresolved symbols; the compile log confirms all
fifteen diagnostic macros are actually present in the candidate's
compile commands and confirms
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` remains absent everywhere.
**Per reviews/124's explicit instruction, no hardware flash was
performed in this implementation stage** — the candidate UF2 has not
yet been observed on real hardware; that flash-and-capture cycle is the
next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `ext/standard/basic_functions.c`:
  - A new file-scope block, guarded by
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`, is inserted
    immediately before `PHP_MINIT_FUNCTION(basic)`, alongside (but
    independent of) `patches/037`'s equivalent block for `http`. It
    declares `extern void microphp_heap_report(const char *phase);`
    once, visible to both `PHP_MINIT_FUNCTION(basic)` and
    `PHP_MSHUTDOWN_FUNCTION(basic)` regardless of whether
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` is also active.
  - In `PHP_MINIT_FUNCTION(basic)`, the single
    `php_register_url_stream_wrapper("ftp", &php_stream_ftp_wrapper)`
    call is wrapped in
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER / #else / #endif`.
    Under the diagnostic, it is skipped entirely and replaced by one
    `microphp_heap_report("standard MINIT: skipped url_stream_wrapper
    ftp (diagnostic)")` marker. Under `#else`, the code — including its
    pre-existing, separately-guarded
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` before/after reports —
    is byte-for-byte unchanged from `patches/028`. The independently
    guarded HTTP skip block immediately before it (`patches/037`) is
    completely untouched.
  - In `PHP_MSHUTDOWN_FUNCTION(basic)`, the matching
    `php_unregister_url_stream_wrapper("ftp")` call is wrapped the same
    way; under the diagnostic it is skipped and replaced by one
    `microphp_heap_report("standard MSHUTDOWN: skipped
    url_stream_wrapper ftp (diagnostic)")` marker; under `#else` it is
    byte-for-byte the original line. The `php` unregister call and the
    independently guarded `http` unregister block immediately before
    it are untouched.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full fifteen-flag combination (Stage 121's fourteen flags plus
  this new one) as the current proven/candidate invocation for hardware
  testing.
- All thirty-eight patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to every prior stage's baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (Stage 121's fourteen flags plus this new one): FLASH text
  2,324,940 bytes / bss 93,472 bytes (dec 2,418,412, hex 0x24e6ec) —
  **21,768 bytes of FLASH and 44 bytes of bss smaller** than Stage
  121's own fourteen-flag candidate (2,346,708 bytes). With both the
  `http` and `ftp` URL-wrapper registrations skipped, no code anywhere
  in the retained build still takes the address of either
  `php_stream_http_wrapper` or `php_stream_ftp_wrapper`, so
  `--gc-sections` can now discard the bulk of
  `ext/standard/http_fopen_wrapper.c` and
  `ext/standard/ftp_fopen_wrapper.c`'s own stream-operation
  implementations — a much larger reduction than either wrapper's own
  individual removal produced alone, since removing only one still left
  the other wrapper's struct reachable and did not by itself unlock
  either file's dead code.
- Warning status: the full unique warning set from this build is the
  same twelve lines already established across every candidate build in
  this series (ten pre-existing cross-architecture warnings plus the
  two `ext/uri/php_uri.c` dead-code warnings documented in reviews/069)
  — no new `-Wunused-function`/`-Wunused-variable` warning appeared for
  either `http_fopen_wrapper.c` or `ftp_fopen_wrapper.c` despite the
  large size reduction, because neither file was edited by this patch
  and each file's own static functions remain referenced from within
  their own translation unit (via their wrapper struct's function-
  pointer initializers); `-Wunused-function` only fires for symbols
  unreferenced within their own file, not for symbols later discarded
  by the linker's whole-program reachability analysis.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `b543bfdd3033029e45ef4acf12eb06ab50a7bf938d059ad9c24d1a23054c8be2`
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
  -DMICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1
  -DMICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER=1
  -DMICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER=1"`,
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` deliberately omitted).

## Starting point

`reviews/122-codex-review-skip-standard-http-url-wrapper.md` accepted
Stage 121 (the HTTP URL-wrapper omission) for hardware validation.
`reviews/124-codex-review-stage-121-hardware.md` reported the real
hardware transcript (`reviews/123-stage-121-raw-serial.log`, 106
records): the focused HTTP skip marker appeared with the final page
still free (`brk=0x2007f000`, `remaining_to_stack_limit=4096`,
`sbrk_calls=43`), but before standard MINIT returned, the allocator
nevertheless acquired one more page (`brk=0x20080000`,
`remaining_to_stack_limit=0`, `sbrk_calls=44`). Source inspection in the
review confirmed exactly one operation remains between the (now
skipped) HTTP registration site and return from
`PHP_MINIT_FUNCTION(basic)`:
`php_register_url_stream_wrapper("ftp", &php_stream_ftp_wrapper)`.
Therefore the FTP registration is the operation that now crosses the
allocator's page boundary — Stage 117's own transcript showed no
additional `sbrk` at `ftp` only because `http` had already acquired
that page first. The review explicitly framed this as cumulative
URL-wrapper registry cost and page granularity, not evidence that
either wrapper intrinsically allocates its own private 4 KiB block.
Request startup again reached `"MP:ZA:IC:B"`, then failed the unchanged
4 KiB compiler arena exactly as before, with `"MP:IC:ARENA"` absent.

The review directed adding one off-by-default diagnostic that skips
only the FTP wrapper's register/unregister pair, the same way `http`'s
is already skipped, keeping the existing HTTP skip enabled and
unchanged so the experiment omits both network URL-wrapper
registrations while retaining `php`, `file`, and `data`, and explicitly
not changing any other wrapper, module, function table, allocator
setting, stack limit, or the compiler arena.

## Investigation and verification (per the review's required work)

- **Confirmed the exact target call sites.** Read the pristine
  (37-patch) `ext/standard/basic_functions.c`: the register call is
  `php_register_url_stream_wrapper("ftp", &php_stream_ftp_wrapper);`
  immediately before `PHP_MINIT_FUNCTION(basic)`'s `return SUCCESS;`,
  and the matching unregister call is
  `php_unregister_url_stream_wrapper("ftp");` immediately after the
  (already independently guarded) `http` unregister block in
  `PHP_MSHUTDOWN_FUNCTION(basic)`.
- **Lifecycle pair consistency.** Both sites are guarded by the
  identical macro name, `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`
  — confirmed via `grep -c`, which finds six occurrences total (the
  file-scope guard and its `#endif`, the MINIT site's
  `#ifdef`/`#else`/`#endif`, and the MSHUTDOWN site's
  `#ifdef`/`#else`/`#endif`) — so the pair cannot diverge by
  construction.
- **Confirmed the HTTP skip remains fully independent and unchanged.**
  The new `#ifdef MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER` blocks
  are inserted after the existing, separately-guarded `http` blocks in
  both `PHP_MINIT_FUNCTION(basic)` and `PHP_MSHUTDOWN_FUNCTION(basic)`
  — neither flag's presence or absence affects the other's code path.
- **Confirmed the diagnostics-off path is byte-for-byte unchanged.**
  Re-read the freshly re-applied source: both `#else` branches are the
  original register/unregister lines. The rebuilt diagnostics-off
  baseline reproduces the identical FLASH size every prior stage's
  baseline has shown (2,702,140 bytes).
- **Confirmed no other reduction was combined into this patch.** The
  diff (below) touches exactly one file and wraps exactly the two
  `"ftp"` call sites — the Stage 101 4 KiB compiler arena, Stage 109's
  compact markers, Stage 113's `user_streams` skip, Stage 121's `http`
  skip, and every other previously accepted diagnostic are unchanged.
- **Confirmed the FTP stream implementation remains fully compiled.**
  This patch does not remove `ext/standard/ftp_fopen_wrapper.c` or any
  other source file from the build; only the runtime registration call
  is skipped under the flag. The large FLASH reduction observed (see
  Result) is a `--gc-sections` linker-reachability consequence of both
  wrapper structs becoming unreferenced together, not a source-removal
  choice made by this patch.

## Chosen change

`patches/038-skip-standard-ftp-url-wrapper-diag.patch`, one file
(`ext/standard/basic_functions.c`): a file-scope
`MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`-guarded extern
declaration, plus matching `#ifdef`/`#else`/`#endif` wraps around
exactly the two `"ftp"` URL-wrapper call sites (one register in MINIT,
one unregister in MSHUTDOWN) — the identical lifecycle-pair pattern
`patches/037` already established for `http`. Both skip markers reuse
the existing `microphp_heap_report()` facility rather than introducing
another helper.

## Patch dependencies

Layered on top of `patches/019`-`037` (all kept active, unchanged).
Touches the same file as `patches/024`, `patches/028`, `patches/029`,
`patches/030`, `patches/031`, `patches/036`, and `patches/037`
(`ext/standard/basic_functions.c`), but disjoint regions of each —
confirmed by `patch --fuzz=0` applying all eight cleanly in sequence
with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Fifteen-flag candidate (Stage 121's fourteen flags + FTP-wrapper skip) |
|---|---|---|
| Patches applied | 38 | 38 |
| `MICROPHP_DIAG_CFLAGS` | unset | exactly the fifteen requested macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command); `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` confirmed absent from the entire build log |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `microphp_compact_marker`, `__StackLimit`) | yes | yes |
| Compact compiler markers present (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) | n/a (flags off) | yes, all seven, confirmed via `strings` |
| `"...skipped url_stream_wrapper http/ftp (diagnostic)"` strings present (four total: MINIT/MSHUTDOWN × http/ftp) | no | yes, all four, confirmed via `strings` |
| FLASH usage (text) | 2,702,140 bytes | 2,324,940 bytes |
| bss | 93,788 bytes | 93,472 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's fifteen-flag candidate rebuild shows
exactly the same two lines already documented in reviews/069 — the new
FTP-wrapper skip introduces zero new warnings, despite the large FLASH
reduction (explained above: `-Wunused-function` is a per-translation-
unit compile-time check, unaffected by later link-time dead-code
elimination).

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/124's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with the fifteen flags listed above and confirm the ELF size and
   UF2 hash reported here (or record any difference, consistent with
   this project's known build-reproducibility debt).
2. Establish a privileged serial reader for the board's serial device
   *before* rebooting it into the new firmware, so the earliest output
   is not lost.
3. Load the UF2 via `picotool` while the board is in BOOTSEL mode and
   reboot into application mode.
4. Capture serial for at least 180 seconds. Preserve the complete raw
   transcript under `reviews/`.
5. Confirm both focused skip markers
   (`"standard MINIT: skipped url_stream_wrapper http (diagnostic)"`
   and `"...ftp (diagnostic)"`) appear while the final 4 KiB page still
   remains free, and that standard MINIT and request startup continue.
6. The decisive evidence, per reviews/124's own acceptance criteria, is
   whether `"MP:IC:ARENA"` now appears — proving the unchanged 4 KiB
   compiler arena gets the retained page once both network URL-wrapper
   registrations are skipped.
7. If `"MP:IC:ARENA"` appears, follow the subsequent compact markers
   (`MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, and
   `MP:ZA:IC:A`) to determine the next boundary, if any, and record
   progress through request startup, script evaluation, and whether
   `MICROPHP_RUNTIME_OK` appears.
8. If `"MP:IC:ARENA"` is still absent, preserve the next exact failure
   before proposing another reduction, per reviews/124's own closing
   guidance.
9. Permanent feature-selection decisions should wait for successful
   runtime execution evidence, not this allocation measurement alone.
10. Do not combine the hardware-evidence commit with a source change.

## Scope limits observed

Per the review's explicit prohibitions: the FTP stream implementation
remains fully compiled; the `php`, `file`, and `data` URL wrappers, the
existing HTTP-wrapper skip, every other standard submodule, class
registration, and the Stage 101 4 KiB compiler arena are all unchanged;
no other reduction was combined into this patch. Stage 109's compact
markers, Stage 113's `user_streams` skip, and every other previously
accepted diagnostic remain fully active and unmodified. No hardware
flash was performed and no runtime success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript shows whether skipping both network URL wrappers' registration
satisfies the compiler arena (via `"MP:IC:ARENA"` and onward) or exposes
a further boundary, the following stage should respond to exactly that
evidence: continuing the same narrow, evidence-first localization
pattern through the next unmatched operation if it succeeds, or
identifying a different recovery target if the expected page was not
enough. If `MICROPHP_RUNTIME_OK` is reached, the appropriate next stage
is instead to convert the proven feature selection into permanent,
maintained build configuration and retire the temporary
`MICROPHP_DIAG_*` switches and phase-marker patches.
