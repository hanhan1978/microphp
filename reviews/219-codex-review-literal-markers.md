# Stage 218 Codex review: literal and operand markers

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed implementation commit: `03273b4533e60c1c32a73e528385352954cafc5a`.

The new off-by-default `MICROPHP_DIAG_LITERAL_MARKERS` flag brackets operand 1 setup for `ZEND_QM_ASSIGN`, literal-array growth, literal insertion, and string interning. It records the constant/non-constant branch without changing `SET_NODE`, existing operation order, or any allocation size. The patch and report address the instruction in `reviews/217-codex-review-stage-213-hardware.md`.

## Independent verification

Built a separate clean checkout at `/tmp/microphp-review-218` from the reviewed commit and pinned PHP source, passing the 30 quiet flags plus the new flag to both build stages.

- All 57 patches applied; PHP library and Pico firmware linked successfully.
- Actual PHP `Zend/zend_compile.c` and Pico `main_php.c` compile commands each carry 31 diagnostic definitions; the two verbose heap-report flags remain absent.
- Unresolved symbols: 0.
- All ten new marker strings appear exactly once in the final ELF; 55 `MP:*` strings total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,319,996 bytes; data: 0; bss: 93,464 bytes; total: 2,413,460 bytes (`0x24d394`).
- UF2 size: 4,632,576 bytes.
- Implementation repository was clean before this review.

Independent UF2 SHA-256: `e1d440cb28d2a4409450a53f4b38d2a53a63eaf5f1b7cbf0bd770de30b098ac8`.
Implementation UF2 SHA-256: `9eb14810841ec0e95797dda7adcb61a109dc6545b6da353e4df88a6e8861f3fa`.
The exact ELF sizes match; the hash difference is consistent with the previously observed build timestamp bytes and does not block hardware testing.

## Next step

Flash `build/platform/microphp.uf2` from commit `03273b4` to the Pico 2 W in BOOTSEL mode, with a fresh DTR-enabled serial capture started before boot. Save the unedited raw capture under `reviews/` and record its SHA-256. Check the sequence after `MP:EOT:GETOP:A`: `MP:EOT:OP1:B`, `MP:EOT:OP1:CONST` or `:OTHER`, then any `MP:AL:GROW:*`, `MP:AL:INS:*`, and `MP:IL:STR:*` markers before the allocation failure. Do not adjust the literal array or interning allocation until that trace identifies the failing call.
