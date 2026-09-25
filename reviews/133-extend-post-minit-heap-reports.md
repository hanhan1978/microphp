# Stage 133 (reviews/132 next stage) — extend post-MINIT heap telemetry

Date: 2026-09-25

Status: `patches/040-extend-post-minit-heap-reports.patch` (new,
`php-src`) extends the existing `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`
diagnostic (no new flag) with fourteen new allocation-free
`microphp_heap_report()` call sites in `main/main.c`'s
`php_module_startup()`, bracketing the seven operations/blocks
reviews/132 identified between the two decisive Stage 129 reports.
Both conditional blocks (the optional `additional_functions`
registration and the Core module lookup) now report whether their
inner branch was taken or skipped, without either condition being
changed. The candidate (forty patches, the same sixteen diagnostic
flags as Stage 129) builds cleanly with zero unresolved symbols; the
ELF carries all sixteen macros and every one of the fourteen new
marker strings exactly once, alongside the seven previously-established
compact compiler markers. **Per reviews/132's explicit instruction, no
hardware flash was performed in this implementation stage.**

## Result

- `main/main.c`'s `php_module_startup()`, all under the existing
  `#ifdef MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`:
  - Before/after `zend_startup_extensions()`.
  - Before/after `zend_collect_module_handlers()`.
  - Before the `sapi_module.additional_functions` block: a new guarded
    local `bool microphp_diag_additional_functions_taken = false;`,
    set `true` only inside the existing nested
    `if (sapi_module.additional_functions)` /
    `if ((module = ... "standard" ...) != NULL)` block, immediately
    after its existing three statements (`EG(current_module)`
    assignment, `zend_register_functions()`, `EG(current_module)`
    reset) — none of which are touched. One report after the whole
    block selects `"(taken)"` or `"(skipped)"` from that flag. Neither
    `if` condition is changed.
  - Before/after `zend_disable_functions()`.
  - Before the Core module lookup/assignment block: the same pattern —
    a guarded local `bool microphp_diag_core_module_report_taken =
    false;`, set `true` only inside the existing
    `if ((module = zend_hash_str_find_ptr(&module_registry, "core",
    ...)) != NULL)` block, immediately after its existing two
    assignments (`module->version`, `module->info_func`) — neither
    touched. One report after the block selects `"(taken)"` or
    `"(skipped)"`.
  - Before/after `zend_observer_post_startup()`.
  - Before/after `zend_init_internal_run_time_cache()`.
- No new file-scope declaration was needed: `main/main.c`'s
  unconditional `extern void microphp_heap_report(const char *phase);`
  (from patches/020/024) already covers this file.
- All forty patches apply cleanly to a clean checkout of the pinned
  `php-src` submodule.
- Every changed hunk is either a pure `#ifdef`-guarded insertion
  between unchanged statements, or a guarded local-variable declaration
  plus a single guarded assignment inserted strictly inside an existing
  conditional block's existing statement list, immediately after that
  block's last unchanged statement — confirmed directly from the diff.
  No existing statement is deleted, reordered, or modified; neither
  `if` condition is changed.

## Starting point

`reviews/130-codex-review-post-minit-heap-reports.md` accepted
Stage 129 (the post-MINIT heap-report telemetry bracketing
`zend_startup_modules()`, `zend_finalize_system_id()`/
`module_initialized`, `zend_post_startup()`, and the `embed_init()`
MINIT/RINIT boundary) for hardware validation.
`reviews/132-codex-review-stage-129-hardware.md` reported the real
hardware transcript (`reviews/131-stage-129-raw-serial.log`, 118
records): the final page is still free immediately after
`zend_startup_modules()` returns (`brk=0x2007f000`,
`remaining_to_stack_limit=4096`, `sbrk_calls=43`), but has already been
acquired by the very next post-MINIT report, immediately before
`zend_finalize_system_id()` (`brk=0x20080000`,
`remaining_to_stack_limit=0`, `sbrk_calls=44`). Every later report
stays at `brk=0x20080000`, and request startup still reaches
`MP:ZA:IC:B` with `MP:IC:ARENA` absent.

This conclusively ruled out `zend_finalize_system_id()` itself,
`module_initialized`, `zend_post_startup()`, the return to the embed
SAPI, the embed request-field assignments, and the existing
request-entry report as the initial page-acquisition boundary, and
narrowed the unmeasured window to the seven operations between the two
decisive reports: `zend_startup_extensions()`,
`zend_collect_module_handlers()`, the optional
`sapi_module.additional_functions` registration block,
`zend_disable_functions()`, the Core module version/info_func
assignment block, `zend_observer_post_startup()`, and
`zend_init_internal_run_time_cache()`.

reviews/132 directed extending the existing
`MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` diagnostic (explicitly: do not
add another flag) with allocation-free `microphp_heap_report()` calls
immediately before and after each of those seven operations or logical
blocks, bracketing the two conditional blocks so each reports whether
its inner branch was taken or skipped, without changing either
condition or any other behavior, keeping the same sixteen diagnostic
flags as Stage 129.

## Verification performed this stage

- Rebuilt the candidate (forty patches applied, the same sixteen
  `MICROPHP_DIAG_*` flags as Stage 129, via
  `MICROPHP_DIAG_CFLAGS`) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly the same sixteen macros as Stage 129 (`MICROPHP_DIAG_SKIP_DATE_MODULE`,
  `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS`, `MICROPHP_DIAG_SKIP_REFLECTION_MODULE`,
  `MICROPHP_DIAG_MINIMAL_URI_MODULE`, `MICROPHP_DIAG_SKIP_SPL_MODULE`,
  `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS`, `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE`,
  `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE`, `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`,
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS`, `MICROPHP_DIAG_SMALL_COMPILER_ARENA`,
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`,
  `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE`,
  `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`,
  `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`, and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`) — no seventeenth flag was
  introduced.
- Confirmed via `strings` on the final ELF that each of the fourteen
  new phase strings appears **exactly once**:
  `"php_module_startup: before zend_startup_extensions"`,
  `"...after zend_startup_extensions"`,
  `"...before zend_collect_module_handlers"`,
  `"...after zend_collect_module_handlers"`,
  `"...before additional_functions"`,
  `"...after additional_functions (taken)"`,
  `"...after additional_functions (skipped)"`,
  `"...before zend_disable_functions"`,
  `"...after zend_disable_functions"`,
  `"...before core module report"`,
  `"...after core module report (taken)"`,
  `"...after core module report (skipped)"`,
  `"...before zend_observer_post_startup"`,
  `"...after zend_observer_post_startup"`,
  `"...before zend_init_internal_run_time_cache"`, and
  `"...after zend_init_internal_run_time_cache"`.
  (The two `"(skipped)"` variants are expected to be unexercised on
  this embed SAPI at runtime — this SAPI sets no
  `additional_functions`, and the `"core"` module is always
  registered — but both string literals are compiled in either way,
  satisfying reviews/132's requirement to report the branch outcome
  rather than assume it.)
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the
  binary.
- FLASH `text` 2,326,380 bytes / `bss` 93,472 bytes (dec 2,419,852, hex
  `0x24ec8c`) — 984 bytes larger than Stage 129's own candidate
  (2,325,396 bytes), consistent with fourteen new allocation-free
  report call sites, two new local `bool` flags, and their format
  strings; no other size-affecting change is expected or observed.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `awk '{print length($1)}'` on the raw `sha256sum` output before
  transcribing):
  `42694f562e6a1faac17a1ccb73933a298822f05deb4ee89b7c7fb5c747d2a64b`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Every hunk in `patches/040`'s diff is a pure `#ifdef`-guarded
  insertion with no `#else` branch and zero removed or reordered
  lines, matching the pattern every prior telemetry-only stage in this
  series has already confirmed contributes zero bytes to the
  diagnostics-off path; an independent baseline rebuild remains
  advisable before hardware validation.
- One build-process error was caught and corrected during this stage:
  an initial `docker compose run` invocation for `scripts/build.sh
  php` ran against a `build/php-src` tree that had been configured
  (via `scripts/build.sh prepare-php`) without
  `MICROPHP_DIAG_CFLAGS` set, silently producing a diagnostics-off
  binary (FLASH text 2,702,140 bytes, matching every prior stage's
  documented baseline exactly). This was caught by comparing the
  resulting size against the expected candidate range before treating
  it as this stage's result; `prepare-php` was re-run with
  `MICROPHP_DIAG_CFLAGS` set (`./configure` captures `CFLAGS` at that
  step, not at the later `php` build step) and the firmware was
  rebuilt, producing the sizes and hash reported above.

## Chosen change

`patches/040-extend-post-minit-heap-reports.patch`, one file
(`main/main.c`): fourteen new `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`-guarded
`microphp_heap_report()` call sites bracketing the seven operations
reviews/132 identified, plus two guarded local `bool` flags recording
whether the two conditional blocks' inner branches were taken. Reuses
the existing `microphp_heap_report()` facility; introduces no new
reporter, no new diagnostic flag, and changes no operation order or
existing condition.

## Patch dependencies

Layered on top of `patches/001`-`039` (all kept active, unchanged).
Touches the same file as `patches/007`, `008`, `019`, `022`, `023`,
`024`, `025`, `027`, `028`, `032`, `033`, and `039` (`main/main.c`),
but disjoint insertion points in each — confirmed by `patch --fuzz=0`
applying all patches cleanly in sequence with no fuzz or offset
warnings.

## Scope limits observed

Per reviews/132's explicit prohibitions: no operation in
`php_module_startup()` is skipped, reordered, or altered; neither the
`sapi_module.additional_functions` condition nor the `"core"` module
lookup condition is changed; the Stage 129 reports (before/after
`zend_startup_modules`, `zend_finalize_system_id`/
`module_initialized`, and `zend_post_startup`, plus the two
`embed_init()` reports in `sapi/embed/php_embed.c`), the Stage 101
4 KiB compiler arena, the HTTP/FTP URL-wrapper omissions, and every
other previously accepted diagnostic are untouched. No seventeenth
diagnostic flag was introduced. No hardware flash was performed and no
runtime success is claimed in this stage.

## Next stage

Per reviews/132's acceptance criteria: flash the candidate UF2
(SHA-256 above) to the RP2350 Pico 2 W with a privileged serial reader
already active, capture at least 180 seconds of transcript, and
identify the first adjacent before/after pair among the fourteen new
reports where `brk` changes from `0x2007f000` to `0x20080000` and
`sbrk_calls` changes from 43 to 44. Preserve the two branch outcomes
(`additional_functions`, core module report) and the later compiler
failure at `MP:ZA:IC:B`/absent `MP:IC:ARENA` as controls. Do not
propose a functional omission until this exact operation is measured.
