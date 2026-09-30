# Stage 213 Codex review: quiet hardware candidate

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed implementation commit: `27d633f8f5c739932bd18f540063425c00bac700`.

The candidate keeps all 56 patches, the 77-byte embedded script, the memory-size and module-selection flags, and every marker relevant to the current opcode-emission failure. It removes only the two verbose request-startup and Zend-activate heap-report flags from the hardware build (32 to 30 flags). The one source diff corrects a comment about `erealloc()`'s byte count; it does not alter executable statements.

## Independent verification

Built a separate clean checkout at `/tmp/microphp-review-213` from the reviewed commit and pinned PHP source, passing the exact 30-flag profile to both `prepare-php` and `php` stages.

- All 56 patches applied; PHP library and Pico firmware linked successfully.
- Actual PHP `Zend/zend_compile.c` and Pico `main_php.c` compile commands each carry 30 diagnostic definitions and neither removed heap-report flag.
- Unresolved symbols: 0.
- All six Stage 207 and four Stage 203 target marker strings appear exactly once in the final ELF; 45 `MP:*` strings total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,319,636 bytes; data: 0; bss: 93,464 bytes; total: 2,413,100 bytes (`0x24d22c`).
- UF2 size: 4,632,064 bytes.
- Implementation repository was clean before this review.

Independent UF2 SHA-256: `bd45774e06933ae85448e95bc0ee3b9c14f2a96d97fbbe899aefa46b759ad20d`.
Implementation UF2 SHA-256: `3c2047eeaed770892b8b44a085ab9c59fc4213cc16ebe6d60868a4f02280e8ae`.
The exact ELF sizes match; the hash difference is consistent with the previously observed build timestamp bytes and does not block hardware testing.

The implementation report correctly notes that removing `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` also omits two markers nested under it (`MP:ZA:IC:B/A`). These bracket request activation well before the current failing compile path. All markers needed to distinguish `get_next_op()`, its growth branch, operand assignment, and result assignment remain present.

## Next step

Flash the 30-flag `build/platform/microphp.uf2` from commit `27d633f` to the Pico 2 W in BOOTSEL mode, after starting a fresh DTR-enabled serial capture. Save the unedited raw capture under `reviews/` and record its SHA-256. Check whether the shorter output now captures the allocation failure or runtime result and the final complete `MP:EOT:*` / `MP:GNO:GROW:*` marker. Do not change allocation sizes based on prior incomplete captures.
