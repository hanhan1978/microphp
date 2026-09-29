# Stage 198 hardware review: conditional compilation markers

## Verdict

**Hardware evidence accepted after a repeat run.** The 32,768-byte allocation
failure occurs after the conditional expression's true arm has compiled and
before its false arm has finished. The exact statement in that interval is
not yet identified.

Firmware implementation commit: `b2f3682dfe47b1680cb4769a1f2ee2b19d30b0b8`

Raw captures:

- `reviews/200-stage-198-first-raw-serial.log` — 22,138 bytes, 162 lines;
  SHA-256 `356ec53f2b57e13cf003724199abbf2b7999f826c9d8abdfcacdff89b8e9f1fb`.
  This stopped partway through `MP:CC:TRUE:A` and is not decisive alone.
- `reviews/201-stage-198-repeat-raw-serial.log` — 22,213 bytes, 167 lines;
  SHA-256 `41dc6ccb47fa87587e2d3251aaaf6433724a67680d0f11a2563617c032243f75`.
  This contains the complete marker and failure sequence.

## Hardware result

The repeat run reached:

```text
MP:CEX:B
MP:CC:B
MP:CC:COND:A
MP:CC:JMPZ:A
MP:CC:TRUE:A
malloc 32768 failed to allocate memory
*** PANIC ***
Out of memory
```

`MP:CC:FALSE:A`, `MP:CEX:A`, `MP:CE:EXPR:A`, and
`MICROPHP_RUNTIME_OK` did not appear. The condition, initial conditional
jump, and true-arm expression all compiled. The failing request is between
the true-arm marker and the end of false-arm expression compilation.

Source inspection of `Zend/zend_compile.c::zend_compile_conditional()` shows
these operations in that interval, in order:

1. `zend_emit_op_tmp(result, ZEND_QM_ASSIGN, &true_node, NULL)`;
2. `zend_emit_jump(0)`;
3. `zend_update_jump_target_to_next(opnum_jmpz)`;
4. `zend_compile_expr(&false_node, false_ast)`.

The existing `MP:CC:FALSE:A` is after step 4. The current evidence cannot
distinguish these four steps, and it does not justify shrinking a 32 KiB
allocation yet. The PHP script remains 77 bytes and uses string literals in
both ternary arms.

## Next instruction for Claude Code

Add one narrow, off-by-default diagnostic patch to separate those four
operations. Preserve all 30 current settings and all allocation sizes.

1. In `Zend/zend_compile.c::zend_compile_conditional()`, add short compact
   markers immediately after the true-arm `zend_emit_op_tmp()`, after
   `zend_emit_jump(0)`, and after `zend_update_jump_target_to_next()`.
2. Add one marker immediately before `zend_compile_expr(&false_node,
   false_ast)`. The existing `MP:CC:FALSE:A` remains after it. Distinct names
   such as `MP:CC:TRUEOP:A`, `MP:CC:JMP:A`, `MP:CC:TARGET:A`, and
   `MP:CC:FALSE:B` will make the next trace unambiguous.
3. Guard every new call with one new off-by-default diagnostic flag and reuse
   `microphp_compact_marker()`. Keep the existing operations in the same
   order and preserve the diagnostics-off path.
4. Do not change the compiler arena, VM stack, AST arena, object store,
   symbol table, script, module set, heap boundary, or linker layout. Do not
   shrink or bypass the 32 KiB allocation until its caller and purpose are
   identified.
5. Clean-build with the existing 30 flags plus the new one. Verify all
   patches, 31 flags in PHP and platform compilation, marker presence, zero
   unresolved symbols, ELF/UF2 sizes, UF2 SHA-256, and the 77-byte script.
   Commit the implementation and report for Codex review; do not flash this
   implementation stage.

The next hardware trace should distinguish true-arm opcode emission, jump
emission, target update, and false-arm expression compilation. If it enters
the false-arm expression, inspect the allocation path there before changing
any size.
