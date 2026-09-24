# Codex review: Stage 129 post-MINIT heap telemetry

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `4c122ccd95f1bf73f9d8b922d6d2190ff882d5ef`

The new off-by-default `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` diagnostic adds seven focused heap reports across `php_module_startup()` and `php_embed_init()`. The reports cover the previously unmeasured interval between completion of standard MINIT and entry into `php_request_startup()`.

The patch only adds guarded reports. It does not skip, reorder, or modify any startup operation, allocator setting, stack limit, wrapper selection, or compiler-arena size.

The Stage 129 report contains one harmless prose-count error: it says `main/main.c` has four new calls, while the patch and the report's own complete marker list correctly show five in `main/main.c` plus two in `php_embed.c`, seven total. The code itself is correct.

## Independent clean build

I cloned the exact commit recursively into `/tmp/microphp-review-129`, prepared the pinned PHP 8.5 source from scratch, applied all 39 patches, and built the RP2350 candidate with the requested sixteen flags.

- build: successful
- repository and prepared PHP tree: clean
- active `MICROPHP_DIAG_*` definitions: exactly 16
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,325,396` bytes
- ELF data: `0` bytes
- ELF BSS: `93,472` bytes
- ELF total: `2,418,868` bytes (`0x24e8b4`)
- UF2 size: `4,643,328` bytes
- undefined symbols: `0`
- all seven new post-MINIT marker strings: present
- all seven compact compiler markers: present

Independent UF2 SHA-256:

`f8b1a8833731107ca461a8fb1c3d7b8b1918ab51dd101ead7eaff1427ce758b4`

The linked size matches the implementation report exactly. Use the independent artifact and record this hash in the hardware report.

## Next action

Use this exact image:

`/tmp/microphp-review-129/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the SHA-256 above and load with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

Compare the seven new reports in execution order. The decisive result is the first adjacent boundary where `brk` changes from `0x2007f000` to `0x20080000` and `sbrk_calls` changes from 43 to 44. Preserve the later compact compiler markers as a control.

Do not combine the hardware evidence run with another source change or feature omission.
