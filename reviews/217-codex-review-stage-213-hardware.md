# Stage 213 hardware review: failure during true-arm operand setup

## Verdict

**Hardware evidence accepted after a repeat run.** The 32,768-byte allocation failure occurs after `get_next_op()` returns and before the true-arm `ZEND_QM_ASSIGN` operand setup finishes. Opcode-array growth in `get_next_op()` is not the failing call in this observed run.

Firmware implementation commit: `27d633f8f5c739932bd18f540063425c00bac700`.
Approval commit: `5f17e77`.
Flashed 30-flag UF2 SHA-256: `3c2047eeaed770892b8b44a085ab9c59fc4213cc16ebe6d60868a4f02280e8ae`.

The unedited captures are:

- `reviews/215-stage-213-first-raw-serial.log`: 15,532 bytes, 125 lines; SHA-256 `d8c0ed0071dd2deb6f79650e1d9bd8245381acb4d9aa6fc935d0c72a36a5d14a`. This stops partway through `MP:CC:TRUE:` and is not decisive alone.
- `reviews/216-stage-213-repeat-raw-serial.log`: 15,638 bytes, 131 lines; SHA-256 `379cb742d918069ef23e3903ed353900e5b11acc8884ab617d04d6c63b610e56`. This contains the complete relevant marker and failure sequence:

```text
MP:CC:TRUE:A
MP:EOT:B
MP:EOT:GETOP:A
malloc 32768 failed to allocate memory
*** PANIC ***
```

`MP:EOT:OPERANDS:A`, `MP:EOT:A`, `MP:CC:TRUEOP:A`, and `MICROPHP_RUNTIME_OK` did not appear. `MP:GNO:GROW:B` did not appear, but the stronger evidence is `MP:EOT:GETOP:A`: `get_next_op()` returned before the failure. In `zend_emit_op_tmp()` the remaining statements before `MP:EOT:OPERANDS:A` are `opline->opcode = opcode`, `SET_NODE(opline->op1, op1)` when `op1` is non-null, and `SET_NODE(opline->op2, op2)` when `op2` is non-null. This particular call supplies `&true_node` for `op1` and `NULL` for `op2`. Opcode assignment cannot request memory; operand 1 setup is therefore the likely allocation path. The trace does not yet say whether `SET_NODE` took its constant branch or identify the downstream allocator call.

Source inspection: `SET_NODE` calls `zend_add_literal()` if `op1->op_type == IS_CONST`; `zend_add_literal()` can grow the literal array via `erealloc()` and then calls `zend_insert_literal()`. For a string zval, `zend_insert_literal()` calls `zval_make_interned_string()`. The tiny embedded script uses a string literal in the true arm, so this is a plausible path, **not yet a proven caller**. The 32 KiB message can reflect a lower-level allocator chunk and does not prove a 32 KiB literal-array request.

## Next instruction for Claude Code

Add one small, off-by-default, allocation-free diagnostic patch to separate the `SET_NODE`/literal path. Keep the 30-flag quiet profile from Stage 213, all 56 existing patches, the 77-byte script, and every memory/allocation size unchanged; add only the new diagnostic flag for a 31-flag hardware candidate.

1. In `zend_emit_op_tmp()`, only for `opcode == ZEND_QM_ASSIGN`, add compact markers immediately before and after `SET_NODE(opline->op1, op1)` and record the branch type using distinct fixed markers for `op1->op_type == IS_CONST` and other values. Reuse the existing Stage 207 marker and guard style; do not change `SET_NODE` or its invocation.
2. Under the same new flag, add compact markers inside `zend_add_literal()` around its conditional `erealloc()` and around the `zend_insert_literal()` call. In `zend_insert_literal()`, bracket `zval_make_interned_string()` only when the string branch is taken. These boundaries should distinguish literal-array growth from string interning. Avoid formatted/heap-allocating logging and avoid changing literal-array policy.
3. Document that `zend_add_literal()`'s `erealloc()` requests `CG(context).literals_size * sizeof(zval)` after increasing capacity in steps of 16, but do not attribute the observed 32 KiB failure to that call unless hardware shows its before marker without its after marker.
4. Clean-build with the 30 quiet flags plus the new one passed to PHP and Pico compilation. Verify 57 patches, 31 flags, marker presence, zero unresolved symbols, ELF/UF2 sizes and SHA-256, and the unchanged 77-byte script. Commit the implementation and report for Codex review; do not flash during implementation.

Do not alter opcode or literal growth, string interning, the compiler arena, VM stack, AST arena, object store, symbol table, heap boundary, module set, or linker layout before this allocation path is confirmed.
