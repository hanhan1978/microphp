# Stage 198 Codex review: expression and conditional markers

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed commit: `b2f3682dfe47b1680cb4769a1f2ee2b19d30b0b8`.

The new off-by-default diagnostic adds an outer-expression marker pair and
five markers across conditional compilation. The depth counter prevents the
outer pair from repeating for nested expressions. No allocation size or
compiler operation was changed. `ZEND_CHECK_STACK_LIMIT` is disabled for this
target, so the conditional instruction to mark after that check did not apply.

The static depth counter could remain nonzero after a nonlocal compiler
bailout. That does not affect this one-shot diagnostic run; if later testing
executes multiple scripts in one process, reset behavior should be revisited.

## Independent verification

Built a separate clean checkout in `/tmp/microphp-review-198` from the
reviewed commit and pinned PHP source with all 30 diagnostic settings.

- 54 patches applied.
- 30 diagnostic definitions reached platform compilation.
- PHP library and Pico firmware linked successfully; unresolved symbols: 0.
- All seven new marker strings occur once each in the final ELF; 37 `MP:*`
  strings are present in total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,321,540 bytes; data: 0; bss: 93,464 bytes; total: 2,415,004
  bytes (`0x24d99c`).
- UF2 size: 4,635,648 bytes.
- Main repository working tree was clean before this review.

The independent UF2 SHA-256 is
`4b6d465363c0846a561d1ae94227c521cebc2ba249a7784fd46b1e4e3cc768f8`.
The implementation build SHA-256 is
`80934be1b9806761e2f68fdff89e093d9b4d6720977c0cf6a55da87be591e63f`.
The section sizes match exactly; this hash difference is consistent with the
known build timestamp bytes and does not block hardware testing.

## Next step

Flash Stage 198 `build/platform/microphp.uf2` from commit `b2f3682` to the
Pico 2 W in BOOTSEL mode. Start a DTR-enabled USB serial capture before the
application boots. Save the unedited raw capture under `reviews/`, record its
SHA-256, and report the last reached marker and allocation failure.

The new markers should distinguish failure before conditional dispatch from
failure during the condition, conditional jump, true arm, or false arm. Keep
the current 30 settings and memory sizes until that trace is reviewed.
