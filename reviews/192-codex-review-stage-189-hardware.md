# Stage 189 hardware review: compiler boundary markers

## Verdict

**Hardware evidence accepted.** The 32,768-byte allocation failure occurs
inside `zend_compile_top_stmt(CG(ast))`, after parsing and op-array
initialization. Its exact caller within statement compilation is not yet
identified.

Firmware implementation commit: `c8d05038ba0fdcb9f7dbd3379d22155efe47145e`

Raw capture: `reviews/191-stage-189-raw-serial.log`

SHA-256:
`5ed2cc886628058a37bcb5426b8bae16e44ad3771e6c000687d75721ee3abebe`

Capture length: 22,033 bytes, 158 lines.

## Hardware result

The 1 KiB compiler arena, 1 KiB VM stack, 1 KiB AST arena, full RINIT, and
entry into script compilation all succeeded again. The final new marker
sequence was:

```text
MP:ZC:AST
MP:ZC:PARSE:B
MP:ZC:PARSE:A
MP:ZC:OPARR:B
MP:ZC:OPARR:A
MP:ZC:STMT:B
malloc 32768 failed to allocate memory
*** PANIC
```

`MP:ZC:STMT:A` and `MICROPHP_RUNTIME_OK` did not appear. Therefore the parse
and initial op-array allocations completed, and the failing allocation is
inside `zend_compile_top_stmt(CG(ast))`. The captured panic line is incomplete
at the end of the serial stream; it does not indicate recovery.

Source inspection shows `zend_compile_top_stmt()` recursively walks the top
statement list, then calls `zend_compile_stmt()` for an ordinary statement.
The 77-byte script is an `echo` expression, whose `zend_compile_echo()` calls
`zend_compile_expr()` and then `zend_emit_op()`. The current markers do not
distinguish these steps. The 32 KiB request must not be attributed to one of
them until measured.

## Next instruction for Claude Code

Add one narrow, off-by-default diagnostic patch to split the statement
compilation path. Keep all 28 current diagnostic settings and memory sizes.

1. In `Zend/zend_compile.c::zend_compile_top_stmt()`, put compact markers
   immediately before and after its `zend_compile_stmt(ast)` call in the
   ordinary-statement branch. The root statement-list recursion should retain
   its existing behavior.
2. In `Zend/zend_compile.c::zend_compile_echo()`, mark entry immediately
   before `zend_compile_expr(&expr_node, expr_ast)`, then mark after that call,
   and after `zend_emit_op(...)`. Short distinct names are sufficient, for
   example `MP:CTS:STMT:B/A` and `MP:CE:EXPR:B/A`, `MP:CE:EMIT:A`.
3. Use the existing `microphp_compact_marker()` helper. Keep every call under
   one new off-by-default flag, with a self-contained declaration. No long
   formatted heap report or allocator logging in the hot path.
4. Do not change the compiler arena, VM stack, AST arena, object store,
   symbol table, embedded script, module set, heap boundary, or linker
   layout. Do not shrink 32 KiB before its exact allocation path is known.
5. Build from a clean checkout with all current 28 flags plus the new flag.
   Verify all patches and 29 flags, marker presence, zero unresolved symbols,
   ELF/UF2 sizes, UF2 SHA-256, and the 77-byte script. Commit the
   implementation and report for Codex review; do not flash this stage.

The next hardware capture should distinguish a failure before reaching
`zend_compile_echo()`, inside expression compilation, or during/after opcode
emission. Use the marker sequence to choose the next source inspection rather
than assuming a 32 KiB initial buffer can be reduced safely.
