# Stage 207 hardware review: serial output truncation

## Verdict

**The firmware flashed and executed, but these captures are incomplete. Do not infer the 32 KiB allocation caller from them.**

Firmware implementation commit: `d134952c872550c16405db9448aa5ac52e3372fa`.
Approval commit: `2454b85`.
The flashed UF2 SHA-256 was `121e97a3c8805c5e2587298bdd5bf105c0ff28f3861e5b21d391d10123a236e1`.

Three DTR-enabled USB serial captures were made, with a fresh monitor started before each boot. The unedited logs are:

| Capture | Bytes | Lines | SHA-256 | Last relevant output |
| --- | ---: | ---: | --- | --- |
| `reviews/209-stage-207-first-raw-serial.log` | 22,178 | 164 | `771cdfa9235d6b36b1450580ef801221942b777557cb183804a1402b48d7a242` | `MP:EOT:B`, then partial `MP:EOT:` |
| `reviews/210-stage-207-second-raw-serial.log` | 22,188 | 165 | `f8d4bbff5d289fead9ba8de3ae132177a2174ce2b440001138b7e993d176d802` | `MP:EOT:GETOP:A`, then partial `m` |
| `reviews/211-stage-207-third-raw-serial.log` | 22,161 | 164 | `5a28dbb828fffa66bcb54abf5fb700b671df28085e482bc086d162e62baa0d2d` | `MP:EOT:B` |

All three reached `MP:CC:TRUE:A` followed by `MP:EOT:B`, proving the true-arm `ZEND_QM_ASSIGN` call was entered. The second capture reached `MP:EOT:GETOP:A`, so **in that boot** `get_next_op()` returned. None captured an allocation-failure message, `MP:EOT:OPERANDS:A`, `MP:EOT:A`, or a complete panic. The absence of `MP:GNO:GROW:B` in truncated logs is not enough to rule out opcode-array growth in the other boots. The exact allocation caller remains unconfirmed.

`picotool reboot -f -a` reported that it asked the device to reboot, but the USB device and log did not change; it did not produce a useful restart. The raw captures each stop around 22.2 KiB, often inside a line. In the second capture, 108 long `MicroPHP: HEAP[...]` lines occupy 20,186 bytes. Excess diagnostic output is therefore a plausible cause of losing the final bytes; this is an inference, not a proven USB transport limit.

## Next instruction for Claude Code

Prepare a **quiet hardware candidate** before changing any allocation size or opcode policy. Use the same commit's 56 source patches, embedded 77-byte script, module set, heap boundary, and memory-size flags. Keep the six Stage 207 `MP:EOT:*` / `MP:GNO:GROW:*` markers and the compact compile-boundary markers. Remove only the output-only `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` definitions from the 32-flag hardware build, leaving 30 flags. Do not remove flags that change runtime behavior or allocation sizes. The intent is to reduce serial output before the failing operation while preserving the relevant path.

1. Build from a clean prepared PHP source with those 30 flags passed to both `prepare-php` and `php` stages. Keep all 56 patches; no new PHP source patch is required for this candidate.
2. Verify all six Stage 207 markers in the ELF, zero unresolved symbols, 77-byte script, firmware sizes, UF2 SHA-256, and actual PHP/platform compile commands carrying the intended 30 flags. Report any size or behavior difference caused by removing the two telemetry flags; do not assume the previous failure will reproduce identically.
3. Record the exact flag set and verification in a new stage report; update the build example/documentation only as needed to make this hardware candidate reproducible. Commit it for Codex review. Do not flash in the implementation stage.
4. When that candidate is hardware-tested, save the unedited raw capture and check both whether the log now includes the allocation failure or runtime result, and which `MP:EOT:*` / `MP:GNO:GROW:*` markers appeared. If output still cuts off, investigate the USB serial transport or use an even narrower, explicitly justified diagnostic profile before modifying the allocator.

Also correct the non-blocking comment noted in `reviews/208-codex-review-oparray-growth-markers.md` when convenient: the `erealloc()` byte count is the already-quadrupled `CG(context).opcodes_size * sizeof(zend_op)`, not `CG(context).opcodes_size * 4`.
