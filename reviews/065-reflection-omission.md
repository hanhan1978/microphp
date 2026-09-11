# Stage 065 (reviews/064 next stage) — Reflection module omission diagnostic

Date: 2026-09-11

Status: `patches/025-reflection-omission-diag.patch` (new, `php-src`)
adds `MICROPHP_DIAG_SKIP_REFLECTION_MODULE`, a new off-by-default
diagnostic mirroring `MICROPHP_DIAG_SKIP_DATE_MODULE`'s exact pattern in
`main/main.c`'s `php_register_extensions()`. Also corrects a
documentation error in `reviews/061-date-omission-and-curated-standard.md`
identified by `reviews/062-codex-review-date-curated-standard.md`. Both
the diagnostics-off baseline and the combined three-flag candidate
(date omitted + standard curated + Reflection omitted) build cleanly
with zero unresolved symbols and no new warnings; the compile log
confirms all three diagnostic macros are actually present in the
candidate's compile commands. **The candidate UF2 has not yet been
flashed or observed on real hardware** — the connected Pico 2 W is in
application-USB mode (`2e8a:0009`), and the flash-and-capture cycle is
the next action for whoever has physical hardware access.

## Result

- `main/main.c`: a new `#ifdef MICROPHP_DIAG_SKIP_REFLECTION_MODULE`
  block in `php_register_extensions()`'s existing loop, immediately
  after the `MICROPHP_DIAG_SKIP_DATE_MODULE` block, using the identical
  `strcmp`/report/`continue` pattern — matched against the literal
  `"Reflection"` (capital R, confirmed from
  `ext/reflection/php_reflection.c`'s own `reflection_module_entry`
  struct literal, not assumed from the hardware transcript's
  capitalization).
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full three-flag combination as the current proven/candidate
  invocation.
- `reviews/061-date-omission-and-curated-standard.md` corrected: its
  "Steps needed for hardware verification" section previously claimed
  the embedded script's closure/loop check would fail with an
  undefined-function error under the curated standard table. This was
  wrong — the script's only `ext/standard` calls are `strtoupper()` and
  `count()` (both retained), and the closure/loop check itself uses no
  `ext/standard` function at all, so the candidate could in principle
  reach `MICROPHP_RUNTIME_OK` if startup completed. Both the top-level
  "Status" section and the specific paragraph are corrected with an
  explicit note attributing the fix to Stage 63/reviews/062.
- All twenty-five patches apply cleanly. Both the baseline and the
  combined candidate compile with zero new warnings (the sole warning
  present in both, `main.c`'s pre-existing `OnSetFacility` unused-variable
  warning, is confirmed present since Stage 42) and link with zero
  unresolved symbols; no FLASH/RAM overflow diagnostic appeared for
  either. The compile log's actual `arm-none-eabi-gcc ... main.c -o
  main/main.lo` invocation for the candidate build was grepped directly
  and confirmed to contain all three of
  `-DMICROPHP_DIAG_SKIP_DATE_MODULE=1`,
  `-DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`, and
  `-DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`.
- Baseline: FLASH text 2,702,140 bytes (identical to Stage 61's own
  baseline — this patch adds no code to the diagnostics-off path beyond
  one comment). Candidate: FLASH usage 2,379,460/4,194,304 bytes (56.7%,
  1,814,844 bytes free — 24 bytes more than Stage 61's two-flag
  candidate, from the new skip block itself; Reflection's own compiled
  code is deliberately *not* stripped, since only its module
  *registration* is skipped here, not its generated function/class
  tables, per the review's explicit instruction — unlike the curated
  standard-functions case, nothing becomes unreachable for
  `--gc-sections` to discard). Main-bank RAM (static, link-time) usage:
  104,800/524,288 bytes (20.0%, 419,488 bytes free) — unchanged, as
  expected (this diagnostic's savings are runtime-heap-only, invisible
  in this static figure).
- Candidate `microphp.uf2` SHA-256:
  `2314ce0820dfa7ad2ed0d0987b32f8a5afa536e1a1cd53e06aed374371dd9354`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1 -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1 -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1"`).
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.

## Starting point

`reviews/062-codex-review-date-curated-standard.md` accepted Stage 61's
commit for hardware validation and identified a documentation error in
its own review file (corrected here, see Result above).
`reviews/064-codex-review-stage-061-hardware.md` reported the real
hardware transcript (`reviews/063-stage-061-raw-serial.log`): with date
omitted and standard's function table curated, `Core`, `pcre`, `hash`,
`json`, and `random`'s MINITs all completed —

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,848 | 368,288 | 61,440 | 53,248 |
| pcre MINIT | 368,288 | 372,384 | 4,096 | 49,152 |
| hash MINIT | 372,384 | 376,480 | 4,096 | 45,056 |
| json MINIT | 376,480 | 396,960 | 20,480 | 24,576 |
| random MINIT | 396,960 | 409,248 | 12,288 | 12,288 |
| Reflection MINIT | 409,248 | incomplete | ≥2,048 requested | allocation failed |

— then `Reflection` started with only 12,288 bytes remaining and failed
a `malloc 2048` request. `MICROPHP_RUNTIME_OK` was not reached. The
review concluded the current embedded script needs no Reflection API,
that trimming individual Reflection classes would be poor value with
only 12 KiB remaining, and directed omitting the whole module as one
isolated next diagnostic step — explicitly not combined with removing
`json`, `random`, `spl`, or `uri` in the same step.

## Investigation (per the review's required work)

- **Module name and dependency safety**: read
  `ext/reflection/php_reflection.c`'s `reflection_module_entry` literal
  directly — registered name `"Reflection"` (capital R), built with the
  plain `STANDARD_MODULE_HEADER` (not the `_EX` variant used by modules
  with `deps`, e.g. `standard`'s own `STANDARD_MODULE_HEADER_EX` +
  `standard_deps[]`), confirming Reflection declares no dependencies of
  its own. `grep -rn 'MODULE_DEP.*[Rr]eflection\|ZEND_MOD_REQUIRED("Reflection")\|ZEND_MOD_OPTIONAL("Reflection")'`
  across every `ext/*/*.c` in this tree found zero matches — no retained
  extension (`date` already omitted; `pcre`, `hash`, `json`, `random`,
  `standard`, `spl`, `uri`) declares a dependency on Reflection.
- **Scope discipline**: per the review's explicit instruction, this
  stage adds *only* the Reflection-omission diagnostic — no change to
  `json`, `random`, `spl`, or `uri`, and no edit to Reflection's own
  generated function or class tables (unlike `ext/standard`'s curated
  approach, Reflection's registration is skipped wholesale, matching
  `date`'s treatment, since the review's own conclusion was that
  per-class trimming inside Reflection is "poor value" given the small
  remaining margin at that point).

## Chosen change

`patches/025-reflection-omission-diag.patch`, one file (`main/main.c`):
a new `#ifdef MICROPHP_DIAG_SKIP_REFLECTION_MODULE` block, structurally
identical to the existing `MICROPHP_DIAG_SKIP_DATE_MODULE` block
(`strcmp((*ptr)->name, "Reflection") == 0` → report a `"skipped ...
(diagnostic)"` phase via the existing `microphp_heap_report()` →
`continue`), inserted immediately after it in the same loop. No other
file changed for the diagnostic itself; `scripts/build.sh`'s comment was
updated to document the three-flag combination.

`reviews/061-date-omission-and-curated-standard.md` was corrected in
place (not treated as an immutable historical record, since the
reviewer explicitly identified the specific inaccurate sentence and
requested its correction) — the fix is documentation-only, no source
change was needed for it, matching reviews/062's own statement.

## Patch dependencies

Layered on top of `patches/019`-`024` (all kept active, unchanged).
Independent of every other patch.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (date + curated standard + Reflection skipped) |
|---|---|---|
| Patches applied | 25 | 25 |
| `MICROPHP_DIAG_CFLAGS` | unset | all three macros (confirmed present in the compile log) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| FLASH usage (text) | 2,702,140 bytes (64.3%) | 2,379,460 bytes (56.7%) |
| RAM usage (static, through heap end) | ~104,868 bytes (20.0%) | 104,800 bytes (20.0%) |
| New compiler warnings | none | none |

### Real-hardware state at the end of this stage

Not yet observed. The connected Pico 2 W (application USB `2e8a:0009`,
same board identified in every prior hardware stage) has not yet had
this stage's candidate UF2 transferred to it.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive,
   USB ID `2e8a:000f`).
2. Verify the UF2's SHA-256 is
   `2314ce0820dfa7ad2ed0d0987b32f8a5afa536e1a1cd53e06aed374371dd9354`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware (application USB `2e8a:0009`, serial `74CBADE893B9FB1E`).
3. Capture serial from the earliest available boot output through
   `Out of mem`, a later module's MINIT failure, or `MICROPHP_RUNTIME_OK`
   — per reviews/062's correction, the latter is a genuinely reachable
   outcome if startup completes, since the script needs only
   `strtoupper()`/`count()` from `ext/standard`. Preserve the complete
   raw transcript in the repository.
4. Confirm the `"register_extensions: skipped Reflection (diagnostic)"`
   marker appears after `random`'s MINIT completes.
5. If startup advances past Reflection, record every subsequent
   `register_extensions:`/`module MINIT:` line (`spl`, `uri`, `standard`)
   through to request startup and script evaluation.
6. If startup stops again, identify the exact module/phase and its
   before/after heap reading, per the same table format
   `reviews/064-codex-review-stage-061-hardware.md` used — do not
   combine a fix for that boundary with any further module omission in
   the same stage.
7. If all embedded checks pass and `MICROPHP_RUNTIME_OK` is printed,
   report the exact remaining memory headroom and stop changing runtime
   behavior — the following stage would then turn the proven diagnostic
   selections into maintained build configuration and retire the
   diagnostic-only switches, per reviews/062's own closing direction.

## Scope limits observed

Per the review's explicit prohibitions: `json`, `random`, `spl`, and
`uri` are unchanged; Reflection's own generated function/class tables
and compiled code are untouched (only its module registration is
skipped); no runtime success is claimed without a real hardware
transcript.

## Next stage

Once the real transcript shows whether Reflection's omission is
sufficient to reach `MICROPHP_RUNTIME_OK` or exposes a further boundary
(`spl`, `uri`, RINIT, or script evaluation), the following stage should
either (a) finalize the proven diagnostic selections into permanent,
documented build configuration and retire the temporary
`MICROPHP_DIAG_*` switches and phase-marker patches, or (b) continue the
same narrow, evidence-first localization pattern for whatever boundary
is found next.
