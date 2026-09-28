# Codex review — Stage 173 minimal eval script

Date: 2026-09-28

Result: **accepted for hardware validation**.

Reviewed commit: `44362f3469dbab9e8c1327a4277fca28067f643e`
(`Stage 173: add minimal eval-script diagnostic`).

## Findings

No blocking defect was found.

- `MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT` is off by default.
- The diagnostic script has no PHP opening tag and tests parsing, arithmetic,
  strict comparison, conditional selection, output, and an unambiguous result.
- The complete original 700-byte script remains unchanged in `#else`.
- Evaluation, bailout/result handling, and shutdown are unchanged.
- No PHP-src patch or memory implementation changes were added; patch count
  remains 48.
- The CMake forwarding applies the existing diagnostic flag list to platform
  sources and has no effect when the environment variable is unset.

## Independent verification

A fresh checkout of the exact reviewed commit and pinned PHP 8.5.10 commit
`34308a6666b2d489c509541ea9befea9e2b42348` was built in
`/tmp/microphp-review-173`.

- All 48 PHP-src patches applied without fuzz or offset warnings.
- Firmware linked successfully.
- ELF size: text 2,320,972 bytes, data 0, bss 93,460 bytes, total
  2,414,432 bytes (`0x24d760`).
- UF2 size: 4,634,624 bytes.
- Independent UF2 SHA-256:
  `53dca8231855be2a18e51e13397bd111ce7ec07fc41b586ea89e85b2b185727d`.
- Undefined symbols: 0.
- Exactly 24 diagnostic definitions were present in PHP compilation and the
  same 24 were present in the platform compile database.
- The linked `MICROPHP_SCRIPT` symbol is `0x4d`, or 77 bytes including NUL.
- All retained compiler, executor, and request markers occur once.
- The independent checkout remained clean.

The implementation UF2 hash is
`46fe2984b6137c885d799963f9b246b69bd1d1eba14af9c427cc58b5c191f9bb`.
Only three bytes differ; the only string difference is PHP's compile time.
This is expected build-time metadata.

## Next instruction — hardware Stage 173

Use `/tmp/microphp-review-173/build/platform/microphp.uf2`. Do not add another
memory or script change before collecting this result.

1. Put the Raspberry Pi Pico 2 W into BOOTSEL mode.
2. Start the privileged serial reader before rebooting.
3. Load with `picotool load -v`, reboot, and capture at least 195 seconds.
4. Preserve the complete raw transcript in the next numbered artifact.
5. Confirm PHP initialization and RINIT succeed again.
6. Confirm `PHP initialized; executing embedded script.` is followed without
   the former 720-byte allocation failure.
7. A runtime success requires both `MICROPHP_RUNTIME_OK` and
   `MicroPHP: script executed successfully.`.
8. Preserve any compile failure, allocation failure, bailout, shutdown output,
   or new final boundary exactly.

After capture, stop and return the transcript for Codex review.
