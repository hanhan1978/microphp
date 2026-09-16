# Stage 101 (reviews/100 next stage) — small compiler-arena diagnostic

Date: 2026-09-16

Status: `patches/034-small-compiler-arena-diag.patch` (new, `php-src`)
adds `MICROPHP_DIAG_SMALL_COMPILER_ARENA`, a new off-by-default
diagnostic that changes `init_compiler()`'s initial compiler-arena size
in `Zend/zend_compile.c` from 64 KiB to 4 KiB when active, and leaves it
at the literal upstream 64 KiB otherwise. No other statement inside
`init_compiler()`, `zend_arena_create()` itself, generic arena growth
behavior, or the separate 32 KiB AST arena in
`Zend/zend_language_scanner.c` was touched. Both the diagnostics-off
baseline and the combined twelve-flag candidate (the eleven previously
accepted diagnostics plus the small compiler arena) build cleanly with
zero unresolved symbols; the compile log confirms all twelve diagnostic
macros are actually present in the candidate's compile commands. **Per
reviews/100's explicit instruction, no hardware flash was performed in
this implementation stage** — the candidate UF2 has not yet been
observed on real hardware; that flash-and-capture cycle is the next
action for whoever has physical hardware access, after an independent
rebuild review.

## Result

- `Zend/zend_compile.c`: `init_compiler()`'s first statement,
  `CG(arena) = zend_arena_create(64 * 1024);`, is now wrapped in
  `#ifdef MICROPHP_DIAG_SMALL_COMPILER_ARENA / #else / #endif`. Under
  the diagnostic, the call becomes `zend_arena_create(4 * 1024)`. Under
  `#else`, the code is byte-for-byte the original
  `zend_arena_create(64 * 1024)` call. No other line of
  `init_compiler()` was touched.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full twelve-flag combination as the current proven/candidate
  invocation.
- All thirty-four patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 97's own baseline — confirming the diagnostics-off path
  retains the literal upstream `zend_arena_create(64 * 1024)` call
  exactly (verified both by the unchanged FLASH size and by directly
  re-reading the freshly re-applied source under the `#else` branch).
- Candidate (all twelve diagnostics on): FLASH text 2,348,996 bytes /
  bss 93,520 bytes (dec 2,442,516, hex 0x254514) — **identical** to
  Stage 97's eleven-flag candidate. This is expected: the diagnostic
  changes only a runtime constant argument's *value* passed to an
  already-linked function, not any code path or data structure, so it
  cannot affect static FLASH/bss size. Any effect of this change is
  runtime-heap-only and will only be visible via the existing `_sbrk`/
  heap telemetry on real hardware.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `60c7a62690c15c4d078ada3c3c87f381362e4c6e0e03bc47ea9576ecb5822cb4`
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
  -DMICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SMALL_COMPILER_ARENA=1"`).

## Starting point

`reviews/098-codex-review-zend-activate-telemetry.md` accepted Stage 97
(`zend_activate()` heap telemetry) for hardware validation.
`reviews/100-codex-review-stage-097-hardware.md` reported the real
hardware transcript (`reviews/099-stage-097-raw-serial.log`, 146
lines): all configured module MINITs completed, request startup
reached `zend_activate()`, `"zend_activate: entry"` appeared,
`gc_reset()` completed with no heap-page growth, and the final complete
phase marker was `"zend_activate: before init_compiler"`. The next and
final serial output was `"malloc 65536 failed to allo[cate]"` — no
after marker, catch marker, or runtime-success marker appeared. At the
boundary: break `0x20080000`, used 421,800 bytes, 0 bytes remaining, 44
successful `_sbrk` calls, 0 failed before this one.

Source inspection in the review confirmed `init_compiler()`'s first
statement in `Zend/zend_compile.c` is `CG(arena) =
zend_arena_create(64 * 1024);`, that `zend_arena_create()` passes its
argument directly to `emalloc()`, and that the arena allocator can add
a further arena block later when the current one fills — so 64 KiB is
an initial growth quantum, not a hard requirement that a minimal script
must consume 64 KiB at once. The review explicitly noted this does not
yet prove total free memory is sufficient (the Zend memory manager may
satisfy a small allocation from existing page space even when `_sbrk`
cannot add another page), so a smaller arena is an evidence-producing
experiment rather than a proven fix. It directed adding exactly one new
diagnostic that changes only this one initial-arena-size argument,
explicitly ruling out touching `zend_arena_create()` itself, generic
arena growth behavior, the separate 32 KiB AST arena in
`Zend/zend_language_scanner.c`, or combining any other functional
reduction in the same patch.

## Investigation and verification (per the review's required work)

- **Confirmed the exact target statement.** Read `init_compiler()` in
  the pristine (34-patch, pre-this-change) `Zend/zend_compile.c`: its
  first statement is exactly `CG(arena) = zend_arena_create(64 * 1024);`,
  matching the review's own quotation verbatim.
- **Confirmed `zend_arena_create()` itself was not touched.** Grepped
  `Zend/zend_arena.h`/`Zend/zend_alloc.c` for its definition — this
  patch adds no edit to either file; only the single call site's
  argument is conditionally different.
- **Confirmed the separate 32 KiB AST arena is untouched.** Grepped
  `Zend/zend_language_scanner.c` for `zend_arena_create` — this patch
  makes no change to that file.
- **Confirmed no other functional reduction was combined into this
  patch.** The diff (see below) touches exactly one file, one function,
  and adds exactly one `#ifdef`/`#else`/`#endif` around one existing
  statement — no other line of `init_compiler()` or any other function
  was changed.
- **Confirmed the diagnostics-off build retains literal upstream
  behavior.** Re-read the freshly re-applied (34-patch) source: the
  `#else` branch is `CG(arena) = zend_arena_create(64 * 1024);`,
  byte-for-byte the original statement. The rebuilt diagnostics-off
  baseline reproduces Stage 97's exact FLASH size (2,702,140 bytes),
  empirically confirming no behavior change.

## Chosen change

`patches/034-small-compiler-arena-diag.patch`, one file
(`Zend/zend_compile.c`): `init_compiler()`'s
`CG(arena) = zend_arena_create(64 * 1024);` statement gains an
`#ifdef MICROPHP_DIAG_SMALL_COMPILER_ARENA` branch using `4 * 1024`
instead, with `#else` reproducing the original statement exactly. A
local compile-time constant, per the review's own suggested structure,
was judged unnecessary here — the two `zend_arena_create(...)` call
expressions differing only in their literal argument is already the
smallest possible diff, and matches the style of every prior
diagnostic in this series that swaps one value or call for another at
a single site under `#ifdef`/`#else` (e.g. `patches/024`'s
curated-function-table swap).

## Patch dependencies

Layered on top of `patches/019`-`033` (all kept active, unchanged).
This is the first patch in the series to touch `Zend/zend_compile.c`.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (eleven prior switches + small compiler arena) |
|---|---|---|
| Patches applied | 34 | 34 |
| `MICROPHP_DIAG_CFLAGS` | unset | all twelve macros (confirmed present in `Zend/zend_compile.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,348,996 bytes |
| bss | 93,788 bytes | 93,520 bytes |
| FLASH/bss vs. Stage 97's eleven-flag candidate | — | identical (a constant-argument-value change cannot affect static size) |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's twelve-flag candidate rebuild shows
exactly the same two lines already documented in reviews/069 — the new
small-compiler-arena diagnostic introduces zero new warnings.

### Real-hardware state at the end of this stage

Not observed, by design. Per reviews/100's explicit instruction, this
implementation stage performs no hardware flash; an independent review
should rebuild the candidate before the next Pico run.

## Steps needed for hardware verification (performed outside this stage)

1. Independently rebuild the candidate from a clean pinned PHP 8.5 tree
   with all twelve flags and confirm the ELF size and UF2 hash reported
   here (or record any difference, consistent with this project's known
   build-reproducibility debt).
2. Load the UF2 via `picotool` while the board is in BOOTSEL mode (per
   reviews/094/096/100, a physical BOOTSEL cycle is still required when
   the previously running firmware is already stopped by SRAM
   exhaustion; ensure privileged access to the serial device, e.g.
   `dialout` group membership or root, is established before rebooting
   or power-cycling the board, per reviews/100's own note).
3. Capture serial from the earliest available boot output through
   `Out of mem`/`Out of memory`, or `MICROPHP_RUNTIME_OK`. Preserve the
   complete raw transcript in the repository.
4. Confirm `"zend_activate: before init_compiler"` is followed either by
   a new allocation failure at a smaller size (if `malloc 4096` appears,
   the smaller arena did not help and startup memory must be recovered
   elsewhere, per reviews/100's own guidance — do not shrink the arena
   further) or by `"zend_activate: after init_compiler"` (if the smaller
   arena allowed the allocation to succeed).
5. If `init_compiler()` completes, follow the existing
   `zend_activate()`/request-startup phase markers to the next unmatched
   operation. Make no additional reduction until that evidence is
   captured — per reviews/100's own instruction.
6. If `"zend_activate: success exit"` and `"request RINIT: success exit"`
   are both reached, record progress through embedded-script evaluation
   and whether `MICROPHP_RUNTIME_OK` appears.

## Scope limits observed

Per the review's explicit prohibitions: `init_compiler()`'s other
statements, `zend_arena_create()` itself, generic arena growth
behavior, and the separate 32 KiB AST arena in
`Zend/zend_language_scanner.c` are all unchanged. No other functional
reduction was combined into this patch. All eleven previously accepted
diagnostic flags remain active and unmodified. No hardware flash was
performed and no runtime success is claimed in this stage.

## Next stage

Once an independent rebuild confirms this candidate and a hardware
transcript shows whether the 4 KiB arena lets `init_compiler()`
complete (and, if so, whatever boundary the existing telemetry exposes
next) or fails immediately (in which case the next stage must recover
startup memory rather than shrinking this arena further, per
reviews/100's own guidance), the following stage should implement the
smallest targeted change indicated by that evidence, without combining
it with any other reduction in the same implementation stage. If
`MICROPHP_RUNTIME_OK` is reached, the appropriate next stage is instead
to convert the proven feature selection into permanent, maintained
build configuration and retire the temporary `MICROPHP_DIAG_*` switches
and phase-marker patches.
