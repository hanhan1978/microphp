# Stage 173 (reviews/172 next stage) — minimal eval-script diagnostic

Date: 2026-09-28

Status: This stage adds **no new `php-src` patch** — per reviews/172's
explicit instruction, the diagnostic lives entirely in this project's
own platform code. `platform/pico/main_php.c` gains
`MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT`, an off-by-default diagnostic that
substitutes a short PHP script for the existing 700-byte validation
script, keeping the full original script byte-for-byte in `#else`.
Because this new flag has no effect in `php-src` at all,
`platform/pico/CMakeLists.txt` now also forwards the
`MICROPHP_DIAG_CFLAGS` environment variable (the same one
`scripts/build.sh`'s `prepare-php` stage already uses) into the
`microphp` platform target's own compile options, so a single build
invocation's flag set controls both halves of the build. The candidate
(all twenty-three Stage 169 flags plus this new one, twenty-four
total) builds cleanly with zero unresolved symbols; the linked
`MICROPHP_SCRIPT` symbol shrinks from 701 to 77 bytes, and every
previously-established marker remains present. **Per reviews/172's
explicit instruction, no hardware flash was performed in this
implementation stage.**

## Result

- `platform/pico/main_php.c`: the `static const char MICROPHP_SCRIPT[]`
  definition is wrapped in `#ifdef MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT /
  #else / #endif`. Under the diagnostic, it becomes
  `"echo (2 + 2 === 4) ? \"MICROPHP_RUNTIME_OK\\n\" :
  \"MICROPHP_RUNTIME_FAILED\\n\";\n"` — no `<?php` tag, since
  `zend_eval_string()` receives PHP source after the open-tag
  position. Under `#else`, the full existing 700-byte validation
  script (its own explanatory comment included) is byte-for-byte
  unchanged. The `zend_eval_string()` call itself, bailout handling,
  result handling, the shutdown path, and the success/failure messages
  in `main()` are all untouched.
- `platform/pico/CMakeLists.txt`: a new block, placed right after the
  `microphp` target's include directories, reads
  `$ENV{MICROPHP_DIAG_CFLAGS}` (if set), splits it with
  `separate_arguments(... UNIX_COMMAND ...)`, and applies it via
  `target_compile_options(microphp PRIVATE ...)`. Empty/unset
  reproduces the normal build exactly, matching every existing
  `MICROPHP_DIAG_*` flag's off-by-default contract. This is additive
  and does not touch any existing target, source list, include path,
  or the two pre-existing `target_compile_definitions` blocks.
- The `php-src` patch series is unmodified: still forty-eight patches
  (`patches/001`-`048`), no `patches/049` was created.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-four-flag combination (this single environment
  variable now drives both the `php-src` configure step and, via the
  new `CMakeLists.txt` forwarding, the platform target).
- `PORTING.md`'s changelog updated to narrate Stage 169's milestone
  hardware result (PHP module initialization and the complete
  request-startup path both succeeding for the first time) and this
  stage. The patch-count/list bullet is unchanged (still 48 patches),
  per reviews/172's explicit instruction that the patch count must
  remain 48.

## Starting point

`reviews/170-...` (approval) accepted Stage 169 (the lazy
`$_GET`/`$_POST`/`$_COOKIE`/`$_FILES` auto-global diagnostic,
patches/048) for hardware validation.
`reviews/172-codex-review-stage-169-hardware.md` reported the real
hardware transcript (`reviews/171-stage-169-raw-serial.log`): the
eager auto-global callback loop was skipped as intended, and the
transcript showed `MP:HE:ARGV`, `MP:HE:AG:B`, `MP:HE:AUTOGLOBALS`,
`request RINIT: after php_hash_environment`, `request RINIT: after
zend_activate_modules`, `request RINIT: success exit`, `embed_init:
RINIT done.`, and — for the first time — `PHP initialized; executing
embedded script.` Both PHP module initialization and the complete
request-startup path now succeed on the Pico 2 W. The failure then
moved to `malloc 720 failed to allocate memory`.

Source localization in the review found the linked `MICROPHP_SCRIPT`
symbol is `0x2bd` bytes (701 bytes including its terminating NUL), so
`strlen(MICROPHP_SCRIPT)` is 700. `zend_eval_string()` calls
`zend_eval_stringl()`, which (since `retval_ptr` is `NULL` here)
immediately executes `code_str = zend_string_init(str, str_len, 0)`
before `zend_compile_string()` is even called. On this 32-bit target
the `zend_string` header is 16 bytes, so header + 700 source bytes +
NUL is 717 bytes, rounded by the allocator to the observed 720-byte
request. The existing validation script is useful once basic execution
works, but its own source copy currently prevents observing even the
compiler entry — reviews/172 directed a short staged validation script
as the smallest reversible next step, explicitly requiring the full
existing script be preserved byte-for-byte in `#else` and that no
`php-src` patch be added.

## Verification performed this stage

- Rebuilt the candidate (forty-eight `php-src` patches, unchanged,
  the twenty-three Stage 169 flags plus
  `MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT`, via `MICROPHP_DIAG_CFLAGS`
  forwarded to both `prepare-php` and, through the new
  `CMakeLists.txt` block, the platform build) inside the pinned Docker
  builder image: the firmware link completed, and `arm-none-eabi-nm
  -u` on the final ELF reports **zero** unresolved symbols.
- Confirmed via `build/platform/compile_commands.json` that
  `main_php.c`'s actual compile command carries exactly the same
  twenty-four `-DMICROPHP_DIAG_*` definitions as the rest of the
  build, including `-DMICROPHP_DIAG_MINIMAL_EVAL_SCRIPT=1` — proving
  the new `CMakeLists.txt` forwarding mechanism works. (Ninja's default
  build-log output only prints short per-file status lines, not full
  compile commands, so `compile_commands.json` — already generated via
  the existing `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` — was used instead
  of grepping the build log.)
- Confirmed via `arm-none-eabi-nm --size-sort` that the linked
  `MICROPHP_SCRIPT` symbol is `0x4d` (77) bytes, down from `0x2bd`
  (701) bytes in the `#else`/Stage 169 build — consistent with the
  much shorter script literal.
- Confirmed all seven compact compiler markers (`MP:IC:ARENA`,
  `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`,
  `MP:ZA:IC:B`, `MP:ZA:IC:A`) and the prior executor/request markers
  (`MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, `MP:HE:ARGV`, `MP:HE:AG:B`,
  `MP:HE:AUTOGLOBALS`) remain present via `strings` on the final ELF —
  this stage adds no new marker, so the full established set is simply
  confirmed unchanged.
- FLASH `text` 2,320,972 bytes / `bss` 93,460 bytes (dec 2,414,432, hex
  `0x24d760`) — 640 bytes **smaller** than Stage 169's own candidate
  (2,321,612 bytes), consistent with the much shorter script literal
  and `--gc-sections` discarding whatever the removed 700-byte script's
  now-unreachable literal content occupied.
- `microphp.uf2`: size `4,634,624` bytes (1,024 bytes smaller than
  Stage 169's `4,635,648` — one fewer flash page, consistent with the
  size reduction); SHA-256 (64 hex characters, verified via `awk
  '{print length($1)}'` on the raw `sha256sum` output before
  transcribing): `46fe2984b6137c885d799963f9b246b69bd1d1eba14af9c427cc58b5c191f9bb`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. The `MICROPHP_SCRIPT` change is a pure `#ifdef`/`#else`/`#endif`
  wrap around the pre-existing definition, with that definition
  preserved verbatim in `#else`; the `CMakeLists.txt` addition is a
  pure conditional block that does nothing when `MICROPHP_DIAG_CFLAGS`
  is unset. With `MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT` undefined and
  `MICROPHP_DIAG_CFLAGS` unset, both files reproduce the exact prior
  build.

## Chosen change

Two files, no `php-src` patch: `platform/pico/main_php.c` wraps
`MICROPHP_SCRIPT`'s definition so the diagnostic build uses a short
script proving parsing, bytecode execution, arithmetic, strict
comparison, conditional selection, string output, and the
success/failure distinction, while `#else` reproduces the full
700-byte validation script byte-for-byte; `platform/pico/CMakeLists.txt`
gains a small conditional block forwarding `MICROPHP_DIAG_CFLAGS` into
the platform target's compile options, enabling platform-only
diagnostics like this one to share the same build-flag convention as
every `php-src` diagnostic.

## Patch dependencies

None (no `php-src` patch added or modified). The `php-src` side of the
candidate is Stage 169's unmodified 48-patch series
(`patches/001`-`048`).

## Scope limits observed

Per reviews/172's explicit prohibitions: the `zend_eval_string()` call,
bailout handling, result handling, the shutdown path, and the
success/failure messages are unchanged; no Zend string allocation,
compiler data structure, arena, VM stack, object store, symbol table,
allocator behavior, or stack boundary is modified; the patch count
remains 48. No hardware flash was performed and no runtime success is
claimed in this stage.

## Next stage

Per reviews/172's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture transcript, and confirm the run again
reaches `PHP initialized; executing embedded script.` without a
720-byte allocation. Continue recording through compilation and
execution. Success requires both `MICROPHP_RUNTIME_OK` and `MicroPHP:
script executed successfully.`. Preserve any allocation failure,
bailout, compile failure, shutdown output, or new last boundary
exactly. Do not combine this with another memory change.
