# Stage 073 (reviews/072 next stage) — SPL module omission diagnostic

Date: 2026-09-11

Status: `patches/027-spl-omission-diag.patch` (new, `php-src`) adds
`MICROPHP_DIAG_SKIP_SPL_MODULE`, a new off-by-default diagnostic
mirroring `MICROPHP_DIAG_SKIP_DATE_MODULE`'s and
`MICROPHP_DIAG_SKIP_REFLECTION_MODULE`'s exact pattern in
`main/main.c`'s `php_register_extensions()`. Both the diagnostics-off
baseline and the combined five-flag candidate (date omitted + standard
curated + Reflection omitted + minimal uri + SPL omitted) build cleanly
with zero unresolved symbols and no new warnings beyond the two already
documented and explained in reviews/069 (`ext/uri/php_uri.c`'s
`php_uri_object_create_rfc3986`/`object_handlers_rfc3986_uri` becoming
dead code once uri's real MINIT is compiled out); the compile log
confirms all five diagnostic macros are actually present in the
candidate's compile commands. **The candidate UF2 has not yet been
flashed or observed on real hardware** — performing that flash-and-
capture cycle is the next action for whoever has physical hardware
access.

## Result

- `main/main.c`: a new `#ifdef MICROPHP_DIAG_SKIP_SPL_MODULE` block in
  `php_register_extensions()`'s existing loop, immediately after the
  `MICROPHP_DIAG_SKIP_REFLECTION_MODULE` block, using the identical
  `strcmp`/report/`continue` pattern — matched against the literal
  `"SPL"` (confirmed from `ext/spl/php_spl.c`'s own `spl_module_entry`
  struct literal, not assumed from the hardware transcript's own
  capitalization).
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full five-flag combination as the current proven/candidate
  invocation.
- All twenty-seven patches apply cleanly from the pinned PHP 8.5 source
  (`git -C php-src status --porcelain` is empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 69's own baseline — this patch adds no code to the
  diagnostics-off path beyond one comment.
- Candidate (all five diagnostics on): FLASH text 2,357,460 bytes / bss
  93,636 bytes (dec 2,451,096, hex 0x256698) — 16 bytes larger than
  Stage 69's four-flag candidate, from the new skip block itself. SPL's
  own compiled code is deliberately *not* stripped, since only its
  module *registration* is skipped here, not its generated
  function/class tables, matching the same treatment `date` and
  `Reflection` already received.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `cd3b155a5dd9f2ca21105ff50560bef443ba7f80810f5ccf37d9c906b84af6d4`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1"`).

## Starting point

`reviews/070-codex-review-minimal-uri.md` accepted Stage 69 (the
dependency-preserving minimal uri lifecycle) for hardware validation.
`reviews/072-codex-review-stage-069-hardware.md` reported the real
hardware transcript (`reviews/071-stage-069-raw-serial.log`): with date
omitted, standard's function table curated, Reflection omitted, and
uri's lifecycle reduced to a no-op, `Core`, `pcre`, `hash`, `json`, and
`random`'s MINITs all completed exactly as in reviews/068's table, and
`uri` MINIT completed for the first time with **zero heap growth** —

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,996 | 368,436 | 61,440 | 53,248 |
| pcre MINIT | 368,436 | 372,532 | 4,096 | 49,152 |
| hash MINIT | 372,532 | 376,628 | 4,096 | 45,056 |
| json MINIT | 376,628 | 397,108 | 20,480 | 24,576 |
| random MINIT | 397,108 | 409,396 | 12,288 | 12,288 |
| uri MINIT | 409,396 | 409,396 | 0 | 12,288 |
| SPL MINIT | 409,396 | incomplete | at least 88 requested | allocation failed |

— then `SPL` started with only 12,288 bytes remaining and failed an
88-byte allocation (`malloc 88 failed to allocate memory`, followed by
`*** PANIC ***` / `Out of mem`). `MICROPHP_RUNTIME_OK` was not reached.
The review confirmed the firmware's retained modules do not declare SPL
as a required dependency, that SPL's real dependents (PDO, SNMP,
mysqli, SimpleXML, Phar, and session's optional integration) are not
compiled into this firmware, and that the embedded test script uses
arrays, `foreach`, functions, closures, and exceptions only as core
language/runtime facilities, instantiating or calling no SPL class,
interface, iterator, or function. It directed adding one more
off-by-default diagnostic, `MICROPHP_DIAG_SKIP_SPL_MODULE`, using the
same narrow iteration pattern already used for `date` and `Reflection`
— explicitly not combined with removing or altering `json`, `random`,
`standard`, `pcre`, `hash`, or the minimal-uri diagnostic in the same
step.

## Investigation (per the review's required work)

- **Module name and dependency safety**: read
  `ext/spl/php_spl.c`'s `spl_module_entry` literal directly — registered
  name `"SPL"` (all caps), built with `STANDARD_MODULE_HEADER_EX` and
  its own `spl_deps[]` containing exactly one entry,
  `ZEND_MOD_REQUIRED("json")` — i.e. SPL itself depends on `json`, not
  the reverse, so omitting SPL's registration cannot leave any other
  retained module's dependency unsatisfied.
  `grep -rn 'ZEND_MOD_REQUIRED("SPL")\|ZEND_MOD_OPTIONAL("SPL")\|ZEND_MOD_REQUIRED("spl")\|ZEND_MOD_OPTIONAL("spl")'`
  across the whole pinned tree found matches only in `ext/pdo/pdo.c`,
  `ext/snmp/snmp.c`, `ext/mysqli/mysqli.c`, `ext/session/session.c`
  (optional), `ext/simplexml/simplexml.c`, and `ext/phar/phar.c` — none
  of which appear in `php_builtin_extensions[]` (`date`, `pcre`, `hash`,
  `json`, `random`, `Reflection`, `standard`, `spl`, `uri`) and none of
  which are compiled into this firmware. No retained extension depends
  on SPL.
- **Scope discipline**: per the review's explicit instruction, this
  stage adds *only* the SPL-omission diagnostic — no change to `json`,
  `random`, `standard`, `pcre`, `hash`, or the Stage 69 minimal-uri
  diagnostic, and no edit to SPL's own generated function or class
  tables or its `PHP_MINIT_FUNCTION(spl)` implementation (same
  wholesale-skip treatment as `date`/`Reflection`, not the per-function
  curation approach used for `ext/standard`).

## Chosen change

`patches/027-spl-omission-diag.patch`, one file (`main/main.c`): a new
`#ifdef MICROPHP_DIAG_SKIP_SPL_MODULE` block, structurally identical to
the existing `MICROPHP_DIAG_SKIP_REFLECTION_MODULE` block
(`strcmp((*ptr)->name, "SPL") == 0` → report a `"skipped ...
(diagnostic)"` phase via the existing `microphp_heap_report()` →
`continue`), inserted immediately after it in the same loop. No other
file changed for the diagnostic itself; `scripts/build.sh`'s comment was
updated to document the five-flag combination.

## Patch dependencies

Layered on top of `patches/019`-`026` (all kept active, unchanged).
Independent of every other patch.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (date + curated standard + Reflection + minimal uri + SPL skipped) |
|---|---|---|
| Patches applied | 27 | 27 |
| `MICROPHP_DIAG_CFLAGS` | unset | all five macros (confirmed present in the compile log) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,357,460 bytes |
| bss | 93,788 bytes | 93,636 bytes |
| New compiler warnings vs. baseline | — | 2 (both pre-existing from Stage 69's minimal-uri diagnostic, not new to this stage; see reviews/069 for the explanation) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's five-flag candidate rebuild shows exactly
the same two lines already documented in reviews/069
(`ext/uri/php_uri.c:1044:21` and `ext/uri/php_uri.c:45:29`,
`-Wunused-function`/`-Wunused-variable`) — the SPL-omission diagnostic
itself introduces zero new warnings, consistent with the
registration-skip pattern (unlike Stage 69's compiled-out-body
approach, SPL's own MINIT/tables remain referenced from
`spl_module_entry`, just never called).

### Real-hardware state at the end of this stage

Not yet observed. The candidate UF2 has not yet been transferred to the
connected Pico 2 W.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive).
2. Verify the UF2's SHA-256 is
   `cd3b155a5dd9f2ca21105ff50560bef443ba7f80810f5ccf37d9c906b84af6d4`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware.
3. Capture serial from the earliest available boot output through
   `Out of mem`, a later module's MINIT failure, request-startup output,
   or `MICROPHP_RUNTIME_OK`. Preserve the complete raw transcript in the
   repository.
4. Confirm the `"register_extensions: skipped SPL (diagnostic)"` marker
   appears after `uri` MINIT completes, and that `Core`, `pcre`, `hash`,
   `json`, `random`, and `uri`'s MINITs still show heap readings
   consistent with reviews/072's table.
5. If startup advances past SPL, record every subsequent
   `register_extensions:`/`module MINIT:` line (`standard` and any
   other module without its own MINIT line still shows as registered)
   through to request startup and script evaluation.
6. If startup stops again, identify the exact module/phase and its
   before/after heap reading, per the same table format used above — do
   not combine a fix for that boundary with any further module omission
   in the same stage, per reviews/072's own explicit instruction.
7. If all embedded checks pass and `MICROPHP_RUNTIME_OK` is printed,
   report the exact remaining memory headroom and stop changing runtime
   behavior — the following stage would then turn the proven diagnostic
   selections into maintained build configuration, remove diagnostic-
   only startup telemetry, and retain one concise runtime headroom
   check.

## Scope limits observed

Per the review's explicit prohibitions: `json`, `random`, `standard`,
`pcre`, `hash`, and the Stage 69 minimal-uri diagnostic are unchanged;
SPL's own generated function/class tables and compiled code are
untouched (only its module registration is skipped); no runtime success
is claimed without a real hardware transcript.

## Next stage

Once the real transcript shows whether SPL's omission is sufficient to
reach `MICROPHP_RUNTIME_OK` or exposes a further boundary (`standard`,
request startup, or script evaluation), the following stage should
either (a) finalize the proven diagnostic selections into permanent,
documented build configuration and retire the temporary
`MICROPHP_DIAG_*` switches and phase-marker patches, or (b) continue the
same narrow, evidence-first localization pattern for whatever boundary
is found next, without combining it with any other reduction in the
same implementation stage.
