# Stage 113 (reviews/112 next stage) — standard user_streams lifecycle omission diagnostic

Date: 2026-09-24

Status: `patches/036-skip-standard-user-streams-submodule-diag.patch`
(new, `php-src`) adds `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE`,
a new off-by-default diagnostic that skips `ext/standard`'s
`user_streams` submodule MINIT — its only lifecycle call — in
`PHP_MINIT_FUNCTION(basic)`, reporting the skip via the existing
`microphp_heap_report()` reporting infrastructure. No compiler-arena
size, other standard submodule, class registration, or URL wrapper was
touched. Both the diagnostics-off baseline and the combined
thirteen-flag candidate (Stage 109's quiet twelve flags plus this new
one) build cleanly with zero unresolved symbols; the compile log
confirms all thirteen diagnostic macros are actually present in the
candidate's compile commands and confirms
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` remains absent everywhere.
**Per reviews/112's explicit instruction, no hardware flash was
performed in this implementation stage** — the candidate UF2 has not
yet been observed on real hardware; that flash-and-capture cycle is the
next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `ext/standard/basic_functions.c`: the single call
  `BASIC_MINIT_SUBMODULE(user_streams)` inside `PHP_MINIT_FUNCTION(basic)`
  is now wrapped in
  `#ifdef MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE / #else / #endif`.
  Under the diagnostic, the call is skipped entirely and replaced by one
  `microphp_heap_report("standard MINIT: skipped user_streams
  (diagnostic)")` — the same skip-and-report shape already used for the
  standard-symbols, `file`-submodule, and `dir`-submodule diagnostics,
  reusing the existing `microphp_heap_report()` facility (via its own
  self-sufficient `extern` declaration, since this candidate continues
  to omit `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`) rather than
  adding another helper, per the review's explicit instruction. Under
  `#else`, the code is byte-for-byte the original
  `BASIC_MINIT_SUBMODULE(user_streams)` line.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full thirteen-flag "quiet" combination as the current
  proven/candidate invocation for hardware testing.
- All thirty-six patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to every prior stage's baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (the quiet thirteen-flag combination): FLASH text
  2,346,652 bytes / bss 93,516 bytes (dec 2,440,168, hex 0x253be8) —
  928 bytes of FLASH and 4 bytes of bss smaller than Stage 109's
  twelve-flag candidate (2,347,580 bytes), consistent with
  `--gc-sections` discarding `user_streams`' own generated code and
  per-request state now that nothing calls
  `PHP_MINIT(user_streams)`.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `1e54d382e54b98f874bf14e806e6d15b85418cb2ee2e909bc07a93e32800f865`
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
  -DMICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1"`,
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` deliberately omitted).

## Starting point

`reviews/110-codex-review-compact-init-compiler-markers.md` accepted
Stage 109 (compact `init_compiler()` breadcrumbs) for hardware
validation. `reviews/112-codex-review-stage-109-hardware.md` reported
the real hardware transcript (`reviews/111-stage-109-raw-serial.log`,
104 lines): the compact markers finally worked. The final complete
compact marker was `"MicroPHP: MP:ZA:IC:B"`, immediately followed by
`"malloc 4096 fai..."` — no `"MP:IC:ARENA"` marker appeared. Because
that marker is placed immediately after the complete
`CG(arena) = zend_arena_create(4 * 1024)` assignment, this is
conclusive proof the Stage 101 4 KiB compiler arena itself cannot be
allocated with the current persistent startup footprint — resolving the
ambiguity left by the two prior inconclusive runs, where the earlier
long `microphp_heap_report()` write itself was failing to complete.

The review explicitly directed not shrinking the arena further, and
instead selected a recovery target from two independent prior hardware
transcripts (`reviews/099`, `reviews/103`), both showing the identical
allocation change around standard's `user_streams` MINIT: break
`0x2007f000` with 4,096 bytes remaining before, break `0x20080000` with
0 bytes remaining after — proving `PHP_MINIT(user_streams)` consumes
exactly the final 4 KiB heap page the compiler arena now needs. The
review's own source inspection confirmed `PHP_MINIT_FUNCTION(user_streams)`
registers the userspace stream-wrapper resource destructor and
`register_userspace_symbols()`, has no matching MSHUTDOWN/RINIT/RSHUTDOWN
submodule call, that the active curated function table exposes only
`count`/`strtoupper`, and that user-defined stream wrappers are outside
the current minimum embedded PHP execution target. It directed adding
one off-by-default diagnostic to skip only this one submodule's MINIT,
explicitly not combined with shrinking the compiler arena or any other
memory reduction in the same patch.

## Investigation and verification (per the review's required work)

- **Confirmed `user_streams` has exactly one lifecycle call site.**
  `grep -n 'SUBMODULE(user_streams)'` against the pristine (35-patch)
  `ext/standard/basic_functions.c` finds only
  `BASIC_MINIT_SUBMODULE(user_streams)` — no
  `BASIC_MSHUTDOWN_SUBMODULE`/`BASIC_RINIT_SUBMODULE`/`BASIC_RSHUTDOWN_SUBMODULE`
  counterpart exists anywhere in the file, confirming the review's own
  claim and meaning this diagnostic needs no lifecycle-pair
  consistency guard (unlike `file`'s MINIT/MSHUTDOWN pair or `dir`'s
  MINIT/RINIT pair in earlier stages).
- **Confirmed what `PHP_MINIT_FUNCTION(user_streams)` does.** Read its
  body in `main/streams/userspace.c`: it calls
  `zend_register_list_destructors_ex(stream_wrapper_dtor, NULL, "stream
  factory", 0)` (registering a resource destructor) and
  `register_userspace_symbols(module_number)` (registering PHP-visible
  constants), returning `FAILURE` only if the resource-destructor
  registration itself fails.
- **Confirmed which PHP-visible functions this submodule's registration
  enables, and that none are exposed by the curated table (review item
  6 — explicit documentation requirement).** Grepped for
  `PHP_FUNCTION(stream_wrapper_register)`,
  `PHP_FUNCTION(stream_wrapper_unregister)`, and
  `PHP_FUNCTION(stream_wrapper_restore)`: all three are defined in
  `main/streams/userspace.c` (not `ext/standard/*.c`), and are listed in
  `ext/standard/basic_functions_arginfo.h`'s generated `ext_functions[]`
  table under four PHP-visible names (`stream_wrapper_register`, its
  alias `stream_register_wrapper`, `stream_wrapper_unregister`, and
  `stream_wrapper_restore`). None of these four names appear in
  `microphp_diag_curated_standard_functions[]` (`patches/024`'s curated
  table, which lists only `count` and `strtoupper`) — confirming no
  PHP-visible API in this candidate can reach the userspace
  stream-wrapper machinery this submodule would have registered.
- **Confirmed `main/streams/userspace.c` remains compiled (review item
  1).** This patch does not remove any source file from the build; only
  the runtime call to `PHP_MINIT(user_streams)` is skipped under the
  flag.
- **Confirmed no other reduction was combined into this patch (review
  item 4).** The diff (below) touches exactly one file, one function,
  and adds exactly one `#ifdef`/`#else`/`#endif` around one existing
  statement — the Stage 101 4 KiB compiler arena, Stage 109's compact
  markers, and every other previously accepted diagnostic are
  unchanged.
- **Confirmed unrelated lifecycle calls remain present.** Counting only
  actual `BASIC_MINIT_SUBMODULE(...)` call-site lines (excluding this
  patch's own explanatory comment) gives 20 call sites both before and
  after this patch — no submodule call was added, removed, or
  duplicated; only `user_streams`' one existing call site gained a
  diagnostic bypass.
- **Confirmed the diagnostics-off path is unchanged.** Re-read the
  freshly re-applied source: the `#else` branch is the original
  `BASIC_MINIT_SUBMODULE(user_streams)` line, textually unchanged. The
  rebuilt diagnostics-off baseline reproduces the identical FLASH size
  every prior stage's baseline has shown (2,702,140 bytes).

## Chosen change

`patches/036-skip-standard-user-streams-submodule-diag.patch`, one file
(`ext/standard/basic_functions.c`): the single
`BASIC_MINIT_SUBMODULE(user_streams)` call site gains an
`#ifdef MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE` branch that
skips it and reports the skip via `microphp_heap_report()`; the `#else`
branch reproduces the original code exactly. Per the review's explicit
instruction ("reuse the existing allocation-free diagnostic reporting
infrastructure; avoid adding another helper"), no new helper function
was introduced — this stage reuses `microphp_heap_report()`, matching
the exact pattern already established for `patches/029`/`030`/`031`.

## Patch dependencies

Layered on top of `patches/019`-`035` (all kept active, unchanged).
Touches the same file as `patches/024`, `patches/028`, `patches/029`,
and `patches/030` (`ext/standard/basic_functions.c`), but a disjoint
region of each — confirmed by `patch --fuzz=0` applying all five
cleanly in sequence with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Quiet thirteen-flag candidate (Stage 109's twelve flags + user_streams skip) |
|---|---|---|
| Patches applied | 36 | 36 |
| `MICROPHP_DIAG_CFLAGS` | unset | exactly the thirteen requested macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command); `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` confirmed absent from the entire build log |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `microphp_compact_marker`, `__StackLimit`) | yes | yes |
| `"standard MINIT: skipped user_streams (diagnostic)"` string present in linked ELF | no | yes (confirmed via `strings`) |
| FLASH usage (text) | 2,702,140 bytes | 2,346,652 bytes |
| bss | 93,788 bytes | 93,516 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's thirteen-flag candidate rebuild shows
exactly the same two lines already documented in reviews/069 — the new
`user_streams` skip introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/112's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with the quiet thirteen-flag combination and confirm the ELF size
   and UF2 hash reported here (or record any difference, consistent
   with this project's known build-reproducibility debt).
2. Establish a privileged serial reader for the board's serial device
   *before* rebooting it into the new firmware, so the earliest output
   is not lost.
3. Load the UF2 via `picotool` while the board is in BOOTSEL mode and
   reboot into application mode.
4. Capture serial for at least 180 seconds. Preserve the complete raw
   transcript under `reviews/`.
5. Confirm `"standard MINIT: skipped user_streams (diagnostic)"`
   appears in place of `user_streams`' prior single-page allocation,
   and that the earlier standard-MINIT steps and module MINITs still
   proceed as in prior runs (with the standard-MINIT detail telemetry
   itself still absent from this quiet candidate).
6. Confirm module startup then completes and reaches
   `"MicroPHP: MP:ZA:IC:B"` again.
7. The decisive evidence is the *last complete compact marker* reached
   after this recovery:
   - `"MP:IC:ARENA"` proves the recovered page satisfies the 4 KiB
     compiler arena.
   - Later compact markers (`MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
     `MP:IC:EXIT`) identify any subsequent `init_compiler()` boundary.
   - `MP:IC:EXIT` and `MP:ZA:IC:A` together prove `init_compiler()`
     completes; continue through the existing `zend_activate()` markers
     (`init_executor()` onward) and request-startup markers to the next
     unmatched operation.
8. If the arena still fails, do not shrink it further; investigate why
   the expected 4 KiB was not recovered, per reviews/112's own
   instruction.
9. If `MICROPHP_RUNTIME_OK` appears, preserve the full successful run
   and stop adding reduction diagnostics.
10. Do not combine the hardware-evidence commit with a source change.

## Scope limits observed

Per the review's explicit prohibitions: `main/streams/userspace.c`
remains fully compiled; generic streams, built-in URL wrappers, stream
contexts, standard/user filters, and every other standard submodule are
unchanged; the Stage 101 4 KiB compiler arena is not shrunk further; no
other memory reduction was combined into this patch; no new helper
function was added (the existing `microphp_heap_report()` facility was
reused). Stage 109's compact markers and every other previously
accepted diagnostic remain fully active and unmodified. No hardware
flash was performed and no runtime success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript shows whether recovering `user_streams`' 4 KiB satisfies the
compiler arena (via `MP:IC:ARENA` and onward) or exposes a further
boundary (either inside `init_compiler()`'s remaining operations, or a
different total-memory shortfall the review flagged as possible even
with a page nominally freed), the following stage should respond to
exactly that evidence: continuing the same narrow, evidence-first
localization pattern through the next unmatched operation if it
succeeds, or identifying a different recovery target if the expected
4 KiB was not enough. If `MICROPHP_RUNTIME_OK` is reached, the
appropriate next stage is instead to convert the proven feature
selection into permanent, maintained build configuration and retire the
temporary `MICROPHP_DIAG_*` switches and phase-marker patches.
