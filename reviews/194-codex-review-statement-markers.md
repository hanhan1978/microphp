# Stage 193 Codex review: statement and echo compilation markers

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed commit: `e908f70adac97547bcac9eb01ebc63cc1a16ac76`.

The new off-by-default diagnostic brackets the ordinary statement dispatch
and the echo expression/emit path with five compact markers. The root
statement-list recursion and the existing compiler operations are unchanged.
No allocation size or module set was modified.

## Independent verification

Built a separate clean checkout in `/tmp/microphp-review-193` from the
reviewed commit and pinned PHP source with all 29 diagnostic settings.

- 53 patches applied.
- 29 diagnostic definitions reached platform compilation.
- PHP library and Pico firmware linked successfully; unresolved symbols: 0.
- All five new markers occur once each in the final ELF; 30 `MP:*` strings
  are present in total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,321,308 bytes; data: 0; bss: 93,460 bytes; total: 2,414,768
  bytes (`0x24d8b0`). Text increased by 120 bytes from Stage 189.
- UF2 size: 4,635,136 bytes.
- Main repository working tree was clean before this review.

The independent UF2 SHA-256 is
`77cc2c0768f78725c021f80bd1caf2f653bd49ee299c94ae176eb872deac6038`.
The implementation build SHA-256 is
`a091506c4e9375b50e89da101b345c91aa9e05479277db5425b58055722a6b37`.
The section sizes match exactly; this hash difference is consistent with the
known build timestamp bytes and does not block hardware testing.

## Next step

Flash Stage 193 `build/platform/microphp.uf2` from commit `e908f70` to the
Pico 2 W in BOOTSEL mode. Start a DTR-enabled USB serial capture before the
application boots. Save the unedited raw capture under `reviews/`, record its
SHA-256, and report the last reached marker and the allocation failure.

The new markers should show whether the 32 KiB request precedes
`zend_compile_echo()`, occurs inside `zend_compile_expr()`, or comes during
opcode emission. Keep the current 29 settings and memory sizes until that
trace is reviewed.
