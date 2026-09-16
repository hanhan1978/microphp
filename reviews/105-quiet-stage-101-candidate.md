# Stage 105 (reviews/104 next stage) — quiet Stage 101 candidate build

Date: 2026-09-16

Status: No source change and no new patch were made in this stage, per
reviews/104's explicit instruction. This stage builds and verifies an
alternate candidate configuration from the existing commit `289ccaa`
(Stage 101, unchanged) and the unmodified 34-patch series: the same
functional diagnostic selection and the same 4 KiB compiler arena, but
with `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` omitted to reduce USB
serial output before the untested `init_compiler()` boundary. **The
quiet candidate UF2 has not yet been flashed or observed on real
hardware** — performing that flash-and-capture cycle is the next
action for whoever has physical hardware access, after an independent
rebuild review.

## Result

- Built from a clean pinned PHP 8.5 tree with all 34 existing patches
  (no series change) using exactly the eleven flags reviews/104 listed:
  `MICROPHP_DIAG_SKIP_DATE_MODULE=1`,
  `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`,
  `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`,
  `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`,
  `MICROPHP_DIAG_SKIP_SPL_MODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1`,
  `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1`,
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1`,
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1`, and
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA=1` —
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` deliberately omitted.
- Confirmed the actual compile commands for `ext/standard/basic_functions.c`,
  `main/main.c`, `Zend/zend.c`, and `Zend/zend_compile.c` each contain
  exactly these eleven `-DMICROPHP_DIAG_*` definitions and none contain
  `-DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`; `grep -c
  MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` across the full build log
  returns zero matches.
- Confirmed the functional skip paths remain compiled in: `strings` on
  the linked ELF finds the shared `"register_extensions: skipped %s
  (diagnostic)"` format string used by the `date`/`Reflection`/`SPL`
  registration-skip diagnostics, plus the literal
  `"standard MINIT: skipped register_basic_functions_symbols
  (diagnostic)"`, `"standard MINIT: skipped file (diagnostic)"`,
  `"standard MSHUTDOWN: skipped file (diagnostic)"`, and `"standard
  RINIT: skipped dir (diagnostic)"` markers — every functional
  diagnostic's own reporting text is present, confirming its code path
  is compiled in (the curated-standard-functions and minimal-uri-module
  diagnostics are pure compile-time swaps with no runtime print of
  their own, verified instead via the compile-flag check above).
- `arm-none-eabi-nm -u` on the final ELF: empty (zero unresolved
  symbols). Required symbols `__StackLimit`, `__wrap__sbrk`,
  `__wrap_malloc`, and `microphp_heap_report` are all present.
- ELF size: FLASH text 2,347,420 bytes / data 0 bytes / bss 93,520
  bytes (dec 2,440,940, hex 0x253eec) — 1,576 bytes smaller than Stage
  101's own twelve-flag candidate (2,348,996 bytes), consistent with
  `--gc-sections` discarding the `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
  telemetry code (its `microphp_heap_report()` call sites and
  `snprintf()` format strings inside `PHP_MINIT_FUNCTION(basic)`) now
  that the flag is unset.
- Warning status: the full unique warning set from this build is
  byte-for-byte identical (`diff` exit 0) to Stage 101's own
  twelve-flag candidate's warning set — the same twelve lines (ten
  pre-existing cross-architecture warnings plus the two
  `ext/uri/php_uri.c` dead-code warnings already documented in
  reviews/069). Removing `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
  changes zero warnings, as expected (that diagnostic never introduced
  any new warning of its own).
- Quiet candidate `microphp.uf2` SHA-256 (64 hex characters, verified
  via `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `98fa8108c172c4cb6bff3cd2aadf95cbec7aefcb2a0ee647e6119ccdd9412cb0`.
- `git status --porcelain` and `git -C php-src status --porcelain` are
  both empty throughout — confirming no source change, no new patch,
  and no modification to the pinned submodule, per reviews/104's
  explicit instruction.

## Starting point

`reviews/102-codex-review-small-compiler-arena.md` accepted Stage 101
(the 4 KiB compiler-arena diagnostic) for hardware validation.
`reviews/104-codex-review-stage-101-hardware.md` reported that the
hardware run was **inconclusive**, not a failure: two serial captures
(60 seconds, then 180 seconds after a full power cycle) both stopped
mid-record at the exact same point —
`"MicroPHP: HEAP[zend_activate: before init_compiler]: ..."` — with the
final record truncated while `microphp_heap_report()` was still
emitting it. Neither `malloc 4096 failed` nor `zend_activate: after
init_compiler` appeared in either capture. Because the 180-second
capture ruled out a capture-timeout explanation, the review concluded
the observed boundary is the diagnostic *output* itself — the large
volume of already-proven MINIT telemetry from
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` emitted before reaching the
one operation actually under test — and not evidence about the 4 KiB
arena either way. Since that telemetry's module-startup findings were
already proven by earlier hardware runs (Stage 89's confirmed
`file`/`dir` submodule results, and Stage 93's confirmed full
module-startup completion), the review directed building a "quiet"
variant that keeps every functional and activation/request-startup
diagnostic active but drops only the now-redundant, high-volume
standard-MINIT telemetry — explicitly as a build-only stage with no
source change.

## Verification detail

- **Flag-set precision.** The eleven flags requested were passed
  verbatim via `MICROPHP_DIAG_CFLAGS`; no additional flag was added or
  substituted. `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` was the only
  flag omitted relative to Stage 101's own twelve-flag candidate.
- **No accidental behavior change.** Because
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` only ever gated
  before/after `microphp_heap_report()` *telemetry* calls (per
  `patches/028`) and never altered control flow, program logic, or the
  MINIT/MSHUTDOWN/RINIT sequencing of any submodule, omitting it cannot
  change which allocations happen or in what order — only how much is
  printed. The functional-reduction diagnostics (`date`/`Reflection`/`SPL`
  omission, curated standard functions, minimal uri module, standard
  symbols/file/dir skips, and the small compiler arena) are all
  controlled by their own independent flags, all eleven of which remain
  set exactly as before.
- **Reduced output volume, quantified.** Stage 101's twelve-flag
  candidate emits one `"standard MINIT: before/after <step>"` pair (or
  a skip marker) for every one of `PHP_MINIT_FUNCTION(basic)`'s roughly
  twenty operations, plus three class-registration phases and six URL
  stream-wrapper phases — all removed from the quiet candidate's output
  while every other phase marker (module MINITs, `request RINIT: ...`,
  `zend_activate: ...`) remains exactly as before.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the quiet candidate from a clean pinned PHP
   8.5 tree with the unmodified 34-patch series and the eleven flags
   listed above (omitting `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`),
   and confirm the ELF size and UF2 hash reported here (or record any
   difference, consistent with this project's known build-reproducibility
   debt).
2. Establish a privileged serial reader for the board's serial device
   *before* rebooting it into the new firmware, per reviews/104's own
   note, so the earliest output is not lost.
3. Load the UF2 via `picotool` while the board is in BOOTSEL mode and
   reboot into application mode.
4. Capture serial for at least 180 seconds. Preserve the complete raw
   transcript under `reviews/`.
5. The decisive evidence remains either `"malloc 4096 failed"` (the 4
   KiB arena did not help; do not shrink it further, recover startup
   memory elsewhere instead) or `"zend_activate: after init_compiler"`
   (the smaller arena allowed the allocation to succeed — follow the
   existing phase markers to the next unmatched operation).
6. If the shorter, quieter output still truncates inside a report call
   before reaching a decisive marker, the next step should replace only
   the critical boundary reports with compact fixed strings rather than
   changing PHP runtime behavior, per reviews/104's own fallback
   guidance — not attempted in this stage.
7. Do not combine the hardware-evidence commit with a source change.

## Scope limits observed

Per the review's explicit prohibitions: no source file was changed, no
new patch was added to `patches/series`, and the pinned `php-src`
submodule remains untouched (`git -C php-src status --porcelain`
empty). No hardware flash was performed and no runtime success or
failure is claimed in this stage — the prior hardware run's
truncated-output result is explicitly not classified as evidence about
the 4 KiB arena either way.

## Next stage

Once an independent rebuild confirms this quiet candidate and a
180-second (or longer) hardware capture reaches either
`"malloc 4096 failed"` or `"zend_activate: after init_compiler"`, the
following stage should respond to whichever boundary that transcript
proves: recovering startup memory elsewhere if the smaller arena still
fails, or continuing the same narrow, evidence-first localization
pattern through the next unmatched phase marker if it succeeds. If the
capture again truncates before a decisive marker, the next stage should
compact the remaining boundary reports into fixed strings rather than
change any PHP runtime behavior.
