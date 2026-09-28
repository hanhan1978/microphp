# Codex review — Stage 157 small initial object store

Date: 2026-09-28

Result: **accepted for hardware validation**.

Reviewed commit: `0005d06af5a0c89018bfebe468d256122d99050f`
(`Stage 157: add small initial Zend object-store capacity diagnostic`).

## Findings

No blocking defect was found.

The change is narrowly scoped and follows `reviews/156`:

- `MICROPHP_DIAG_SMALL_OBJECT_STORE` is off by default.
- With the flag enabled, only the initial object-store capacity changes from
  1024 pointers to 64 pointers, reducing the first allocation from 4,096 bytes
  to 256 bytes on RP2350.
- The normal 1024-entry call remains unchanged in the `#else` path.
- `zend_objects_store_init()`, object handles, and the existing doubling path
  in `zend_objects_store_put_cold()` are unchanged.
- `MP:IE:OBJSTORE` is emitted immediately after successful initialization.
- The compact-marker declaration is shared cleanly with the small-VM-stack
  diagnostic and remains independently guarded.

## Independent verification

A fresh checkout of the exact reviewed commit and pinned PHP 8.5.10 commit
`34308a6666b2d489c509541ea9befea9e2b42348` was built in
`/tmp/microphp-review-157`, independently of the implementation build.

- All 45 patches applied cleanly.
- The firmware linked successfully.
- ELF size: text 2,321,372 bytes, data 0, bss 93,460 bytes, total
  2,414,832 bytes (`0x24d8f0`).
- UF2 size: 4,635,136 bytes.
- Independent UF2 SHA-256:
  `d0b8cd82c90568b3f41b0dca01cd1ba5142797345fb08c30d495a187aa61313b`.
- Undefined symbols: 0.
- Exactly 20 distinct `MICROPHP_DIAG_*` compile definitions were present.
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` were absent.
- `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, and all seven established compiler
  markers occur exactly once in the ELF.

The independent UF2 hash differs from the implementation report's
`4a9a64208f588819a7da49378b696c80a6ddc1499048c450756d4a17654b220b`.
A byte comparison found only five differing bytes in the ELF/UF2. They are the
Pico SDK build date (`Sep 24 2026` versus `Sep 28 2026`) and PHP compile time
(`01:16:22` versus `01:37:47`). This is expected build-time metadata and does
not indicate a source, flag, or linked-code discrepancy.

## Next instruction — hardware Stage 157

Use the independently built candidate at
`/tmp/microphp-review-157/build/platform/microphp.uf2` for the next hardware
test. Do not add another memory reduction before collecting this result.

1. Put the Raspberry Pi Pico 2 W into BOOTSEL mode.
2. Start the privileged serial capture before rebooting the board, so no early
   marker is lost.
3. Load the UF2 with `picotool load -v`, reboot, and capture at least 180
   seconds of output.
4. Preserve the complete raw transcript in the next numbered review artifact.
5. Confirm the already-proven compiler sequence reaches `MP:ZA:IC:A`, then
   look for `MP:IE:VMSTACK` followed by `MP:IE:OBJSTORE`.
6. If `MP:IE:OBJSTORE` appears, the former 4,096-byte object-store allocation
   boundary has been crossed. Continue recording through executor startup,
   PHP evaluation, successful output, or the next exact allocation/failure.
7. If it does not appear, report the last marker and exact failure without
   combining another change.

After the hardware transcript is captured, stop and return it for Codex review.
