# Stage 185 Codex review: tiny initial VM stack

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed commit: `ca57d4c3ca7f582bef6471fcee814d3481aa488c`.

The new off-by-default `MICROPHP_DIAG_TINY_VM_STACK` branch requests a 1 KiB
initial VM-stack page and takes precedence over the existing 4 KiB diagnostic
when both are enabled. The 4 KiB and stock paths remain in place. The existing
`MP:IE:VMSTACK` marker remains immediately after successful initialization.
The change is limited to the requested allocator boundary, patch series,
build-flag example, report, and porting notes.

## Independent verification

Built a separate clean checkout in `/tmp/microphp-review-185` from the reviewed
commit and pinned PHP source using all 27 diagnostic settings.

- 51 patches applied.
- 27 diagnostic definitions reached the platform compile commands.
- PHP library and Pico firmware linked successfully.
- Undefined symbols: 0.
- ELF text: 2,321,060 bytes; data: 0; bss: 93,460 bytes; total: 2,414,520
  bytes (`0x24d7b8`). These match Stage 181.
- UF2 size: 4,634,624 bytes.
- Embedded `MICROPHP_SCRIPT` size: `0x4d` (77) bytes.
- 19 existing `MP:*` marker strings remain present.
- Main repository working tree was clean.

The independent UF2 SHA-256 is
`e65872a33894f1bee7780c06588f94e09f3096d2d818567fcef073644e26cba7`.
The implementation build SHA-256 is
`ab43e8ceafb09d0f5b119d2ac19210179294e8b46ce76347db0a8afde5b09afd`.
Their section sizes are identical; the hash difference is consistent with the
known build timestamp bytes and does not block hardware testing.

## Next step

Flash the Stage 185 `build/platform/microphp.uf2` from commit `ca57d4c` to the
Pico 2 W in BOOTSEL mode. Start a DTR-enabled USB serial capture before the
application boots. Save the complete raw capture under `reviews/` and record
its SHA-256.

Confirm whether `MP:IE:VMSTACK` appears. Then record the last reached marker,
the heap break and remaining capacity after `init_executor()`, and any later
allocation failure. Continue observing through `MP:ZC:AST`, script compilation,
and `MICROPHP_RUNTIME_OK` if reached. Commit only the evidence and hardware
report before changing another allocation.
