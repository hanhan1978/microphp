# Stage 121 (reviews/120 next stage) — standard HTTP URL-wrapper omission diagnostic

Date: 2026-09-24

Status: `patches/037-skip-standard-http-url-wrapper-diag.patch` (new,
`php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`, a new
off-by-default diagnostic that skips `ext/standard`'s `"http"` URL
stream-wrapper register/unregister pair — the exact operation the
Stage 117 hardware transcript identified as the one that acquires the
final 4 KiB heap page — while leaving the HTTP stream implementation
itself fully compiled. No other URL wrapper, standard submodule, class
registration, or the Stage 101 4 KiB compiler arena was touched. Both
the diagnostics-off baseline and the combined fourteen-flag candidate
(Stage 113's thirteen flags plus this new one, again omitting
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) build cleanly with zero
unresolved symbols; the compile log confirms all fourteen diagnostic
macros are actually present in the candidate's compile commands and
confirms `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` is absent
everywhere. **Per reviews/120's explicit instruction, no hardware flash
was performed in this implementation stage** — the candidate UF2 has
not yet been observed on real hardware; that flash-and-capture cycle is
the next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `ext/standard/basic_functions.c`:
  - A new file-scope block, guarded by
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`, is inserted
    immediately before `PHP_MINIT_FUNCTION(basic)` (alongside, but
    independent of, the existing file-scope blocks from `patches/030`
    and `patches/031`). It declares
    `extern void microphp_heap_report(const char *phase);` once, so the
    declaration is visible to both `PHP_MINIT_FUNCTION(basic)` and
    `PHP_MSHUTDOWN_FUNCTION(basic)` later in the file, regardless of
    whether `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` is also active
    (this candidate omits it, per reviews/120's own instruction).
  - In `PHP_MINIT_FUNCTION(basic)`, the single
    `php_register_url_stream_wrapper("http", &php_stream_http_wrapper)`
    call is wrapped in
    `#ifdef MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER / #else / #endif`.
    Under the diagnostic, the call is skipped entirely and replaced by
    one `microphp_heap_report("standard MINIT: skipped
    url_stream_wrapper http (diagnostic)")` marker. Under `#else`, the
    code — including the pre-existing, separately-guarded
    `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` before/after reports
    around it — is byte-for-byte unchanged from `patches/028`. The
    surrounding `"before"/"after url_stream_wrapper data"` and
    `"before url_stream_wrapper ftp"` reports were left completely
    untouched by this edit.
  - In `PHP_MSHUTDOWN_FUNCTION(basic)`, the matching
    `php_unregister_url_stream_wrapper("http")` call is wrapped the
    same way; under the diagnostic it is skipped and replaced by one
    `microphp_heap_report("standard MSHUTDOWN: skipped
    url_stream_wrapper http (diagnostic)")` marker; under `#else` it is
    byte-for-byte the original line. The `php` and `ftp` unregister
    calls immediately before and after it are untouched.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full fourteen-flag combination (Stage 113's thirteen flags plus
  this new one, `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` again
  omitted) as the current proven/candidate invocation for hardware
  testing.
- All thirty-seven patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to every prior stage's baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (Stage 113's thirteen flags plus this new one): FLASH text
  2,346,708 bytes / bss 93,516 bytes (dec 2,440,224, hex 0x253c20) — 56
  bytes larger than Stage 113's own thirteen-flag candidate (2,346,652
  bytes). The HTTP stream implementation itself remains fully compiled
  and linked (nothing calls `--gc-sections` to discard it, since
  `main/streams/streams.c` and other code may still reference
  `php_stream_http_wrapper` generically); the small increase is
  entirely from the two new skip-marker call sites and their string
  literals.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `7753c2542c0b2c450df34d45855f87bef6d74683f60272590178bf79828f0942`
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
  -DMICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER=1"`,
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` deliberately omitted).

## Starting point

`reviews/118-codex-review-fourteen-flag-url-wrapper-telemetry.md`
accepted Stage 117 (the build-only, no-source-change fourteen-flag
telemetry candidate) for hardware validation.
`reviews/120-codex-review-stage-117-hardware.md` reported the real
hardware transcript (`reviews/119-stage-117-raw-serial.log`, 150 lines):
the `php`, `file`, and `data` URL-wrapper registrations all left
`brk=0x2007f000`, `remaining_to_stack_limit=4096`, and `sbrk_calls=43`
unchanged. The `"http"` registration was the exact boundary:

```text
before: brk=2007F000 used=417708 remaining_to_stack_limit=4096 sbrk_calls=43
after:  brk=20080000 used=421804 remaining_to_stack_limit=0    sbrk_calls=44
```

The later `ftp` registration made no further change. Request startup
still reached `"MP:ZA:IC:B"`, then failed the unchanged 4 KiB
compiler-arena allocation exactly as before, with `"MP:IC:ARENA"`
absent — as expected for an observation-only run. The review directed
adding one off-by-default diagnostic to skip only the HTTP wrapper's
register/unregister pair, leaving the HTTP stream implementation itself
compiled (testing only registration cost, not source removal), keeping
the Stage 101 4 KiB compiler arena unchanged, and not combining any
other reduction in the same patch. The candidate build was directed to
drop `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` again, since its
detailed telemetry (re-enabled once, for Stage 117's investigation) had
completed its purpose.

## Investigation and verification (per the review's required work)

- **Confirmed the exact target call sites.** Read the pristine
  (36-patch) `ext/standard/basic_functions.c`: the register call is
  `php_register_url_stream_wrapper("http", &php_stream_http_wrapper);`
  inside `PHP_MINIT_FUNCTION(basic)`, and the matching unregister call
  is `php_unregister_url_stream_wrapper("http");` inside
  `PHP_MSHUTDOWN_FUNCTION(basic)`, sandwiched between the `"php"` and
  `"ftp"` unregister calls.
- **Lifecycle pair consistency.** Both sites are guarded by the
  identical macro name, `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`
  — confirmed via `grep -c`, which finds six occurrences total (the
  file-scope guard and its `#endif`, the MINIT site's
  `#ifdef`/`#else`/`#endif`, and the MSHUTDOWN site's
  `#ifdef`/`#else`/`#endif`) — so the pair cannot diverge by
  construction.
- **Confirmed the diagnostics-off path is byte-for-byte unchanged.**
  Re-read the freshly re-applied source: both `#else` branches are the
  original register/unregister lines (with the register call's own
  pre-existing `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`-guarded
  before/after reports also preserved exactly). The rebuilt
  diagnostics-off baseline reproduces the identical FLASH size every
  prior stage's baseline has shown (2,702,140 bytes).
- **Confirmed no other reduction was combined into this patch.** The
  diff (below) touches exactly one file, adds one file-scope block, and
  wraps exactly the two `"http"` call sites — the Stage 101 4 KiB
  compiler arena, Stage 109's compact markers, and every other
  previously accepted diagnostic are unchanged.
- **Confirmed the HTTP stream implementation remains fully compiled.**
  This patch does not remove `ext/standard/http_fopen_wrapper.c` or any
  other source file from the build; only the runtime registration call
  is skipped under the flag.

## Chosen change

`patches/037-skip-standard-http-url-wrapper-diag.patch`, one file
(`ext/standard/basic_functions.c`): a file-scope
`MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`-guarded extern
declaration, plus matching `#ifdef`/`#else`/`#endif` wraps around
exactly the two `"http"` URL-wrapper call sites (one register in MINIT,
one unregister in MSHUTDOWN) — the same lifecycle-pair pattern already
established for `file` (`patches/030`, paired with MSHUTDOWN) and `dir`
(`patches/031`, paired with RINIT). Both skip markers reuse the
existing `microphp_heap_report()` facility rather than introducing
another helper, per the review's own preference (matching
`patches/029`/`030`/`031`/`036`'s convention).

## Patch dependencies

Layered on top of `patches/019`-`036` (all kept active, unchanged).
Touches the same file as `patches/024`, `patches/028`, `patches/029`,
`patches/030`, `patches/031`, and `patches/036`
(`ext/standard/basic_functions.c`), but disjoint regions of each —
confirmed by `patch --fuzz=0` applying all seven cleanly in sequence
with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Fourteen-flag candidate (Stage 113's thirteen flags + HTTP-wrapper skip) |
|---|---|---|
| Patches applied | 37 | 37 |
| `MICROPHP_DIAG_CFLAGS` | unset | exactly the fourteen requested macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command); `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` confirmed absent from the entire build log |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `microphp_compact_marker`, `__StackLimit`) | yes | yes |
| Compact compiler markers present (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) | n/a (flags off) | yes, all seven, confirmed via `strings` |
| `"standard MINIT/MSHUTDOWN: skipped url_stream_wrapper http (diagnostic)"` strings present | no | yes, both, confirmed via `strings` |
| FLASH usage (text) | 2,702,140 bytes | 2,346,708 bytes |
| bss | 93,788 bytes | 93,516 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's fourteen-flag candidate rebuild shows
exactly the same two lines already documented in reviews/069 — the new
HTTP-wrapper skip introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/120's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with the fourteen flags listed above and confirm the ELF size and
   UF2 hash reported here (or record any difference, consistent with
   this project's known build-reproducibility debt).
2. Establish a privileged serial reader for the board's serial device
   *before* rebooting it into the new firmware, so the earliest output
   is not lost.
3. Load the UF2 via `picotool` while the board is in BOOTSEL mode and
   reboot into application mode.
4. Capture serial for at least 180 seconds. Preserve the complete raw
   transcript under `reviews/`.
5. Confirm `"standard MINIT: skipped url_stream_wrapper http
   (diagnostic)"` appears while 4,096 bytes still remain (i.e., before
   the page that was previously consumed at this point), and that
   standard MINIT and request startup continue.
6. The decisive evidence, per reviews/120's own acceptance criteria, is
   whether `"MP:IC:ARENA"` now appears — proving the unchanged 4 KiB
   compiler arena can be allocated once the HTTP wrapper's registration
   cost is removed.
7. If `"MP:IC:ARENA"` appears, follow the subsequent compact markers
   (`MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, and
   `MP:ZA:IC:A`) to determine the next boundary, if any, and record
   progress through request startup, script evaluation, and whether
   `MICROPHP_RUNTIME_OK` appears.
8. If `"MP:IC:ARENA"` is still absent, capture the final heap report and
   allocation failure exactly as emitted, per reviews/120's own
   fallback guidance, before proposing another reduction.
9. Any decision to make the HTTP-wrapper omission permanent should
   still follow successful execution evidence rather than this
   allocation measurement alone, per reviews/120's own closing note.
10. Do not combine the hardware-evidence commit with a source change.

## Scope limits observed

Per the review's explicit prohibitions: the HTTP stream implementation
remains fully compiled; the `php` and `ftp` URL wrappers, every other
standard submodule, class registration, and the Stage 101 4 KiB
compiler arena are all unchanged; no other reduction was combined into
this patch. Stage 109's compact markers, Stage 113's `user_streams`
skip, and every other previously accepted diagnostic remain fully
active and unmodified. No hardware flash was performed and no runtime
success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript shows whether skipping the HTTP URL-wrapper's registration
satisfies the compiler arena (via `"MP:IC:ARENA"` and onward) or exposes
a further boundary, the following stage should respond to exactly that
evidence: continuing the same narrow, evidence-first localization
pattern through the next unmatched operation if it succeeds, or
identifying a different recovery target if the expected page was not
enough. If `MICROPHP_RUNTIME_OK` is reached, the appropriate next stage
is instead to convert the proven feature selection into permanent,
maintained build configuration and retire the temporary
`MICROPHP_DIAG_*` switches and phase-marker patches.
