# Stage 093 (reviews/092 next stage) — fine-grained request-startup heap telemetry

Date: 2026-09-13

Status: `patches/032-request-startup-heap-reports.patch` (new,
`php-src`) adds `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`, a new
off-by-default diagnostic that instruments `php_request_startup()` in
`main/main.c` with before/after `microphp_heap_report()` checkpoints
around every allocation-relevant phase reviews/092 required — no
request-startup operation is skipped, bypassed, or reordered. Both the
diagnostics-off baseline and the combined ten-flag candidate (the nine
previously accepted diagnostics plus request-startup telemetry) build
cleanly with zero unresolved symbols; the compile log confirms all ten
diagnostic macros are actually present in the candidate's compile
commands. **Per reviews/092's explicit instruction, no hardware flash
was performed in this implementation stage** — the candidate UF2 has
not yet been observed on real hardware; that flash-and-capture cycle is
the next action for whoever has physical hardware access, after an
independent rebuild review.

## Result

- `main/main.c`:
  - A new file-scope block, guarded by
    `#ifdef MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`, is inserted
    immediately before `php_request_startup()`. It declares
    `extern void microphp_heap_report(const char *phase);` — a second,
    self-sufficient declaration distinct from the existing one near
    `php_register_extensions()` (from `patches/020`/`patches/024`),
    since that one is declared later in the file than
    `php_request_startup()` and would not be visible to it.
  - `php_request_startup()` itself gained explicit `#ifdef`-guarded
    before/after `microphp_heap_report()` calls around every one of
    reviews/092's eight required phases:
    1. `zend_interned_strings_activate()`
    2. `php_output_activate()`
    3. `zend_activate()`
    4. `sapi_activate()`
    5. timeout setup — the report text itself identifies which of the
       two branches ran (`"(branch: max_input_time)"` vs `"(branch:
       timeout_seconds)"`), satisfying the review's explicit "clearly
       identifying which branch ran" requirement.
    6. response-header init and output-buffering init, as two separate
       named phases bracketing their respective existing `if`/`if-else`
       blocks from the outside — no branch inside either block was
       added, removed, or restructured.
    7. `php_hash_environment()`
    8. `zend_activate_modules()`
  - Also added: an `"entry"` marker as the function's first statement,
    a `"success exit"` marker as the last statement inside the
    `zend_try` block (reached only if the block runs to completion
    without a bailout), and a `"zend_catch (failure)"` marker inside
    the `zend_catch` block.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full ten-flag combination as the current proven/candidate
  invocation.
- All thirty-two patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 89's own baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards.
- Candidate (all ten diagnostics on): FLASH text 2,348,108 bytes / bss
  93,520 bytes (dec 2,441,628, hex 0x25419c) — 1,208 bytes larger than
  Stage 89's nine-flag candidate, entirely from the new telemetry code
  (bss is unchanged, confirming this diagnostic adds no new static
  state, only code and string literals).
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `bb998c1155087305e83014277a49252fe3c86b8a06f4a5a6f590aaecc9077cfb`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1
  -DMICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1
  -DMICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1"`).

## Starting point

`reviews/090-codex-review-standard-dir-submodule-skip.md` accepted
Stage 89 (directory-submodule lifecycle omission) for hardware
validation. `reviews/092-codex-review-stage-089-hardware.md` reported
the real hardware transcript (`reviews/091-stage-089-raw-serial.log`,
136 lines) — a milestone result: the directory-submodule omission
retained exactly the predicted 4,096 bytes of headroom, `array`,
`assert`, `url_scanner_ex`, and `exec` completed without heap growth,
`user_streams` (the previous unmatched marker) completed after
consuming one 4 KiB heap page, all five remaining URL-wrapper
registrations completed with zero reported headroom and no additional
heap page, and the `standard` module completed. `zend_startup_modules`,
`zend_finalize_system_id`/`module_initialized`, `zend_post_startup`,
and embed MINIT all completed — **the first hardware evidence that the
complete configured module-startup path succeeds**. The transcript's
final line was `"embed_init: RINIT (php_request_startup)..."` with no
request-startup completion, PHP output, allocator diagnostic, or
runtime marker during the 60-second capture.

The review's interpretation: the module-startup investigation is
complete; the new boundary is somewhere inside `php_request_startup()`
with zero reported heap headroom at entry. The function begins with
`zend_interned_strings_activate()`, then initializes output, the
executor, SAPI request state, environment variables, and module RINIT
hooks — removing another feature before localizing this path would be
speculative. It also noted the 116-byte increase in reported `used`
values compared with Stage 85 follows the 116-byte reduction in ELF
BSS (the heap starts earlier while the same page-aligned break is
reached), so the relevant page headroom and allocation sequence remain
consistent. It directed adding fine-grained, telemetry-only
instrumentation (explicitly: "Do not skip or reorder any
request-startup operation") around eight named phases plus
entry/success/failure markers, as a build-only implementation stage.

## Investigation and verification (per the review's required work)

- **Full read of `php_request_startup()`.** Confirmed the function's
  exact structure in `main/main.c`: an unconditional
  `zend_interned_strings_activate()` call, followed by platform-specific
  guards (`HAVE_DTRACE`, `PHP_WIN32`, `PHP_SIGCHILD`), then a
  `zend_try`/`zend_catch`/`zend_end_try()` block containing
  `php_output_activate()`, global-variable initialization,
  `zend_activate()`, `sapi_activate()`, an optional `ZEND_SIGNALS`
  guard, a two-branch `zend_set_timeout()` call keyed on
  `PG(max_input_time) == -1`, an `open_basedir` check, an
  `expose_php`-gated response header, a three-way output-buffering
  setup (`output_handler` / `output_buffering` / `implicit_flush`),
  `php_hash_environment()`, and `zend_activate_modules()` followed by
  `PG(modules_activated)=1`; `zend_catch` sets `retval = FAILURE`.
- **Telemetry-only verification (review's explicit requirement).**
  Generated the zero-context diff between the pristine (32-patch)
  `main.c` and the edited version: it contains **zero removed lines** —
  every changed hunk is a pure addition of `#ifdef`-guarded
  `microphp_heap_report()` calls interleaved between the original,
  unchanged statements. This directly confirms no operation was
  skipped, bypassed, or reordered, matching the review's own explicit
  prohibition.
- **Branch identification for timeout setup.** The `if (PG(max_input_time)
  == -1)` branch reports `"(branch: timeout_seconds)"` and the `else`
  branch reports `"(branch: max_input_time)"` — the report text itself
  names which branch executed, satisfying the review's item 5.
- **Declaration placement.** `php_request_startup()` is defined earlier
  in `main.c` (line 1896 in the fully patched 32-patch tree) than the
  existing `extern void microphp_heap_report(const char *phase);` near
  `php_register_extensions()` (line 2222 in the same tree) — a plain C
  extern declaration must precede its first use in the translation
  unit, so a second, self-sufficient declaration guarded by
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` was added immediately
  before `php_request_startup()`, independent of whether any other
  `MICROPHP_DIAG_*` flag (which might supply its own earlier
  declaration) is also active.

## Chosen change

`patches/032-request-startup-heap-reports.patch`, one file
(`main/main.c`): a file-scope extern declaration guarded by the new
flag, plus matching `#ifdef`-guarded before/after
`microphp_heap_report()` calls bracketing all eight required phases and
three lifecycle markers (entry, success exit, `zend_catch` failure)
inside `php_request_startup()`. No line of the original function body
was removed, reordered, or made conditional on the new flag — only new
diagnostic statements were interleaved.

## Patch dependencies

Layered on top of `patches/019`-`031` (all kept active, unchanged).
Touches the same file as `patches/019`, `patches/020`, `patches/023`,
`patches/024`, `patches/025`, and `patches/027` (`main/main.c`), but a
disjoint region of each (`php_request_startup()` vs. `php_module_startup()`/
`php_register_extensions()`) — confirmed by `patch --fuzz=0` applying
all seven cleanly in sequence with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (nine prior switches + request-startup telemetry) |
|---|---|---|
| Patches applied | 32 | 32 |
| `MICROPHP_DIAG_CFLAGS` | unset | all ten macros (confirmed present in `main.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,348,108 bytes |
| bss | 93,788 bytes | 93,520 bytes (unchanged vs. Stage 89's candidate — no new static state) |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's ten-flag candidate rebuild shows exactly
the same two lines already documented in reviews/069 — the new
request-startup telemetry introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/092's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with all ten flags and confirm the ELF size and UF2 hash reported
   here (or record any difference, consistent with this project's known
   build-reproducibility debt).
2. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive).
3. Copy the independently built `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware.
4. Capture serial from the earliest available boot output through
   `Out of mem`/`Out of memory`, or `MICROPHP_RUNTIME_OK`. Preserve the
   complete raw transcript in the repository.
5. Confirm `"request RINIT: entry"` appears immediately after
   `"embed_init: RINIT (php_request_startup)..."`, then record every
   subsequent `"request RINIT: before/after <phase>"` marker (in
   order: `zend_interned_strings_activate`, `php_output_activate`,
   `zend_activate`, `sapi_activate`, timeout setup with its branch
   label, response header init, output buffering init,
   `php_hash_environment`, `zend_activate_modules`) with its before/after
   heap reading and delta, through to either `"request RINIT: success
   exit"` or the next allocation failure.
6. Identify the exact `"request RINIT: before <phase>"` marker with no
   matching after marker — that is the operation requesting the failing
   allocation.
7. If `"request RINIT: success exit"` is reached, record whether request
   startup fully completes, whether the embedded script executes, and
   whether `MICROPHP_RUNTIME_OK` appears.
8. If `"request RINIT: zend_catch (failure)"` appears instead, record
   the heap reading at that point and treat it as the terminal marker
   for this run.
9. Do not propose a specific request-startup reduction until this
   transcript is captured — per reviews/092's own instruction, this
   stage's role is measurement only.

## Scope limits observed

Per the review's explicit prohibitions: no request-startup operation
was skipped, bypassed, or reordered — confirmed by the zero-removed-line
diff. `json`, `random`, `pcre`, `hash`, `SPL`, the minimal-uri
diagnostic, and all three standard-submodule-lifecycle diagnostics
(`file`, `dir`, and the standard-symbols skip) remain fully active and
unmodified. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript identifies the exact request-startup operation responsible
for the next allocation failure (or confirms request startup completes
and the embedded script runs), the following stage should propose and
implement the smallest targeted change to that one operation, without
combining it with any other reduction in the same implementation stage,
per this project's established evidence-first localization discipline.
If `MICROPHP_RUNTIME_OK` is reached, the appropriate next stage is
instead to convert the proven feature selection into permanent,
maintained build configuration and retire the temporary
`MICROPHP_DIAG_*` switches and phase-marker patches.
