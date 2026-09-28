# Codex review — Stage 161 small initial symbol table

Date: 2026-09-28

Result: **accepted for hardware validation**.

Reviewed commit: `246e04455542bb62f095e6aef1b7731797d7ff82`
(`Stage 161: add small initial EG(symbol_table) capacity diagnostic`).

## Findings

No blocking defect was found.

The implementation follows `reviews/160` and remains narrowly scoped:

- `MICROPHP_DIAG_SMALL_SYMBOL_TABLE` is off by default.
- With the flag enabled, only `EG(symbol_table)`'s initial capacity changes
  from 64 to Zend's minimum capacity of 8.
- The original 64-capacity call remains unchanged in the `#else` path.
- HashTable allocation, lookup, insertion, resizing, destruction, bucket
  layout, and all other tables are unchanged.
- `MP:HE:AUTOGLOBALS` is emitted immediately after
  `zend_activate_auto_globals()` returns.
- With the flag disabled, both touched PHP source paths compile as before.

## Independent verification

A fresh checkout of the exact reviewed commit and pinned PHP 8.5.10 commit
`34308a6666b2d489c509541ea9befea9e2b42348` was built in
`/tmp/microphp-review-161`, independently of the implementation build.

- All 46 patches applied cleanly without fuzz or offset warnings.
- The firmware linked successfully.
- ELF size: text 2,321,388 bytes, data 0, bss 93,460 bytes, total
  2,414,848 bytes (`0x24d900`).
- UF2 size: 4,635,648 bytes.
- Independent UF2 SHA-256:
  `2f096dc375920c6f7a27a8819c0a36ab212a3f83b65e923b13cb922bd23ba01c`.
- Undefined symbols: 0.
- Exactly 21 distinct `MICROPHP_DIAG_*` compile definitions were present.
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` were absent.
- `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, `MP:HE:AUTOGLOBALS`, and all seven
  established compiler markers occur exactly once in the ELF.
- The independent checkout remained clean after the build.

The independent UF2 hash differs from the implementation report's
`bfd8d3ff888a0c1a84fdba074e85ed55f1f75715a5c8ef0b6c7bba1f5954e18a`.
A byte comparison found only four differing bytes. The corresponding strings
are the Pico SDK build date and PHP compile time, so this is expected
build-time metadata rather than a source, flag, or linked-code discrepancy.

## Next instruction — hardware Stage 161

Use the independently built candidate at
`/tmp/microphp-review-161/build/platform/microphp.uf2` for the next hardware
test. Do not add another memory reduction before collecting this result.

1. Put the Raspberry Pi Pico 2 W into BOOTSEL mode.
2. Start the privileged serial reader before rebooting, so early markers are
   not lost.
3. Load the UF2 with `picotool load -v`, reboot, and capture at least 180
   seconds of output.
4. Preserve the complete raw transcript in the next numbered review artifact.
5. Confirm the sequence reaches `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, and
   `zend_activate: success exit` again.
6. Look for `MP:HE:AUTOGLOBALS` followed by the existing
   `request RINIT: after php_hash_environment` report. Their appearance proves
   the reduced symbol table crossed the former 2,048-byte boundary.
7. Continue recording through request startup, PHP evaluation, successful
   runtime output, or the next exact allocation/failure.
8. If `MP:HE:AUTOGLOBALS` does not appear, report the final marker and exact
   failure without combining another change.

After the hardware transcript is captured, stop and return it for Codex review.
