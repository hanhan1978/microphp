# Codex review: Stage 121 standard HTTP URL-wrapper omission

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `b275e06ca8d1869492f7c8dc45f859a9096bb226`

The new off-by-default `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER` diagnostic follows the Stage 117 hardware evidence and the direction in `reviews/120`.

When enabled, it skips only the standard extension's `http` URL-wrapper registration during MINIT and its matching unregister operation during MSHUTDOWN. Both lifecycle sites use the same macro. The HTTP stream implementation remains compiled. No other wrapper, module, function, allocator setting, stack limit, or compiler-arena size is changed.

The focused MINIT and MSHUTDOWN skip markers reuse the existing allocation-free heap reporter. With the flag absent, the original register and unregister calls remain active.

## Independent clean build

I cloned the exact commit recursively into `/tmp/microphp-review-121`, prepared the pinned PHP 8.5 source from scratch, applied all 37 patches, and built the RP2350 candidate with the requested quiet fourteen-flag configuration.

- build: successful
- repository and prepared PHP tree: clean
- active `MICROPHP_DIAG_*` definitions: exactly 14
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,346,708` bytes
- ELF data: `0` bytes
- ELF BSS: `93,516` bytes
- ELF total: `2,440,224` bytes (`0x253c20`)
- UF2 size: `4,685,824` bytes
- undefined symbols: `0`
- required heap and compact-marker symbols: present
- HTTP MINIT and MSHUTDOWN skip strings: present
- all seven compact compiler markers: present

Independent UF2 SHA-256:

`a518685bc8b3d743caa1c167d77392e15234828a85e91da26591e0c69f610588`

The linked size matches the implementation report exactly. The UF2 hash differs from the implementation-stage build, consistent with the repository's known binary reproducibility debt. Use the independent artifact and record this hash in the hardware report.

## Next action

Use this exact image:

`/tmp/microphp-review-121/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the SHA-256 above and load the image with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the unedited transcript under the next review number.

The decisive acceptance criteria are:

- `standard MINIT: skipped url_stream_wrapper http (diagnostic)` appears;
- standard MINIT and request startup continue;
- `MP:IC:ARENA` appears for the first time, proving that the unchanged 4 KiB compiler arena acquired the recovered page;
- the later `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, and `MP:ZA:IC:A` markers identify subsequent progress;
- the log is followed through script evaluation and `MICROPHP_RUNTIME_OK`, or through the next exact allocation or panic boundary.

Do not change source or combine another reduction during this hardware evidence run.
