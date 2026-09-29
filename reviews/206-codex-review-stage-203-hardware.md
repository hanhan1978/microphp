# Stage 203 hardware review: true-arm opcode emission

## Verdict

**Hardware evidence accepted. The next failure is inside true-arm `zend_emit_op_tmp()`; its exact allocation site remains unproved.**

Firmware implementation commit: `89a7a432f7508a464f4cac840dc97ebd4ed3e7a1`.
Review approval commit: `4d529ec`.

The first Stage 203 capture stopped mid-marker at `MP:CC:TRUE:`. It is not used for localization. A fresh DTR-enabled monitor was started before the user unplugged and reinserted the board in ordinary application mode. The unedited repeat capture is `reviews/205-stage-203-repeat-raw-serial.log` (22,201 bytes, 167 lines; SHA-256 `4c591d3c832b1bf2c03bb674dbfd336e3271e79eb2a6d3743af39491e22199ab`). Its final panic text is cut after `O`, but the relevant markers and allocation failure are complete.

## Hardware result

```text
MP:CEX:B
MP:CC:B
MP:CC:COND:A
MP:CC:JMPZ:A
MP:CC:TRUE:A
malloc 32768 failed to allocate memory
*** PANIC ***
```

`MP:CC:TRUEOP:A` did not appear. In the current source, `MP:CC:TRUE:A` follows `zend_compile_expr(&true_node, true_ast)`, and `MP:CC:TRUEOP:A` follows `zend_emit_op_tmp(result, ZEND_QM_ASSIGN, &true_node, NULL)`. Therefore this call did not return before the 32 KiB allocation failure. The later jump, target, and false-arm steps were not reached.

Source inspection shows `zend_emit_op_tmp()` begins with `get_next_op()`. `get_next_op()` can grow the opcode array through `erealloc()`, but the hardware trace does **not** yet prove that this growth is the failing allocation. Do not infer that the compiler arena or the PHP script must be reduced from the 32 KiB size alone.

## Next instruction for Claude Code

Add one small, reversible, off-by-default diagnostic patch to distinguish where the true-arm `ZEND_QM_ASSIGN` emission fails. Keep all 31 current diagnostic settings, the 77-byte embedded script, and every memory allocation size unchanged.

1. In `Zend/zend_compile.c::zend_emit_op_tmp()`, under one new diagnostic flag, emit compact markers immediately before and after `get_next_op()` when `opcode == ZEND_QM_ASSIGN`. Add a marker after operand assignment and one after `zend_make_tmp_result()` (or immediately before return) for that same opcode. Keep the original statement order and diagnostics-off behavior.
2. In `get_next_op()`, under the same flag, emit distinct compact markers immediately before and after its `erealloc()` call **only when** the opcode-array growth branch is taken. This distinguishes an opcode-array allocation failure from another failure in `get_next_op()` or later in `zend_emit_op_tmp()`. Use the existing allocation-free `microphp_compact_marker()` facility; do not add heap-allocating logging in these functions.
3. State in the implementation report what the growth condition means (`next_op_num >= CG(context).opcodes_size`) and which source expression computes the requested size. Do not claim the 32 KiB request came from this branch unless the next hardware trace shows the before-growth marker without its after-growth marker.
4. Add the new patch to `patches/series` and expose the new flag in the build instructions. Clean-build with the current 31 flags plus the new one. Verify patch application, library and firmware link, marker presence, zero unresolved symbols, ELF/UF2 sizes, UF2 SHA-256, and unchanged 77-byte script. Commit the implementation and report for Codex review; do not flash at this stage.

Do not alter the compiler arena, opcode-array growth policy, VM stack, AST arena, object store, symbol table, heap boundary, module set, or linker layout until the allocation caller is confirmed on hardware.
