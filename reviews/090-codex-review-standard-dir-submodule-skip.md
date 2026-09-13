# Stage 89 Codex Review: Standard directory-submodule lifecycle omission

Date: 2026-09-13

## Verdict

Accepted for hardware validation.

Commit `3ac132a` implements the requested narrow, reversible omission of ext/standard's directory-submodule lifecycle. No blocking source, patch-order, or build defect was found.

## What was checked

- `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE` is off by default.
- The enabled path skips only `BASIC_MINIT_SUBMODULE(dir)` and its matching `BASIC_RINIT_SUBMODULE(dir)`.
- Both lifecycle sites use the same switch; no dir MSHUTDOWN or RSHUTDOWN hook exists.
- The MINIT path emits explicit before, skipped, and after markers; the RINIT path emits an explicit skipped marker.
- The diagnostics-off branches retain the original lifecycle calls.
- `user_streams`, the curated function table, class registrations, URL wrappers, and all other standard submodules remain unchanged.
- All 31 patches apply cleanly with zero fuzz.
- `git show --check 3ac132a` is clean.

## Independent build

A clean Docker build was performed from the pinned PHP 8.5 source using the eight previously accepted diagnostics plus:

`MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE=1`

The actual `basic_functions.c` compiler invocation contains all nine requested definitions. PHP's embed library and the Pico 2 W firmware linked successfully.

Independent ELF result, matching the Stage 89 report exactly:

- text: 2,346,900 bytes
- data: 0 bytes
- bss: 93,520 bytes
- total: 2,440,420 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`, `__wrap__sbrk`, `__wrap_malloc`, and `microphp_heap_report` are present.

Independent UF2 SHA-256:

`22695f42956e35f4825affa04a6529e2ec2b2043e8df7a0729333c7e0e46695d`

The Stage 89 report records `e114a3b9c4fd670fbd5bf4fc4e61daba0c41efc9350934008447144e727c601f`. The independently rebuilt ELF size is identical, while the UF2 hash differs. This is consistent with the project's recorded firmware reproducibility debt. Use the independently verified UF2 above for the hardware run.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from the earliest available boot line through the terminal marker.

Confirm:

1. The `standard MINIT: skipped dir (diagnostic)` marker appears and the before/skipped/after readings preserve the prior 4,096 bytes of headroom.
2. `user_streams`, the previous unmatched marker, now completes or its exact stopping behavior is captured.
3. Every following standard-MINIT step and heap delta is recorded through standard MINIT completion or the next boundary.
4. If standard MINIT completes, capture overall module startup, request startup, the `standard RINIT: skipped dir (diagnostic)` marker, embedded-script output, shutdown, and whether `MICROPHP_RUNTIME_OK` appears.
5. Preserve the raw transcript under `reviews/` without making another runtime change in the evidence commit.

If a new boundary appears, the next implementation must target only the operation proven by this run. If `MICROPHP_RUNTIME_OK` appears, stop feature reduction and move to permanent build configuration, diagnostic cleanup, and a repeatable release build.
