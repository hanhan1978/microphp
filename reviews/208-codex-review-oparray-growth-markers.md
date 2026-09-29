# Stage 207 Codex review: opcode-array growth markers

## Verdict

**Approved for hardware testing. No blocking findings.**

Reviewed implementation commit: `d134952c872550c16405db9448aa5ac52e3372fa`.

The new off-by-default flag adds four `ZEND_QM_ASSIGN`-scoped markers in `zend_emit_op_tmp()` and two markers around `get_next_op()`'s opcode-array `erealloc()` only when its growth branch is taken. Existing statement order and allocation sizes are unchanged. The source, series, build example, and report match the previous instruction in `reviews/206-codex-review-stage-203-hardware.md`.

## Independent verification

Built a separate clean checkout at `/tmp/microphp-review-207` from the reviewed commit and pinned PHP source, passing all 32 diagnostic flags to both build stages.

- All 56 patches applied; PHP library and Pico firmware linked successfully.
- Platform compilation carries 32 `MICROPHP_DIAG_*` definitions.
- Unresolved symbols: 0.
- All six new marker strings appear exactly once in the final ELF; 47 `MP:*` strings total.
- Embedded `MICROPHP_SCRIPT`: `0x4d` (77) bytes.
- ELF text: 2,321,812 bytes; data: 0; bss: 93,464 bytes; total: 2,415,276 bytes (`0x24daac`).
- UF2 size: 4,636,160 bytes.
- Implementation repository was clean before this review.

Independent UF2 SHA-256: `0e19c5e5f192447048fc7cfa8ba08e044201f728211a9d8a308f3414bb1259e3`.
Implementation UF2 SHA-256: `121e97a3c8805c5e2587298bdd5bf105c0ff28f3861e5b21d391d10123a236e1`.
The exact ELF sizes match. The different UF2 hashes are consistent with previously observed build timestamp bytes and do not block hardware testing.

## Non-blocking documentation note

One comment in `patches/056-oparray-growth-markers.patch` describes the requested size as `CG(context).opcodes_size * 4` just above the `erealloc()`. The code first quadruples `CG(context).opcodes_size`, then requests `CG(context).opcodes_size * sizeof(zend_op)` bytes. The implementation report states this correctly. Correct the comment when the next patch touches this area; it does not affect execution.

## Next step

Flash `build/platform/microphp.uf2` from commit `d134952` to the Pico 2 W in BOOTSEL mode, with a DTR-enabled serial capture already listening before boot. Save the unedited raw log under `reviews/` and record its SHA-256. In the captured trace, check whether `MP:EOT:B` and `MP:GNO:GROW:B` appear, and whether their matching after-markers appear. Only a growth-before marker without its growth-after marker would identify the opcode-array `erealloc()` as the failing call. Do not change allocation sizes before reviewing that trace.
