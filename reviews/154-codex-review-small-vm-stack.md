# Codex review: Stage 153 small initial Zend VM stack

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `8d5bca996a53e326cdd9679f325453f887ec5845`

The new off-by-default `MICROPHP_DIAG_SMALL_VM_STACK` flag changes only the initial VM-stack allocation in `init_executor()`. Under the flag it calls Zend's existing `zend_vm_stack_init_ex(4 * 1024)` and immediately emits `MP:IE:VMSTACK` before symbol-table initialization. The original `zend_vm_stack_init()` call remains unchanged in the `#else` branch.

The global default, stack growth implementation, call-frame sizing, compiler arena, allocator, and RP2350 stack boundary are unchanged. No unrelated memory reduction was combined with the change.

## Independent clean build

I cloned the exact commit and pinned PHP 8.5.10 source into `/tmp/microphp-review-153`, reapplied all 44 patches, reran configuration with the requested nineteen flags, and built the RP2350 firmware from scratch.

- build: successful
- active `MICROPHP_DIAG_*` definitions: exactly 19
- both detailed telemetry flags: absent
- ELF text: `2,321,364` bytes
- ELF data: `0` bytes
- ELF BSS: `93,460` bytes
- ELF total: `2,414,824` bytes (`0x24d8e8`)
- UF2 size: `4,635,136` bytes
- undefined symbols: `0`
- `MP:IE:VMSTACK`: present exactly once
- all existing compiler markers: retained

Independent UF2 SHA-256:

`679007f0a4d9be9fb04f3f9f45f3dfb0ec92f57a4280562ce7e44462b56079b0`

The ELF sizes and UF2 byte size match the implementation report exactly. Use the independent artifact and hash for hardware validation.

## Next action

Use:

`/tmp/microphp-review-153/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Verify the independent SHA-256 and load with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting.
4. Capture at least 180 seconds and preserve the unedited transcript.

If `malloc 4096` occurs before `MP:IE:VMSTACK`, the small initial page still needs another retained allocator page. If the marker appears, any subsequent failure is later in executor initialization. Preserve all output through PHP evaluation or the next exact allocation boundary.
