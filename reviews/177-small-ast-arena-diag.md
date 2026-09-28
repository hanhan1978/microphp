# Stage 177 (reviews/176 next stage) — small initial Zend AST arena diagnostic

Date: 2026-09-28

Status: `patches/049-small-ast-arena-diag.patch` (new, `php-src`) adds
`MICROPHP_DIAG_SMALL_AST_ARENA`, a new off-by-default diagnostic that
replaces both `CG(ast_arena) = zend_arena_create(1024 * 32)` calls —
in `zend_compile()` and in `zend_compile_string_to_ast()`, both in
`Zend/zend_language_scanner.l` — with `zend_arena_create(1024)`,
preserving each original 32 KiB call byte-for-byte in its `#else`
path, plus one allocation-free compact marker, `MP:ZC:AST`,
immediately after `zend_compile()`'s AST arena succeeds. **Only the
`.l` source is patched**: `Zend/zend_language_scanner.c` is not
tracked by `php-src`'s own Git tree (confirmed via `git -C php-src
ls-files`) — it is `buildconf`'s re2c-generated artifact, regenerated
fresh from the `.l` source by this project's own `prepare-php` step
every time, after patches are applied, so patching the `.l` source
alone is both necessary and sufficient; this was verified directly
this stage (see below). The candidate (all twenty-four Stage 173 flags
plus this new one, twenty-five total) builds cleanly with zero
unresolved symbols; the ELF carries all twenty-five macros, `MP:ZC:AST`
exactly once, and every previously-established marker. **Per
reviews/176's explicit instruction, no hardware flash was performed in
this implementation stage.**

## Result

- `Zend/zend_language_scanner.l`, at each of the two call sites:
  - `zend_compile()`'s `CG(ast_arena) = zend_arena_create(1024 * 32);`
    statement is wrapped in `#ifdef MICROPHP_DIAG_SMALL_AST_ARENA /
    #else / #endif`. Under the diagnostic, a local `extern void
    microphp_compact_marker(const char *marker);` declaration (this
    file had no prior declaration of it) is followed by
    `CG(ast_arena) = zend_arena_create(1024);` and one
    `microphp_compact_marker("MP:ZC:AST")` call; under `#else`, the
    original 32 KiB call is byte-for-byte unchanged.
  - `zend_compile_string_to_ast()`'s identical statement is wrapped
    the same way, but with no marker call under the diagnostic (per
    reviews/176: unnecessary, since this entry point is not on this
    project's `zend_eval_string()` validation path); under `#else`,
    the original 32 KiB call is byte-for-byte unchanged.
- All forty-nine patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- Confirmed this stage that `Zend/zend_language_scanner.c` does not
  exist immediately after `prepare-php` (it is not generated until the
  `php` build stage's `make` step invokes `buildconf`'s re2c rule), and
  that the regenerated `.c` produced during this stage's build
  correctly contains the patched `.l` content (`grep -c
  MICROPHP_DIAG_SMALL_AST_ARENA` and `grep -c MP:ZC:AST` both find
  matches in the freshly generated file).
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-five-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 173's hardware
  result (the 77-byte script succeeding, entering compilation, and
  hitting the AST arena) and this stage, and its patch-count/list
  bullet updated from 48 to 49 patches (thirty-one temporary
  diagnostic patches, `patches/019`-`049`).

## Starting point

`reviews/174-...` (approval) accepted Stage 173 (the minimal
eval-script platform diagnostic, no `php-src` patch) for hardware
validation. `reviews/176-codex-review-stage-173-hardware.md` reported
the real hardware transcript (`reviews/175-stage-173-raw-serial.log`):
PHP initialization and request initialization again completed, and the
former 720-byte source-copy failure was gone, proving the shortened
77-byte script was selected and copied. The new failure occurred after
entry into the compilation path, before script output: `malloc 32768
failed to allocate memory`.

Source localization in the review traced this to `zend_compile_string()`
calling `zend_compile(ZEND_EVAL_CODE)`; at the start of `zend_compile()`
in `Zend/zend_language_scanner.l`, the exact unconditional allocation
is `CG(ast_arena) = zend_arena_create(1024 * 32)`, exactly matching the
observed failure. This AST arena is distinct from the already-reduced
4 KiB `CG(arena)` `init_compiler()` creates (Stage 101). The same
32 KiB call also appears in the separate `zend_compile_string_to_ast()`
entry point, in the same file. Zend's normal arena allocation path
grows by linking another arena block when the current block cannot
satisfy an AST allocation, so 32 KiB is an initial growth quantum, not
a semantic maximum.

## Verification performed this stage

- Rebuilt the candidate (forty-nine patches applied, the twenty-four
  Stage 173 flags plus `MICROPHP_DIAG_SMALL_AST_ARENA`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- One build-process error was caught and corrected during this stage:
  an initial rebuild of the `php` stage omitted
  `-e MICROPHP_DIAG_CFLAGS=...` from the `docker compose run`
  invocation (unlike the `prepare-php` step, which had it). Because
  `main_php.c`'s diagnostic flags are picked up at CMake configure
  time from the live environment (Stage 173's forwarding mechanism),
  that run silently built with the full 700-byte script and without
  `MP:ZC:AST` even compiled in for the platform target, while
  `php-src`'s own flags (baked into its Makefile at `prepare-php`
  time) were unaffected. This was caught by checking the linked
  `MICROPHP_SCRIPT` symbol size before treating the build as this
  stage's result; the `php` stage was re-run with
  `MICROPHP_DIAG_CFLAGS` set, producing the sizes and hashes reported
  below.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly twenty-five
  `-DMICROPHP_DIAG_*` definitions, including
  `-DMICROPHP_DIAG_SMALL_AST_ARENA=1`.
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol is `0x4d` (77) bytes, matching Stage 173's
  candidate (confirming the minimal-script diagnostic is still active
  and unaffected by this stage's change).
- Confirmed via `strings` on the final ELF that `"MP:ZC:AST"` appears
  **exactly once**, alongside all eighteen previously-established
  markers (the seven compact compiler markers, `MP:IE:VMSTACK`,
  `MP:IE:OBJSTORE`, `MP:HE:ARGV`, `MP:HE:AG:B`, `MP:AG:B`, `MP:AG:A`,
  `MP:AG:G:B`, `MP:AG:G:ARR`, `MP:AG:G:UP:B`, `MP:AG:G:UP:A`, and
  `MP:HE:AUTOGLOBALS`) — nineteen `MP:*` strings total.
- FLASH `text` 2,321,068 bytes / `bss` 93,460 bytes (dec 2,414,528, hex
  `0x24d7c0`) — 96 bytes larger than Stage 173's own candidate
  (2,320,972 bytes), consistent with one new extern declaration, one
  new marker call, and its short string.
- `microphp.uf2`: size `4,634,624` bytes (unchanged from Stage 173's,
  consistent with the small size delta not crossing a flash-page
  boundary); SHA-256 (64 hex characters, verified via `awk '{print
  length($1)}'` on the raw `sha256sum` output before transcribing):
  `1c78edec1bcea9e2b8f9322c6075c9e48b84a76e688bfbcd35adad545e9e3ca0`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. Both touched call sites in `patches/049`'s diff are pure
  `#ifdef`/`#else`/`#endif` wraps around one pre-existing statement
  each, with that statement preserved verbatim in `#else`. With
  `MICROPHP_DIAG_SMALL_AST_ARENA` undefined, this file is
  byte-for-byte identical to its pre-patches/049 state.

## Chosen change

`patches/049-small-ast-arena-diag.patch`, one file
(`Zend/zend_language_scanner.l`): wraps both `zend_arena_create(1024 *
32)` calls so the diagnostic build reduces each to `1024`, with the
first also emitting one `MP:ZC:AST` marker, while `#else` reproduces
each original call byte-for-byte. Reuses the existing
`microphp_compact_marker()` facility; introduces no new reporter.
`Zend/zend_language_scanner.c` is not patched — it is not part of
`php-src`'s Git tree and is regenerated fresh from this `.l` file by
`buildconf` on every build.

## Patch dependencies

Layered on top of `patches/001`-`048` (all kept active, unchanged).
First patch to touch `Zend/zend_language_scanner.l` — confirmed by
`patch --fuzz=0` applying all forty-nine patches cleanly in sequence
with no fuzz or offset warnings.

## Scope limits observed

Per reviews/176's explicit prohibitions: `zend_arena_create()` itself,
`zend_arena_alloc()`, arena growth and destruction, AST nodes,
parser/scanner logic, the 4 KiB compiler arena, the source script, the
VM stack, allocator behavior, and the stack boundary are all
unmodified. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/176's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture transcript, and confirm the run again
reaches script execution and then emits `MP:ZC:AST`. Its appearance
proves the initial 1 KiB AST arena succeeded. Continue recording
through parsing, op-array creation, bytecode execution, runtime
output, or the next exact failure. Full success still requires both
`MICROPHP_RUNTIME_OK` and `MicroPHP: script executed successfully.`.
Do not combine another memory change.
