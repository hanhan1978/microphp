# Codex review: Stage 133 extended post-MINIT telemetry

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `a7cd4b1d909231b246caed1fc5db03acfecd4eb7`

The patch extends the existing `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` flag across the seven operations in the remaining allocation window. It adds fourteen runtime report calls: before and after each operation or block. The two conditional blocks preserve their original conditions and additionally report whether the inner branch ran.

No startup operation is removed, reordered, or changed. No new diagnostic flag or functional omission is introduced.

The binary contains sixteen possible new marker strings because each conditional block has both `taken` and `skipped` result strings. Only one result from each pair executes, so the runtime sequence still contains fourteen new reports.

## Independent clean build

I cloned the exact commit recursively into `/tmp/microphp-review-133`, prepared the pinned PHP 8.5 source from scratch with the diagnostic flags already present, applied all 40 patches, and built the RP2350 candidate with the same sixteen flags as Stage 129.

- build: successful
- repository and prepared PHP tree: clean
- active `MICROPHP_DIAG_*` definitions: exactly 16
- ELF text: `2,326,380` bytes
- ELF data: `0` bytes
- ELF BSS: `93,472` bytes
- ELF total: `2,419,852` bytes (`0x24ec8c`)
- UF2 size: `4,645,376` bytes
- undefined symbols: `0`
- all sixteen possible detailed marker strings: present
- all seven compact compiler markers: present

Independent UF2 SHA-256:

`a5654ec4fe82d9fbd574f8e78e5109926c27ab4fc41d1db130b8192377db28b4`

The linked size matches the implementation report exactly and confirms this is the diagnostic candidate rather than the diagnostics-off baseline. Use the independent artifact and record this hash in the hardware report.

## Next action

Use this exact image:

`/tmp/microphp-review-133/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the SHA-256 above and load with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

Compare the new reports in execution order. The decisive result is the first operation whose before report has `brk=0x2007f000`, `sbrk_calls=43` and whose after report has `brk=0x20080000`, `sbrk_calls=44`. Record the `additional_functions` and Core-module branch outcomes and retain the later compact compiler result as a control.

Do not combine the hardware evidence run with another source change or feature omission.
