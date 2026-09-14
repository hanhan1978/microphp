# Stage 097 (reviews/096 next stage) — fine-grained zend_activate heap telemetry

Date: 2026-09-15

Status: `patches/033-zend-activate-heap-reports.patch` (new, `php-src`)
adds `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS`, a new off-by-default
diagnostic that instruments `zend_activate()` in `Zend/zend.c` with
before/after `microphp_heap_report()` checkpoints around every
operation reviews/096 required — no activation operation is skipped,
made conditional, or reordered. Both the diagnostics-off baseline and
the combined eleven-flag candidate (the ten previously accepted
diagnostics plus zend_activate telemetry) build cleanly with zero
unresolved symbols; the compile log confirms all eleven diagnostic
macros are actually present in the candidate's compile commands. **Per
reviews/096's explicit instruction, no hardware flash was performed in
this implementation stage** — the candidate UF2 has not yet been
observed on real hardware; that flash-and-capture cycle is the next
action for whoever has physical hardware access, after an independent
rebuild review.

## Result

- `Zend/zend.c`:
  - A new file-scope block, guarded by
    `#ifdef MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS`, is inserted
    immediately before `zend_activate()`. It declares
    `extern void microphp_heap_report(const char *phase);` — this is
    the first diagnostic patch to touch `Zend/zend.c`, so no earlier
    declaration exists anywhere in this translation unit to reuse (the
    existing declarations in `main/main.c` and
    `ext/standard/basic_functions.c` are in separate translation
    units).
  - `zend_activate()` itself gained explicit `#ifdef`-guarded
    before/after `microphp_heap_report()` calls around all seven of
    reviews/096's required phases:
    1. `gc_reset()`
    2. `init_compiler()`
    3. `init_executor()`
    4. `startup_scanner()`
    5. the conditional `CG(map_ptr_last)` clearing block — the
       diagnostic independently re-evaluates `CG(map_ptr_last)` into a
       diagnostic-only local `bool` inside a wrapping scope block, and
       reports `"(branch: taken)"` or `"(branch: skipped)"`
       accordingly, with the "after" report emitted only when the
       branch was actually taken. The original
       `if (CG(map_ptr_last)) { memset(...); }` statement itself is
       completely untouched — textually identical in both
       configurations, with no `else` clause or other restructuring
       added to it.
    6. `zend_reset_internal_run_time_cache()`
    7. `zend_observer_activate()`
  - Also added: an `"entry"` marker as the function's first statement
    and a `"success exit"` marker as its last statement (this function
    has no error/bailout path of its own to mirror `php_request_startup()`'s
    `zend_catch`).
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full eleven-flag combination as the current proven/candidate
  invocation.
- All thirty-three patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 93's own baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (all eleven diagnostics on): FLASH text 2,348,996 bytes /
  bss 93,520 bytes (dec 2,442,516, hex 0x254514) — 888 bytes larger
  than Stage 93's ten-flag candidate, entirely from the new telemetry
  code (bss is unchanged, confirming this diagnostic adds no new static
  state beyond the one diagnostic-only stack-local `bool`).
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `fa3dc697cca27d803534fcc0000c56d6b1376dd12db441990451c0376ac77df6`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1
  -DMICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1
  -DMICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1
  -DMICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1"`).

## Starting point

`reviews/094-codex-review-request-startup-telemetry.md` accepted Stage
93 (request-startup heap telemetry) for hardware validation, and also
reported that USB-capable `picotool` v2.3.1 is now installed on the
build host, though a forced reboot of an already-SRAM-exhausted running
firmware did not succeed — a physical BOOTSEL cycle was still needed
for that load. `reviews/096-codex-review-stage-093-hardware.md` reported
the real hardware transcript (`reviews/095-stage-093-raw-serial.log`,
141 lines): `picotool` successfully loaded the Stage 93 UF2 while the
board was in BOOTSEL mode and rebooted it into application mode. All
configured module MINITs completed as in Stage 89, `"request RINIT:
entry"` appeared, and `zend_interned_strings_activate()` and
`php_output_activate()` both completed with **zero heap-page growth**.
The final complete phase marker was `"request RINIT: before
zend_activate"`; no matching after marker, catch marker, allocator
diagnostic, or runtime marker followed during the 60-second capture.

The review's interpretation: the request-startup telemetry worked and
narrowed the boundary from all of `php_request_startup()` down to
`zend_activate()` specifically. It noted `zend_activate()` is itself a
compound phase — `gc_reset()`, `init_compiler()`, `init_executor()`,
`startup_scanner()`, an optional map-pointer clearing block,
`zend_reset_internal_run_time_cache()`, and `zend_observer_activate()`
— and that skipping `zend_activate()` entirely is not viable because
compiler and executor request state are required to evaluate the
embedded PHP script. It directed adding matching telemetry-only
instrumentation (explicitly: "Do not skip, reorder, or alter any
activation operation") around all seven internal operations plus
entry/success markers, as a build-only implementation stage.

## Investigation and verification (per the review's required work)

- **Full read of `zend_activate()`.** Confirmed the function's exact
  structure in `Zend/zend.c`: an optional `ZTS`-only
  `virtual_cwd_activate()` call (this target is NTS, so this branch
  never compiles), then, unconditionally, `gc_reset()`,
  `init_compiler()`, `init_executor()`, `startup_scanner()`, a
  conditional `if (CG(map_ptr_last)) { memset(...); }` block,
  `zend_reset_internal_run_time_cache()`, and
  `zend_observer_activate()` — a `void`-returning function with no
  error path.
- **Telemetry-only verification (review's explicit requirement).**
  Generated the zero-context diff between the pristine (33-patch,
  before this change) `Zend/zend.c` and the edited version: it contains
  **zero removed lines** — every changed hunk is a pure addition of
  `#ifdef`-guarded `microphp_heap_report()` calls (and, for the
  map-pointer block, one diagnostic-only wrapping scope and local
  variable) interleaved between the original, unchanged statements.
  This directly confirms no `zend_activate()` operation was removed,
  made conditional, or reordered.
- **Map-pointer branch identification without restructuring the
  original `if`.** Rather than adding an `else` clause to
  `if (CG(map_ptr_last)) { ... }` (which would change that statement's
  own syntactic structure), the diagnostic independently re-evaluates
  `CG(map_ptr_last)` into its own local `bool` before the original `if`
  runs, and uses that captured value afterward to decide whether to
  print the matching "after" report. The original `if` statement's
  condition, body, and absence of an `else` are all byte-for-byte
  unchanged from the pristine source.
- **Declaration placement.** `zend_activate()` is the first function in
  `Zend/zend.c` that any `MICROPHP_DIAG_*` diagnostic touches, so a
  fresh, self-sufficient `extern` declaration was required in this
  translation unit; it cannot reuse the declarations already present in
  `main/main.c` or `ext/standard/basic_functions.c`, which are separate
  compilation units.

## Chosen change

`patches/033-zend-activate-heap-reports.patch`, one file
(`Zend/zend.c`): a file-scope extern declaration guarded by the new
flag, plus matching `#ifdef`-guarded before/after
`microphp_heap_report()` calls bracketing all seven required operations
and two lifecycle markers (entry, success exit) inside
`zend_activate()`. No line of the original function body was removed,
reordered, or made conditional on the new flag — only new diagnostic
statements (and, for the map-pointer block, a diagnostic-only wrapping
scope) were interleaved.

## Patch dependencies

Layered on top of `patches/019`-`032` (all kept active, unchanged).
This is the first patch in the series to touch `Zend/zend.c` for
diagnostic purposes (`patches/016-disable-fibers.patch` also touches
this file, for an unrelated, permanent change) — confirmed by
`patch --fuzz=0` applying both cleanly in sequence with no fuzz or
offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (ten prior switches + zend_activate telemetry) |
|---|---|---|
| Patches applied | 33 | 33 |
| `MICROPHP_DIAG_CFLAGS` | unset | all eleven macros (confirmed present in `Zend/zend.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,348,996 bytes |
| bss | 93,788 bytes | 93,520 bytes (unchanged vs. Stage 93's candidate — no new static state) |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's eleven-flag candidate rebuild shows
exactly the same two lines already documented in reviews/069 — the new
`zend_activate()` telemetry introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/096's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with all eleven flags and confirm the ELF size and UF2 hash reported
   here (or record any difference, consistent with this project's known
   build-reproducibility debt).
2. Load the UF2 via `picotool` while the board is in BOOTSEL mode (per
   reviews/094/096, USB-capable `picotool` v2.3.1 is confirmed to work
   for this path; a forced reboot from a running, SRAM-exhausted
   firmware is not yet confirmed and may still require a physical
   BOOTSEL cycle).
3. Capture serial from the earliest available boot output through
   `Out of mem`/`Out of memory`, or `MICROPHP_RUNTIME_OK`. Preserve the
   complete raw transcript in the repository.
4. Confirm `"request RINIT: before zend_activate"` is immediately
   followed by `"zend_activate: entry"`, then record every subsequent
   `"zend_activate: before/after <operation>"` marker (in order:
   `gc_reset`, `init_compiler`, `init_executor`, `startup_scanner`, the
   map-pointer clearing block with its branch label,
   `zend_reset_internal_run_time_cache`, `zend_observer_activate`) with
   its before/after heap reading and delta, through to either
   `"zend_activate: success exit"` or the next allocation failure.
5. Identify the exact `"zend_activate: before <operation>"` marker with
   no matching after marker — that is the operation requesting the
   failing allocation.
6. If `"zend_activate: success exit"` is reached, confirm
   `"request RINIT: after zend_activate"` also appears (from
   `patches/032`'s existing request-startup telemetry) and record
   progress through `sapi_activate()` and the remaining request-startup
   phases.
7. Do not propose a specific `zend_activate()` reduction until this
   transcript is captured — per reviews/096's own instruction, this
   stage's role is measurement only.

## Scope limits observed

Per the review's explicit prohibitions: no `zend_activate()` operation
was skipped, made conditional, or reordered — confirmed by the
zero-removed-line diff. `json`, `random`, `pcre`, `hash`, `SPL`, the
minimal-uri diagnostic, all three standard-submodule-lifecycle
diagnostics, and the request-startup telemetry from `patches/032` all
remain fully active and unmodified. No hardware flash was performed and
no runtime success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript identifies the exact `zend_activate()` operation responsible
for the next allocation failure (or confirms `zend_activate()` and the
rest of request startup complete and the embedded script runs), the
following stage should propose and implement the smallest targeted
change to that one operation, without combining it with any other
reduction in the same implementation stage, per this project's
established evidence-first localization discipline. If
`MICROPHP_RUNTIME_OK` is reached, the appropriate next stage is instead
to convert the proven feature selection into permanent, maintained
build configuration and retire the temporary `MICROPHP_DIAG_*` switches
and phase-marker patches.
