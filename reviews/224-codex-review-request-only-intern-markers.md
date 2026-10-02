# Stage 222 correction Codex review: request-only intern markers

## Verdict

**Approved for hardware testing. The blocking logging-volume finding in `reviews/223` is resolved.**

Reviewed correction commit: `9a6d74913d076c479fa8578b67bf469d97961722`.

In `zend_add_interned_string()`, the two `MP:AIS:HASH:*` calls now run only when `flags == 0`; `zend_hash_add_new()` remains unconditional, unchanged, and executed once. In the pinned source, both permanent callers pass `IS_STR_PERMANENT` and both request callers pass `0`. Therefore the permanent table's empty string, 256 one-byte strings, and known strings no longer emit the shared hash markers. The other request-path markers are unchanged. This source-level check resolves the predictable startup flood; actual serial volume will be confirmed on hardware.

## Independent verification

Built a separate clean checkout at `/tmp/microphp-review-223fix` from the reviewed commit and pinned PHP source, passing the quiet 32-flag profile to both build stages.

- All 58 patches applied; PHP library and Pico firmware linked successfully.
- Actual PHP `Zend/zend_string.c` and Pico `main_php.c` compile commands each carry 32 diagnostic definitions; the two verbose heap-report flags remain absent.
- Unresolved symbols: 0.
- All 11 Stage 222 marker strings appear exactly once in the final ELF; 66 `MP:*` strings total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,320,236 bytes; data: 0; bss: 93,464 bytes; total: 2,413,700 bytes (`0x24d484`).
- UF2 size: 4,633,088 bytes.
- Implementation repository was clean before this review.

Independent UF2 SHA-256: `4dc2a60a463cdf489e1ddd36df7278b67d962f7b93670b3024fbf50d9a1a2b34`.
Implementation UF2 SHA-256: `f74e380dd2ecb7ca125def25014cbef532dcd00516ff1a4d72fa3585171ed4f5`.
The exact ELF sizes match; the hash difference is consistent with previously observed build timestamp bytes and does not block hardware testing.

## Next step

Flash the corrected `build/platform/microphp.uf2` from commit `9a6d749` to the Pico 2 W in BOOTSEL mode, starting a fresh DTR-enabled serial capture before boot. Save the unedited raw capture under `reviews/` with its SHA-256. Check the sequence after `MP:IL:STR:B`: request-handler entry, permanent/request lookup results, optional copy, `MP:NSR:ADD:B`, and `MP:AIS:HASH:B/A` around hash insertion. Do not resize the request intern table until the trace identifies the failing allocation boundary.
