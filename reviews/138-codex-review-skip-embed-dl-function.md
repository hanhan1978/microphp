# Codex review: Stage 137 embed SAPI `dl()` omission

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `81d9ede4c0de81018ca277db54b9b78398febcc0`

The new off-by-default `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION` flag changes only the embed SAPI's `additional_functions` pointer. With the flag enabled it is set to `NULL`, so the generic PHP module-startup block naturally skips registration of the table whose only entry is `dl()`.

The original table assignment is preserved in the `#else` path. The generic registration block, the table declaration, and the `dl()` implementation source are unchanged. No other function, wrapper, module, finalization operation, allocator setting, stack limit, or compiler-arena size is changed.

The detailed post-MINIT telemetry flag is removed from this candidate after completing its purpose, which restores the quieter compact-marker path.

## Independent clean build

I cloned the exact commit recursively into `/tmp/microphp-review-137`, prepared the pinned PHP 8.5 source from scratch, applied all 41 patches, and built the RP2350 candidate with the requested sixteen flags.

- build: successful
- repository and prepared PHP tree: clean
- active `MICROPHP_DIAG_*` definitions: exactly 16
- `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`: absent
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,324,588` bytes
- ELF data: `0` bytes
- ELF BSS: `93,472` bytes
- ELF total: `2,418,060` bytes (`0x24e58c`)
- UF2 size: `4,641,792` bytes
- undefined symbols: `0`
- focused embed `dl()` omission string: present
- all seven compact compiler markers: present

Independent UF2 SHA-256:

`7b0cee072bce00ec97c6c017669c1cc0625b86b19c7a03561156148a1bafe3f6`

The linked size matches the implementation report exactly. Use the independent artifact and record this hash in the hardware report.

## Next action

Use this exact image:

`/tmp/microphp-review-137/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the SHA-256 above and load with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

The decisive checks are:

- `embed_init: skipped dl() additional function (diagnostic)` appears;
- module startup and request startup continue;
- `MP:IC:ARENA` appears for the first time, proving the unchanged 4 KiB compiler arena acquired the retained page;
- later compact markers reveal progress through compiler initialization;
- execution reaches `MP:ZA:IC:A`, PHP script evaluation, and ideally `MICROPHP_RUNTIME_OK`, or records the next exact allocation failure.

Do not combine the hardware evidence run with another source change or reduction.
