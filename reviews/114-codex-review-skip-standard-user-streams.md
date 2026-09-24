# Codex review: Stage 113 standard `user_streams` MINIT omission

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `678ea0b6ac976cc8542d5b213b139e61463ee410`

Stage 109 proved that the 4 KiB compiler arena allocation itself failed: the final 4 KiB SRAM page had already been consumed during standard-module startup. Stage 113 makes one narrow, reversible change: with `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1`, it skips only `BASIC_MINIT_SUBMODULE(user_streams)` and emits a heap report identifying that omission.

This is an appropriate diagnostic step. The active curated standard function table exposes only `count` and `strtoupper`; it does not expose the user-stream wrapper registration functions. The userspace stream source remains compiled, and the default build behavior is unchanged when the new flag is absent.

## Independent build verification

I performed a clean recursive clone at `/tmp/microphp-review-113`, checked out the exact commit above, and rebuilt from the PHP preparation step with the quiet Stage 109 configuration plus the new omission flag.

- build: successful
- target: RP2350 / Pico 2 W
- active `MICROPHP_DIAG_*` definitions: exactly 13
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent as required
- ELF text: `2,346,652` bytes
- ELF data: `0` bytes
- ELF BSS: `93,516` bytes
- ELF total: `2,440,168` bytes (`0x253be8`)
- UF2 size: `4,685,824` bytes
- independent UF2 SHA-256: `8c59b91751d90432c826bbc17ae5a6e1ef411845dbc5ff937307877c2f72a11a`
- undefined symbols: `0`

Required symbols are present: `__StackLimit`, `__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, and `microphp_compact_marker`.

The resulting image contains both the new `standard MINIT: skipped user_streams (diagnostic)` message and the compact compiler markers `MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, and `MP:IC:EXIT`.

## Direction for the next step

Use this independently built image for the next device run:

`/tmp/microphp-review-113/build/platform/microphp.uf2`

1. Put the Pico 2 W into BOOTSEL mode.
2. Load the exact UF2 above with `picotool`.
3. Open the serial device before rebooting so early startup output is not lost.
4. Capture at least 180 seconds of raw serial output and preserve it as the next numbered review artifact.
5. Record the loaded UF2 SHA-256 in the hardware report.

The decisive checks are:

- the log contains `standard MINIT: skipped user_streams (diagnostic)`;
- module startup continues beyond the previous point;
- `MP:IC:ARENA` appears, proving that the unchanged 4 KiB compiler arena allocation now succeeds;
- subsequent compact compiler markers show how far initialization proceeds;
- no allocation size, compiler arena size, stack limit, or other module is changed during this experiment.

If `MP:IC:ARENA` still does not appear, capture the final heap report and allocation failure exactly as emitted before making another reduction. If it does appear, keep this candidate unchanged and use the later marker or failure as the sole basis for the next change.
