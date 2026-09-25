# Codex review: Stage 149 standard `url_scanner_ex` lifecycle omission

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `475fb45ee3b6da13072b1ef16841a7dea83c3067`

The new off-by-default `MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE` flag implements the requested complete lifecycle omission. Under the flag it replaces only `BASIC_MINIT_SUBMODULE(url_scanner_ex)` with the existing allocation-free heap report and skips the matching MSHUTDOWN, RINIT, and RSHUTDOWN calls. Each original call remains unchanged in its `#else` branch.

`ext/standard/url_scanner_ex.re`, its generated source/build entry, its header, the output functions, INI definitions, allocator, stack boundary, compiler-arena size, and other standard submodules are unchanged. Detailed standard-MINIT telemetry was removed again. No blocking issue was found.

## Independent clean build

I cloned the exact commit and pinned PHP 8.5.10 source into `/tmp/microphp-review-149`, reapplied all 43 patches, reran configuration with the requested eighteen quiet-candidate flags, and built the RP2350 firmware from scratch.

- build: successful
- active `MICROPHP_DIAG_*` definitions: exactly 18
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent
- `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,321,348` bytes
- ELF data: `0` bytes
- ELF BSS: `93,460` bytes
- ELF total: `2,414,808` bytes (`0x24d8d8`)
- UF2 size: `4,635,136` bytes
- undefined symbols: `0`
- focused `url_scanner_ex` skip marker: present exactly once
- all seven compact compiler markers: present exactly once each

Independent UF2 SHA-256:

`69be157d683599ff27ad0b86839c2000b956220d520d7dd8137bae19700ee647`

The section sizes and UF2 byte size match the implementation report exactly. Use the independent artifact and hash above for hardware validation.

## Next action

Use:

`/tmp/microphp-review-149/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the independent SHA-256 and load with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

The decisive expected sequence is:

- `standard MINIT: skipped url_scanner_ex (diagnostic)` with the break still near `0x2007E000`;
- approximately 8 KiB remaining through request startup;
- `MP:ZA:IC:B`;
- `MP:IC:ARENA` for the first time; and
- later compact markers through `MP:ZA:IC:A`, script evaluation, and ideally `MICROPHP_RUNTIME_OK`.

Do not combine this hardware evidence run with another source change.
