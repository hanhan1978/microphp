# Stage 227 Codex review: smaller request intern table

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed implementation commit: `d4744470963b91533dec1477d8e2d0bcc07cc838`.

The off-by-default experiment changes only the request intern table's initial `zend_hash_init()` capacity from 1024 to 16. The permanent table remains at 1024; hash insertion, later growth, the 77-byte script, and other memory sizes are unchanged. The previous hardware trace in `reviews/225` identified failure inside this request table's first `zend_hash_add_new()` call, so this is a targeted size experiment.

## Independent verification

Built a separate clean checkout at `/tmp/microphp-review-227` from the reviewed commit and pinned PHP source, passing the quiet 32 flags plus the new size flag to both build stages.

- All 59 patches applied; PHP library and Pico firmware linked successfully.
- Actual PHP `Zend/zend_string.c` and Pico `main_php.c` compile commands each carry 33 diagnostic definitions; the two verbose heap-report flags remain absent.
- Unresolved symbols: 0.
- Existing hash-insertion and request-path markers remain present; 66 `MP:*` strings total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,320,228 bytes; data: 0; bss: 93,464 bytes; total: 2,413,692 bytes (`0x24d47c`).
- UF2 size: 4,633,088 bytes.
- Implementation repository was clean before this review.

Independent UF2 SHA-256: `665e9477c9ac2c752b8aa2bbd40d54b1c92c2102b756cf407620bcaa6dcbbd89`.
Implementation UF2 SHA-256: `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`.
The exact ELF sizes match; the hash difference is consistent with previously observed build timestamp bytes and does not block hardware testing.

## Next step

Flash `build/platform/microphp.uf2` from commit `d474447` to the Pico 2 W in BOOTSEL mode, with a fresh DTR-enabled serial capture started before boot. Save the unedited raw capture under `reviews/` and record its SHA-256. First check whether `MP:AIS:HASH:A`, `MP:NSR:ADD:A`, and `MP:IL:STR:A` now appear. Then follow any later compile marker, runtime output, or new allocation failure. The initial-capacity change is validated only by the hardware trace, not by the successful cross-build.
