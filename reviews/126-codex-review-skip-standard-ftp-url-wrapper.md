# Codex review: Stage 125 standard FTP URL-wrapper omission

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `16296e9a2e2a0bd03b65227e5f0252061893c019`

The new off-by-default `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER` diagnostic follows the Stage 121 hardware result and `reviews/124`.

When enabled, it skips only the FTP URL-wrapper registration during standard MINIT and the matching unregister operation during MSHUTDOWN. Both lifecycle sites use the same flag. The existing HTTP-wrapper omission remains independent and unchanged. The `php`, `file`, and `data` wrappers remain registered, and the 4 KiB compiler arena and allocator configuration are unchanged.

The FTP and HTTP source files are still compiled. With both wrapper structures unreachable, section garbage collection removes their unused linked implementation. This explains the measured Flash and BSS reduction and does not represent an additional source-level omission.

## Independent clean build

I cloned the exact commit recursively into `/tmp/microphp-review-125`, prepared the pinned PHP 8.5 source from scratch, applied all 38 patches, and built the RP2350 candidate with the requested fifteen flags.

- build: successful
- repository and prepared PHP tree: clean
- active `MICROPHP_DIAG_*` definitions: exactly 15
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,324,940` bytes
- ELF data: `0` bytes
- ELF BSS: `93,472` bytes
- ELF total: `2,418,412` bytes (`0x24e6ec`)
- UF2 size: `4,642,304` bytes
- undefined symbols: `0`
- required heap and compact-marker symbols: present
- HTTP and FTP MINIT/MSHUTDOWN skip strings: all four present
- all seven compact compiler markers: present

Independent UF2 SHA-256:

`9ba8aa4f0bc4ac42abd60165e62978f6362f7d96a6d7cb89e1a5e38aeb67010e`

The linked size matches the implementation report exactly. Use the independent artifact and record this hash in the hardware report.

## Next action

Use this exact image:

`/tmp/microphp-review-125/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the SHA-256 above and load with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

The decisive checks are:

- both HTTP and FTP MINIT skip markers appear with the final 4 KiB page still free;
- standard MINIT and request startup continue;
- `MP:IC:ARENA` appears for the first time;
- later compact markers show how far compiler initialization proceeds;
- execution reaches `MP:ZA:IC:A`, script evaluation, and ideally `MICROPHP_RUNTIME_OK`, or records the next exact failure.

Do not combine the hardware evidence capture with another source change or memory reduction.
