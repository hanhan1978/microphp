# Stage 93 Codex Review: Request-startup heap telemetry

Date: 2026-09-14

## Verdict

Accepted for hardware validation.

Commit `3d51d3d` implements the requested reversible, telemetry-only instrumentation of `php_request_startup()`. No blocking source, patch-order, or build defect was found.

## What was checked

- `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` is off by default.
- The patch adds entry, success, and catch markers plus before/after heap reports around all requested phases.
- Timeout markers identify the branch that executes.
- Response-header and output-buffer initialization are separately delimited.
- No original request-startup line is removed, reordered, skipped, or made conditional by this diagnostic.
- The existing module and standard-submodule diagnostics remain unchanged.
- All 32 patches apply cleanly with zero fuzz.
- `git show --check 3d51d3d` is clean.

## Independent build

A clean Docker build was performed from the pinned PHP 8.5 source using the nine previously accepted diagnostics plus:

`MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1`

The actual `main/main.c` compiler invocation contains all ten requested definitions. PHP's embed library and the Pico 2 W firmware linked successfully.

Independent ELF result, matching the Stage 93 report exactly:

- text: 2,348,108 bytes
- data: 0 bytes
- bss: 93,520 bytes
- total: 2,441,628 bytes

`arm-none-eabi-nm -u` reports no unresolved symbols. `__StackLimit`, `__wrap__sbrk`, `__wrap_malloc`, and `microphp_heap_report` are present.

Independent UF2 SHA-256:

`d3dd3a3b032f2038a9554854ac6ccf2f33c94b8a2e95554ff3a56a4ac51d11a1`

The Stage 93 report records `bb998c1155087305e83014277a49252fe3c86b8a06f4a5a6f590aaecc9077cfb`. The independently rebuilt ELF size is identical, while the UF2 hash differs. This is consistent with the recorded firmware reproducibility debt. Use the independently verified UF2 above for the hardware run.

## picotool status

USB-capable picotool v2.3.1 is now installed on the Ubuntu host as `/usr/local/bin/picotool`. The currently running Stage 89 firmware is already stopped inside request startup with no heap headroom and did not service either picotool's forced reboot request or the 1200-baud reset request. One physical BOOTSEL cycle is therefore still required to install this Stage 93 diagnostic build.

Do not treat that failed forced reboot as evidence that picotool integration is impossible. After the runtime can remain alive, test `picotool info -f` and `picotool load -f` again. If needed, explicitly enable the Pico SDK vendor reset interface in a separate, reviewed build-infrastructure stage.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from the earliest boot line through the terminal marker.

Confirm:

1. `request RINIT: entry` appears immediately after the embed RINIT announcement.
2. Record every before/after request-startup marker and heap reading in order.
3. Identify the first before marker without its matching after marker, or capture `request RINIT: zend_catch (failure)`.
4. If `request RINIT: success exit` appears, capture request-startup completion, embedded-script output, shutdown, and `MICROPHP_RUNTIME_OK` if reached.
5. Preserve the complete raw transcript under `reviews/` without making a runtime change in the same evidence commit.

The next implementation must target only the request-startup operation proven by that hardware transcript. If `MICROPHP_RUNTIME_OK` appears, stop feature reduction and move to permanent build configuration, diagnostic cleanup, repeatable release builds, and reliable picotool-based flashing.
