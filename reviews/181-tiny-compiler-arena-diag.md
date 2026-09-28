# Stage 181 (reviews/180 next stage) — tiny initial Zend compiler arena diagnostic

Date: 2026-09-29

Status: `patches/050-tiny-compiler-arena-diag.patch` (new, `php-src`)
adds `MICROPHP_DIAG_TINY_COMPILER_ARENA`, a new off-by-default
diagnostic in `Zend/zend_compile.c`'s `init_compiler()`, given
explicit precedence over the existing `MICROPHP_DIAG_SMALL_COMPILER_ARENA`
via an `#if`/`#elif`/`#else` chain: when defined, `CG(arena)` becomes
`zend_arena_create(1024)` (down from the 4 KiB diagnostic path)
regardless of `MICROPHP_DIAG_SMALL_COMPILER_ARENA`; the existing 4 KiB
diagnostic path and the original 64 KiB stock path are otherwise
byte-for-byte unchanged, reached under exactly the same conditions as
before whenever the new flag is undefined. The existing `MP:IC:ARENA`
marker is reused; no new marker was added. The candidate (all
twenty-five Stage 177 flags — including `MICROPHP_DIAG_SMALL_COMPILER_ARENA`,
kept active so precedence is tested explicitly — plus this new one,
twenty-six total) builds cleanly with zero unresolved symbols; the ELF
carries all twenty-six macros, and every previously-established marker
remains present exactly once. **Per reviews/180's explicit instruction,
no hardware flash was performed in this implementation stage.**

## Result

- `Zend/zend_compile.c`'s `init_compiler()`: the existing `#ifdef
  MICROPHP_DIAG_SMALL_COMPILER_ARENA / #else / #endif` around
  `CG(arena)`'s creation is restructured into `#if
  defined(MICROPHP_DIAG_TINY_COMPILER_ARENA) / #elif
  defined(MICROPHP_DIAG_SMALL_COMPILER_ARENA) / #else / #endif`. The
  new first branch sets `CG(arena) = zend_arena_create(1024);`. The
  second branch (`CG(arena) = zend_arena_create(4 * 1024);`) and the
  `#else` branch (`CG(arena) = zend_arena_create(64 * 1024);`) are
  byte-for-byte unchanged from before this patch. No other statement
  in `init_compiler()` is touched.
- All fifty patches apply cleanly to a clean checkout of the pinned
  `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-six-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 177's hardware
  result (the new AST arena itself failing, with heap evidence
  explaining why) and this stage, and its patch-count/list bullet
  updated from 49 to 50 patches (thirty-two temporary diagnostic
  patches, `patches/019`-`050`).

## Starting point

`reviews/178-...` (approval) accepted Stage 177 (the small initial AST
arena, patches/049) for hardware validation.
`reviews/180-codex-review-stage-177-hardware.md` reported the real
hardware transcript (`reviews/179-stage-177-raw-serial.log`): PHP
initialization and request initialization again succeeded. Script
compilation then produced `malloc 1024 failed to allocate memory` and
panicked; `MP:ZC:AST` did not appear, so the failure was the new
`zend_arena_create(1024)` AST arena's own creation, before parsing.

Heap evidence in the review showed the break was `0x2007e000` (8,192
bytes to the configured stack limit) before `init_compiler()`, but the
existing `MICROPHP_DIAG_SMALL_COMPILER_ARENA` diagnostic requests
4 KiB for `CG(arena)`, which, including allocator metadata, does not
fit in one 4 KiB lower-level growth unit — the Pico heap instead grows
by 8,192 bytes (`last_sbrk_incr=8192`, `brk=0x20080000`,
`remaining_to_stack_limit=0`), consuming the final block before the
AST arena ever runs. The compiler arena already uses Zend's
linked-block growth path, so reviews/180 identified reducing its
initial quantum further, to 1 KiB (which should fit within one 4 KiB
lower-level growth unit), as the appropriate next isolated change —
leaving roughly 4 KiB free for the AST arena and op-array work, rather
than shrinking the AST arena itself below 1 KiB, which would only work
around the symptom.

## Verification performed this stage

- Rebuilt the candidate (fifty patches applied, the twenty-five
  Stage 177 flags plus `MICROPHP_DIAG_TINY_COMPILER_ARENA`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time, and the `php` build stage's `docker
  compose run` also given `-e MICROPHP_DIAG_CFLAGS=...` explicitly —
  learned the hard way in reviews/177's stage after that step was
  omitted once) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly twenty-six
  `-DMICROPHP_DIAG_*` definitions, including
  `-DMICROPHP_DIAG_TINY_COMPILER_ARENA=1` and
  `-DMICROPHP_DIAG_SMALL_COMPILER_ARENA=1` together (precedence tested
  explicitly, per reviews/180's instruction).
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes, matching
  Stage 173/177's candidates (confirming the minimal-script diagnostic
  is unaffected).
- Confirmed via `strings` on the final ELF that `"MP:IC:ARENA"` and
  `"MP:ZC:AST"` each still appear **exactly once** — this stage
  introduces no new marker, reusing `MP:IC:ARENA` as instructed — and
  that all seventeen other previously-established markers remain
  present, nineteen `MP:*` strings total.
- FLASH `text` 2,321,060 bytes / `bss` 93,460 bytes (dec 2,414,520, hex
  `0x24d7b8`) — 8 bytes smaller than Stage 177's own candidate
  (2,321,068 bytes), consistent with the smaller immediate constant
  (`1024` vs `4 * 1024`) needing marginally fewer instruction bytes to
  materialize on this architecture, with no other code-size effect.
- `microphp.uf2`: size `4,634,624` bytes (unchanged from Stage 177's,
  consistent with the negligible size delta not crossing a flash-page
  boundary); SHA-256 (64 hex characters, verified via `awk '{print
  length($1)}'` on the raw `sha256sum` output before transcribing):
  `a7cb02fb4119197a223f5db915180110763eed9ee6cde94c5ce520954ccdd688`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. The only change to previously existing behavior is that the
  second branch's condition changed from an unconditional `#ifdef` to
  an `#elif` guarded by the same macro, preserved verbatim — when
  `MICROPHP_DIAG_TINY_COMPILER_ARENA` is undefined, this produces
  byte-for-byte identical preprocessor output to the prior
  patches/034 state for every previously possible combination of
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA` being defined or not. With all
  three of `MICROPHP_DIAG_TINY_COMPILER_ARENA`,
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA`, and
  `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS` undefined, this file
  is byte-for-byte identical to its pre-patches/050 state.

## Chosen change

`patches/050-tiny-compiler-arena-diag.patch`, one file
(`Zend/zend_compile.c`): restructures the existing `CG(arena)`
`#ifdef`/`#else`/`#endif` into an `#if`/`#elif`/`#else`/`#endif` chain
with `MICROPHP_DIAG_TINY_COMPILER_ARENA` taking precedence over
`MICROPHP_DIAG_SMALL_COMPILER_ARENA`, so a 1 KiB initial arena is used
whenever the new flag is set. Reuses the existing `MP:IC:ARENA`
marker; introduces no new reporter, no new marker, and touches no
other statement.

## Patch dependencies

Layered on top of `patches/001`-`049` (all kept active, unchanged).
Touches the same file and the same `CG(arena)` statement as
`patches/034` and `patches/035`
(`Zend/zend_compile.c`) — confirmed by `patch --fuzz=0` applying all
fifty patches cleanly in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/180's explicit prohibitions: `zend_arena_create()` itself,
arena allocation/growth/destruction, the 1 KiB AST arena (patches/049),
parser/compiler structures, the source script, the VM stack, allocator
behavior, and the stack boundary are all unmodified; no new marker was
introduced. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/180's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture transcript, and confirm `MP:IC:ARENA`
appears while leaving measurable space below `0x20080000` after
`init_compiler()`. It should then reach script compilation and emit
`MP:ZC:AST`. Continue through parsing, op-array construction,
execution, output, or the next exact failure. Full success requires
both `MICROPHP_RUNTIME_OK` and `MicroPHP: script executed
successfully.`. Do not combine another memory change.
