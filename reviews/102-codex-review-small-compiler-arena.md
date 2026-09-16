# Stage 101 Codex Review: small compiler arena diagnostic

Date: 2026-09-16

## Verdict

Accepted for hardware validation.

Commit `289ccaa` implements the requested single-variable experiment. Under
`MICROPHP_DIAG_SMALL_COMPILER_ARENA`, only `init_compiler()`'s initial arena
allocation changes from 64 KiB to 4 KiB. No blocking source, patch-order, or
build defect was found.

## What was checked

- `MICROPHP_DIAG_SMALL_COMPILER_ARENA` is off by default.
- The diagnostic path calls `zend_arena_create(4 * 1024)`.
- The diagnostics-off path retains the literal upstream
  `zend_arena_create(64 * 1024)` call.
- No other statement in `init_compiler()` is changed.
- `zend_arena_create()` and generic arena growth behavior are unchanged.
- Both 32 KiB AST-arena call sites in `Zend/zend_language_scanner.c` are
  unchanged.
- All 34 patches apply cleanly, `git show --check 289ccaa` is clean, and the
  generated PHP source passes `git diff --check`.

## Independent build

A clean checkout of commit `289ccaa` and the pinned PHP 8.5 submodule was built
inside the project container with all eleven previously accepted diagnostics
plus `MICROPHP_DIAG_SMALL_COMPILER_ARENA=1`.

The actual `Zend/zend_compile.c` compiler invocation contains all twelve
requested definitions. PHP's static embed library and the Pico 2 W firmware
linked successfully.

Independent ELF result, exactly matching the Stage 101 report:

- text: 2,348,996 bytes
- data: 0 bytes
- bss: 93,520 bytes
- total: 2,442,516 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`,
`__wrap__sbrk`, `__wrap_malloc`, and `microphp_heap_report` are present.

Independent UF2 SHA-256:

`e454fd5e89b055df5f6dfadc82906a4804f8c70e2d7ce6db25799ad14ad4376a`

The Stage 101 report records
`60c7a62690c15c4d078ada3c3c87f381362e4c6e0e03bc47ea9576ecb5822cb4`.
The independently rebuilt ELF size is identical while the UF2 hash differs,
consistent with the project's recorded build-reproducibility debt. Use the
independently verified UF2 at
`/tmp/microphp-review-101/build/platform/microphp.uf2` for hardware validation.

## Next instruction: hardware validation

Put the Raspberry Pi Pico 2 W into BOOTSEL mode. Before rebooting it, establish
a privileged serial reader for `/dev/ttyACM0` so the earliest output is not
lost. Load the independently built Stage 101 UF2 with picotool, reboot into
application mode, and preserve the complete raw transcript under `reviews/`.

Confirm:

1. Execution reaches `zend_activate: before init_compiler`.
2. If `malloc 4096 failed` immediately follows, the experiment failed; do not
   shrink the compiler arena further. The next implementation must recover
   persistent startup memory.
3. If `zend_activate: after init_compiler` appears, record every subsequent
   activation and request-startup marker through the first unmatched phase.
4. Pay particular attention to `init_executor()` and `startup_scanner()`; the
   latter has a separate upstream 32 KiB AST arena that this stage deliberately
   did not change.
5. If `MICROPHP_RUNTIME_OK` appears, preserve the full successful transcript
   and stop adding reduction diagnostics.
6. Do not combine the hardware-evidence commit with a source change.

The next implementation must respond only to the boundary proven by this
hardware transcript.
