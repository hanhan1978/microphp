# Stage 203 Codex review: conditional step markers

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed commit: `89a7a432f7508a464f4cac840dc97ebd4ed3e7a1`.

The new off-by-default diagnostic adds four compact markers after true-arm
opcode emission, after jump emission, after target update, and before false-arm
expression compilation. Existing operations keep their order and all memory
sizes remain unchanged.

## Independent verification

Built a separate clean checkout in `/tmp/microphp-review-203` from the
reviewed commit and pinned PHP source with all 31 diagnostic settings.

- 55 patches applied.
- 31 diagnostic definitions reached platform compilation.
- PHP library and Pico firmware linked successfully; unresolved symbols: 0.
- All four new markers occur once each in the final ELF; 41 `MP:*` strings
  are present in total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,321,644 bytes; data: 0; bss: 93,464 bytes; total: 2,415,108
  bytes (`0x24da04`).
- UF2 size: 4,636,160 bytes.
- Main repository working tree was clean before this review.

The independent UF2 SHA-256 is
`97f5479156091d5fcbe251ff78ea14317e0dc2f3fdbdd3c00f5030303d24d2e0`.
The implementation build SHA-256 is
`16f562383d55266777e60f1d9f5352a3bc74358cf03465d2fa0ad401f88a6137`.
The section sizes match exactly; this hash difference is consistent with the
known build timestamp bytes and does not block hardware testing.

## Next step

Flash Stage 203 `build/platform/microphp.uf2` from commit `89a7a43` to the
Pico 2 W in BOOTSEL mode. Start a DTR-enabled USB serial capture before the
application boots. Save the unedited raw capture under `reviews/`, record its
SHA-256, and report the last reached marker and allocation failure.

The marker sequence should distinguish true-arm opcode emission, jump
emission, target update, and false-arm expression compilation. Keep the
current 31 settings and memory sizes until that trace is reviewed.
