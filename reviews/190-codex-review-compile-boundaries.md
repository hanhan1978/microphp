# Stage 189 Codex review: compilation boundary markers

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed commit: `c8d05038ba0fdcb9f7dbd3379d22155efe47145e`.

The new diagnostic adds six compact markers around `zendparse()`, op-array
initialization, and `zend_compile_top_stmt()` in the canonical
`Zend/zend_language_scanner.l` source. With the diagnostic enabled, the parse
return value is captured and passed to the same condition. With it disabled,
the original `if (!zendparse())` path remains. No memory size or module set was
changed.

## Independent verification

Built a separate clean checkout in `/tmp/microphp-review-189` from the
reviewed commit and pinned PHP source with all 28 diagnostic settings.

- 52 patches applied.
- 28 diagnostic definitions reached platform compilation.
- The generated `Zend/zend_language_scanner.c` contains the new marker calls.
- PHP library and Pico firmware linked successfully; unresolved symbols: 0.
- All six new marker strings occur once each in the final ELF.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,321,188 bytes; data: 0; bss: 93,460 bytes; total: 2,414,648
  bytes (`0x24d838`). Text increased by 128 bytes from Stage 185.
- UF2 size: 4,635,136 bytes.
- Main repository working tree was clean before this review.

The independent UF2 SHA-256 is
`5b17b0212add47a2fdf382c32d05186dc2d309dd3e57c1e4ff220d31eed44092`.
The implementation build SHA-256 is
`b17552cb2023a8f46d3c378e1478a1c4dda5bed360110c6056d0ef103d819610`.
The section sizes match exactly; this hash difference is consistent with the
known build timestamp bytes and is not a blocker.

## Next step

Flash Stage 189 `build/platform/microphp.uf2` from commit `c8d0503` to the
Pico 2 W in BOOTSEL mode. Start a DTR-enabled USB serial capture before the
application boots. Save the unedited raw capture under `reviews/`, record its
SHA-256, and report the final marker and allocation failure.

If `MP:ZC:PARSE:B` appears but `MP:ZC:PARSE:A` does not, the 32 KiB request
occurs inside `zendparse()` and should be localized there before changing a
size. If both appear, use the op-array and statement markers to identify the
later interval. Keep the current 28 settings and memory sizes until that
hardware evidence is reviewed.
