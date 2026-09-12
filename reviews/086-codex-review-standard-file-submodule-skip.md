# Stage 85 Codex Review: Standard file-submodule lifecycle omission

Date: 2026-09-12

## Verdict

Accepted for hardware validation.

Commit `054c295` implements the requested narrow, reversible omission of ext/standard's file-submodule lifecycle. No blocking source, patch-order, or build defect was found.

## What was checked

- `MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE` is off by default.
- The enabled path skips only `BASIC_MINIT_SUBMODULE(file)` and its matching `BASIC_MSHUTDOWN_SUBMODULE(file)`.
- Both lifecycle sites use the same switch.
- The MINIT path emits explicit before, skipped, and after markers; the MSHUTDOWN path emits an explicit skipped marker.
- The diagnostics-off branches retain the original lifecycle calls.
- `user_filters`, the curated function table, class registrations, URL wrappers, and all other standard submodules remain unchanged.
- All 30 patches apply cleanly with zero fuzz.
- `git show --check 054c295` is clean.

## Independent build

A clean Docker build was performed from the pinned PHP 8.5 source using the seven previously accepted diagnostics plus:

`MICROPHP_DIAG_SKIP_STANDARD_FILE_SUBMODULE=1`

The actual `basic_functions.c` compiler invocation contains all eight requested definitions. PHP's embed library and the Pico 2 W firmware linked successfully.

Independent ELF result, matching the Stage 85 report exactly:

- text: 2,348,220 bytes
- data: 0 bytes
- bss: 93,636 bytes
- total: 2,441,856 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`, `__wrap__sbrk`, `__wrap_malloc`, and `microphp_heap_report` are present.

Independent UF2 SHA-256:

`d7778e4cbdf53049121006e87251fb5e55fbfa43dff67777654ea128b5335a42`

The Stage 85 report records `28988527b8dc9e892f6fb0141a48b02669454e5eaa819b78a94e2a7e404a8b8e`. The independently rebuilt ELF size is identical, while the UF2 hash differs. This matches the project's already recorded firmware reproducibility debt. Use the independently verified UF2 above for the hardware run.

The first host-side attempt stopped before compilation because Ubuntu itself does not have `autoconf`; the prescribed Docker builder was then used successfully. This is an environment observation, not an implementation defect.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from the earliest available boot line through the terminal marker.

Confirm:

1. The `standard MINIT: skipped file (diagnostic)` marker appears.
2. The before/skipped/after file readings retain the 8,192 bytes that the prior hardware run consumed.
3. `user_filters` now completes or record its exact failure and allocation request.
4. Every following standard-MINIT step and heap delta is captured through standard MINIT completion or the next failure.
5. If standard MINIT completes, capture overall module startup, request startup, embedded-script output, and whether `MICROPHP_RUNTIME_OK` appears.
6. Preserve the raw transcript under `reviews/` without making another runtime change in the same evidence commit.

If a new boundary appears, the next implementation must target only the operation proven by this run. If `MICROPHP_RUNTIME_OK` appears, stop feature reduction and move to permanent build configuration, diagnostic cleanup, and a repeatable release build.
