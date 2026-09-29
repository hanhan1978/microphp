# Stage 185 (reviews/184 next stage) — tiny initial Zend VM-stack page diagnostic

Date: 2026-09-29

Status: `patches/051-tiny-vm-stack-diag.patch` (new, `php-src`) adds
`MICROPHP_DIAG_TINY_VM_STACK`, a new off-by-default diagnostic in
`Zend/zend_execute_API.c`'s `init_executor()`, given explicit
precedence over the existing `MICROPHP_DIAG_SMALL_VM_STACK` via an
`#if`/`#elif`/`#else` chain (the same pattern Stage 181 established for
the compiler arena): when defined, `init_executor()` calls
`zend_vm_stack_init_ex(1 * 1024)` (down from the 4 KiB diagnostic
request) regardless of `MICROPHP_DIAG_SMALL_VM_STACK`; the existing
4 KiB diagnostic path and the upstream default path
(`zend_vm_stack_init()`, no argument) are otherwise byte-for-byte
unchanged. The existing `MP:IE:VMSTACK` marker is reused; no new
marker was added. The candidate (all twenty-six Stage 181 flags —
including `MICROPHP_DIAG_SMALL_VM_STACK`, kept active so precedence is
tested explicitly — plus this new one, twenty-seven total) builds
cleanly with zero unresolved symbols; the ELF carries all twenty-seven
macros, and every previously-established marker remains present
exactly once. **Per reviews/184's explicit instruction, no hardware
flash was performed in this implementation stage.**

## Result

- `Zend/zend_execute_API.c`'s `init_executor()`:
  - The shared `extern void microphp_compact_marker(const char
    *marker);` declaration (already widened by patches/045 to cover
    `MICROPHP_DIAG_SMALL_VM_STACK` and `MICROPHP_DIAG_SMALL_OBJECT_STORE`)
    is widened again to also cover `MICROPHP_DIAG_TINY_VM_STACK`.
  - The existing `#ifdef MICROPHP_DIAG_SMALL_VM_STACK / #else / #endif`
    around VM-stack initialization is restructured into `#if
    defined(MICROPHP_DIAG_TINY_VM_STACK) / #elif
    defined(MICROPHP_DIAG_SMALL_VM_STACK) / #else / #endif`. The new
    first branch calls `zend_vm_stack_init_ex(1 * 1024);` followed by
    the existing `microphp_compact_marker("MP:IE:VMSTACK")` call. The
    second branch (`zend_vm_stack_init_ex(4 * 1024);` plus the same
    marker call) and the `#else` branch (`zend_vm_stack_init();`) are
    byte-for-byte unchanged from before this patch. No other statement
    in `init_executor()` is touched.
- All fifty-one patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-seven-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 181's hardware
  result (the improved compiler-arena growth leaving one 4 KiB page,
  then the VM-stack request exhausting it) and this stage, and its
  patch-count/list bullet updated from 50 to 51 patches (thirty-three
  temporary diagnostic patches, `patches/019`-`051`).

## Starting point

`reviews/182-...` (approval) accepted Stage 181 (the tiny initial
compiler arena, patches/050) for hardware validation.
`reviews/184-codex-review-stage-181-hardware.md` reported the real
hardware transcript (`reviews/183-stage-181-raw-serial.log`): MINIT
completed, RINIT entered `zend_activate()`, and `MP:IC:ARENA`,
`MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, and `MP:IC:EXIT` all
appeared — a clear improvement over Stage 177: the 1 KiB compiler
arena caused one 4 KiB heap growth instead of the former 8 KiB,
leaving one 4 KiB page free (break `0x2007f000`, 4,096 bytes
remaining) after `init_compiler()`. Execution reached
`zend_activate: before init_executor`, and the next event was `malloc
4096 failed to allocate memory` and panic; `MP:IE:VMSTACK`,
`MP:ZC:AST`, and `MICROPHP_RUNTIME_OK` did not appear.

Source localization in the review was unambiguous: under
`MICROPHP_DIAG_SMALL_VM_STACK`, `init_executor()` next calls
`zend_vm_stack_init_ex(4 * 1024)`, and the existing `MP:IE:VMSTACK`
marker is emitted only after that call returns, so the observed
4,096-byte failure before the marker matches that allocation exactly
— the remaining 4 KiB heap page cannot also satisfy a 4 KiB VM-stack
request once allocator bookkeeping is accounted for. reviews/184
directed a 1 KiB initial VM-stack page instead, which should fit
within the final 4 KiB heap page and may leave room inside it for the
already-reduced object store and later compiler data.

## Verification performed this stage

- Rebuilt the candidate (fifty-one patches applied, the twenty-six
  Stage 181 flags plus `MICROPHP_DIAG_TINY_VM_STACK`, via
  `MICROPHP_DIAG_CFLAGS`, with both `prepare-php` and the `php` build
  stage's `docker compose run` given `-e MICROPHP_DIAG_CFLAGS=...`
  explicitly) inside the pinned Docker builder image: the firmware
  link completed, and `arm-none-eabi-nm -u` on the final ELF reports
  **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly twenty-seven
  `-DMICROPHP_DIAG_*` definitions, including
  `-DMICROPHP_DIAG_TINY_VM_STACK=1` and
  `-DMICROPHP_DIAG_SMALL_VM_STACK=1` together (precedence tested
  explicitly, per reviews/184's instruction).
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol remains `0x4d` (77) bytes.
- Confirmed via `strings` on the final ELF that `"MP:IE:VMSTACK"`
  still appears **exactly once** — this stage introduces no new
  marker, reusing `MP:IE:VMSTACK` as instructed — and that all
  eighteen other previously-established markers remain present,
  nineteen `MP:*` strings total.
- FLASH `text` 2,321,060 bytes / `bss` 93,460 bytes (dec 2,414,520, hex
  `0x24d7b8`) — **identical** to Stage 181's own candidate, consistent
  with the smaller immediate constant (`1 * 1024` vs `4 * 1024`)
  producing no measurable code-size difference on this architecture.
- `microphp.uf2`: size `4,634,624` bytes (unchanged from Stage 181's);
  SHA-256 (64 hex characters, verified via `awk '{print length($1)}'`
  on the raw `sha256sum` output before transcribing):
  `ab43e8ceafb09d0f5b119d2ac19210179294e8b46ce76347db0a8afde5b09afd`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. The only change to previously existing behavior is that the
  second branch's condition changed from an unconditional `#ifdef` to
  an `#elif` guarded by the same macro, preserved verbatim, and the
  shared declaration's guard was widened (never narrowed) — when
  `MICROPHP_DIAG_TINY_VM_STACK` is undefined, this produces
  byte-for-byte identical preprocessor output to the prior
  patches/045 state for every previously possible combination of
  `MICROPHP_DIAG_SMALL_VM_STACK` and `MICROPHP_DIAG_SMALL_OBJECT_STORE`
  being defined or not. With all three undefined, this file is
  byte-for-byte identical to its pre-patches/051 state.

## Chosen change

`patches/051-tiny-vm-stack-diag.patch`, one file
(`Zend/zend_execute_API.c`): restructures the existing VM-stack
initialization `#ifdef`/`#else`/`#endif` into an
`#if`/`#elif`/`#else`/`#endif` chain with
`MICROPHP_DIAG_TINY_VM_STACK` taking precedence over
`MICROPHP_DIAG_SMALL_VM_STACK`, so a 1 KiB initial VM-stack page is
used whenever the new flag is set. Reuses the existing
`MP:IE:VMSTACK` marker; introduces no new reporter, no new marker, and
touches no other statement.

## Patch dependencies

Layered on top of `patches/001`-`050` (all kept active, unchanged).
Touches the same file and the same VM-stack-initialization statement
as `patches/044` and `patches/045` (`Zend/zend_execute_API.c`) —
confirmed by `patch --fuzz=0` applying all fifty-one patches cleanly
in sequence with no fuzz or offset warnings.

## Scope limits observed

Per reviews/184's explicit prohibitions: the 1 KiB compiler arena
(patches/050), object store, symbol table, AST arena (patches/049),
embedded script, heap boundary, linker layout, and module set are all
unmodified; no new marker was introduced. No hardware flash was
performed and no runtime success is claimed in this stage.

## Next stage

Per reviews/184's expected hardware discriminator: flash the
candidate UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged
serial reader already active, capture transcript, and confirm
`MP:IE:VMSTACK` appears. The 1 KiB request should fit within the final
4 KiB heap page and may leave enough space inside that page for the
already-reduced object store and later compiler data. If it still
fails, preserve the exact allocator request and boundary as the next
diagnostic evidence rather than combining additional reductions.
Continue through `MP:ZC:AST`, parsing, op-array construction,
execution, output, or the next exact failure. Full success requires
both `MICROPHP_RUNTIME_OK` and `MicroPHP: script executed
successfully.`.
