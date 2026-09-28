# Codex review — Stage 165 auto-global boundary markers

Date: 2026-09-28

Result: **accepted for hardware validation**.

Reviewed commit: `5d7f94b778cbaec28373c343975a3575a3cc5718`
(`Stage 165: add allocation-free auto-global boundary markers`).

## Findings

No blocking defect was found.

The implementation follows `reviews/164`:

- `MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES` is off by default.
- All additions are guarded compact-marker calls; no memory capacity or
  allocator behavior changes.
- `php_hash_environment()` is bracketed after argv handling and before
  auto-global activation.
- Each armed, non-JIT callback is identified by its existing interned name and
  bracketed without allocating or formatting a new string.
- The `_GET` callback has exact markers around array setup and the first
  `EG(symbol_table)` update.
- Existing operations, conditions, iteration order, callbacks, and the Stage
  161 symbol-table capacity remain unchanged.

## Independent verification

A fresh checkout of the exact reviewed commit and pinned PHP 8.5.10 commit
`34308a6666b2d489c509541ea9befea9e2b42348` was built in
`/tmp/microphp-review-165`, independently of the implementation build.

- All 47 patches applied cleanly without fuzz or offset warnings.
- Firmware linked successfully.
- ELF size: text 2,321,612 bytes, data 0, bss 93,460 bytes, total
  2,415,072 bytes (`0x24d9e0`).
- UF2 size: 4,635,648 bytes.
- Independent UF2 SHA-256:
  `78e70f79d05f1bbe1f801e995b754f33d7176df9628e4a539ee37a2043635a72`.
- Undefined symbols: 0.
- Exactly 22 distinct `MICROPHP_DIAG_*` compile definitions were present.
- Both detailed telemetry flags were absent.
- All eight new fixed markers, the three prior executor/request markers, and
  all seven compiler markers occur exactly once in the ELF.
- The independent checkout remained clean.

The independent UF2 hash differs from the implementation report's
`31565b8411efcafe9f8505b9ef3c72e21a6d46fd81ff2c715aea6229a258fb35`.
Only four bytes differ; their strings are the Pico SDK build date and PHP
compile time. This is expected build-time metadata.

## Next instruction — hardware Stage 165

Use `/tmp/microphp-review-165/build/platform/microphp.uf2` for the next test.
Do not change memory behavior before collecting this result.

1. Put the Raspberry Pi Pico 2 W into BOOTSEL mode.
2. Start the privileged serial reader before rebooting.
3. Load with `picotool load -v`, reboot, and capture at least 190 seconds.
4. Preserve the complete raw transcript in the next numbered artifact.
5. Confirm the established path through `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`,
   and `zend_activate: success exit`.
6. Record whether `MP:HE:ARGV` and `MP:HE:AG:B` appear.
7. For each `MP:AG:B`, record the immediately following auto-global name and
   whether `MP:AG:A` follows.
8. For `_GET`, record the last of `MP:AG:G:B`, `MP:AG:G:ARR`,
   `MP:AG:G:UP:B`, and `MP:AG:G:UP:A`.
9. Continue through request startup, PHP evaluation, success output, or the
   next exact stop/failure. Do not combine another change.

After capture, stop and return the transcript for Codex review.
