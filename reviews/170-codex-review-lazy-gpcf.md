# Codex review — Stage 169 lazy GPCF auto globals

Date: 2026-09-28

Result: **accepted for hardware validation**.

Reviewed commit: `505c9f7f3fcffb0d34ee6987299c00563b926148`
(`Stage 169: add lazy $_GET/$_POST/$_COOKIE/$_FILES auto-global diagnostic`).

## Findings

No blocking defect was found.

- `MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS` is off by default.
- Only the `jit` argument for `_GET`, `_POST`, `_COOKIE`, and `_FILES` changes
  from 0 to 1 under the flag.
- Original registrations remain byte-for-byte in the `#else` paths.
- Names, callbacks, registration order, other auto globals, symbol-table
  capacity, HashTable behavior, allocator, and stack boundary are unchanged.
- The superglobals remain registered and use Zend's existing callback path on
  first PHP-visible access.

The commit message body lost several `$`-prefixed superglobal names due to
shell expansion when it was created. The subject, source patch, implementation
report, and documentation are intact; this cosmetic history issue does not
affect the candidate or require rewriting the commit.

## Independent verification

A fresh checkout of the exact reviewed commit and pinned PHP 8.5.10 commit
`34308a6666b2d489c509541ea9befea9e2b42348` was built in
`/tmp/microphp-review-169`.

- All 48 patches applied without fuzz or offset warnings.
- Firmware linked successfully.
- ELF size: text 2,321,612 bytes, data 0, bss 93,460 bytes, total
  2,415,072 bytes (`0x24d9e0`).
- UF2 size: 4,635,648 bytes.
- Independent UF2 SHA-256:
  `58dcf3620d3bb13c9e2c867924738d103c8158dfbadac95988aec0293eca8f29`.
- Undefined symbols: 0.
- Exactly 23 distinct diagnostic compile definitions were present.
- Both detailed telemetry flags were absent.
- All 18 established fixed markers occur exactly once in the ELF.
- The independent checkout remained clean.

The implementation UF2 hash is
`5ec9562e4663cdf0f98a4bdce04a7fda1a435e968ed411c527e0f62d149841b4`.
Only six bytes differ from the independent build; the corresponding strings
are the Pico SDK build date and PHP compile time. This is expected metadata.

## Next instruction — hardware Stage 169

Use `/tmp/microphp-review-169/build/platform/microphp.uf2`. Do not add another
memory change before collecting this result.

1. Put the Raspberry Pi Pico 2 W into BOOTSEL mode.
2. Start the privileged serial reader before rebooting.
3. Load with `picotool load -v`, reboot, and capture at least 195 seconds.
4. Preserve the complete raw transcript in the next numbered artifact.
5. Confirm the established executor and request-entry markers.
6. After `MP:HE:AG:B`, confirm the eager callback loop emits no `_GET`,
   `_POST`, `_COOKIE`, or `_FILES` callback sequence.
7. Look for `MP:HE:AUTOGLOBALS` and
   `request RINIT: after php_hash_environment`; these prove the former
   `_COOKIE` 48-byte boundary was crossed.
8. Continue through request startup, PHP evaluation, success output, or the
   next exact failure. Do not combine another change.

After capture, stop and return the transcript for Codex review.
