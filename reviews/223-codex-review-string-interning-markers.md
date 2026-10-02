# Stage 222 Codex review: string-interning markers

## Verdict

**Changes requested before hardware testing.** The patch builds and preserves allocation behavior, but its shared `MP:AIS:HASH:B/A` markers also run during permanent-string initialization. That adds at least 514 serial lines before the request begins, likely obscuring the failing operation in a capture setup that has repeatedly lost its last bytes. Scope this marker pair to request-table insertion, then rebuild and re-review. Do not flash this candidate.

Reviewed implementation commit: `8ed35f509392d6b56841ecc30f5b14da7551e15d`.

## Blocking finding

`Zend/zend_string.c::zend_add_interned_string()` is shared by permanent and request intern tables. `patches/058-string-interning-markers.patch` currently emits `MP:AIS:HASH:B/A` unconditionally under `MICROPHP_DIAG_STRING_INTERNING_MARKERS`. During `zend_interned_strings_init()`, PHP calls `zend_string_init_interned_permanent()` for the empty string, all 256 one-byte strings, and its known strings. The permanent path calls this same `zend_add_interned_string()` helper, so the 256 one-byte strings alone generate at least 512 extra marker lines before request startup; the empty and known strings add more. This defeats the quiet-profile purpose established in `reviews/212` and `reviews/213`, and creates a high risk of another truncated USB capture. The implementation report notes that the helper is shared but does not account for the serial volume.

The exact target is the request-table insertion inside `zend_new_interned_string_request()` (and potentially `zend_string_init_interned_request()`), not permanent startup insertion. In this source, the shared helper receives `flags == IS_STR_PERMANENT` from permanent callers and `flags == 0` from request callers. Guard only the two marker calls with an allocation-free request-path condition such as `flags == 0`; leave `zend_hash_add_new(interned_strings, str, &val)` unconditional and in its original position. Verify this condition against all callers in the pinned source. An explicit table-identity condition is also acceptable if it is safe during early startup. Keep all other Stage 222 markers and the current quiet 32-flag profile unchanged.

## Independent verification of the current candidate

Built a separate clean checkout at `/tmp/microphp-review-222` from the reviewed commit and pinned PHP source, passing the quiet 31 flags plus the new flag to both build stages.

- All 58 patches applied; PHP library and Pico firmware linked successfully.
- Actual PHP `Zend/zend_string.c` and Pico `main_php.c` compile commands carry 32 diagnostic definitions; the two verbose heap-report flags remain absent.
- Unresolved symbols: 0.
- All 11 new marker strings appear exactly once in the ELF; 66 `MP:*` strings total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,320,276 bytes; data: 0; bss: 93,464 bytes; total: 2,413,740 bytes (`0x24d4ac`).
- UF2 size: 4,633,088 bytes.
- Implementation repository was clean before this review.

Independent UF2 SHA-256: `9cdaaf89c39c20de93991252c42c98346837c1a34d2812d1b786be02ca19428d`.
Implementation UF2 SHA-256: `53a6df5a86384683b4f3465fc0b12b0fee508b1d3cc724e9f9d706ab94b76cbb`.
The sizes match; the hash difference is consistent with prior build timestamp bytes. Build success does not remove the logging-volume problem.

## Next instruction for Claude Code

Revise `patches/058-string-interning-markers.patch` so `MP:AIS:HASH:B/A` are emitted only for request-table insertions, while the actual `zend_hash_add_new()` call remains unconditional, unchanged, and executed once. Retain off-by-default diagnostics and the diagnostics-off source path. Update `reviews/222` or add a concise correction report explaining the permanent/request distinction and showing that permanent initialization produces no `MP:AIS` output under the new guard. Clean-build with all 58 patches and the same quiet 32 flags; verify both PHP and Pico compile commands, the 11 markers, zero unresolved symbols, script length, sizes, and UF2 SHA-256. Commit for Codex re-review. Do not flash during this correction stage.
