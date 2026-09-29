# Stage 193 hardware review: statement and echo compilation markers

## Verdict

**Hardware evidence accepted after a repeat run.** The 32,768-byte
allocation failure occurs inside `zend_compile_expr()` for the embedded
script's `echo` expression. The exact allocation caller inside expression
compilation remains unknown.

Firmware implementation commit: `e908f70adac97547bcac9eb01ebc63cc1a16ac76`

Raw captures:

- `reviews/195-stage-193-first-raw-serial.log` — 22,010 bytes, 157 lines;
  SHA-256 `af635eb157ac15b21f958ec40d944f07ce83f6610bb62496d2b50ce8593f6463`.
  This stopped partway through printing the next marker (`Micr`) and by itself
  does not locate the allocation.
- `reviews/196-stage-193-repeat-raw-serial.log` — 22,090 bytes, 162 lines;
  SHA-256 `376b9f734328882477f038d6dc2157864dc2e173108b369edde5bf76f1a8e082`.
  This capture has the complete discriminator sequence and failure. A stray
  trailing `O` is retained in the raw file without interpretation.

## Hardware result

The repeat run reached:

```text
MP:ZC:STMT:B
MP:CTS:STMT:B
MP:CE:EXPR:B
malloc 32768 failed to allocate memory
*** PANIC ***
```

`MP:CE:EXPR:A`, `MP:CE:EMIT:A`, `MP:CTS:STMT:A`, and
`MICROPHP_RUNTIME_OK` did not appear. Parsing, op-array initialization,
dispatch into `zend_compile_stmt()`, and entry into `zend_compile_echo()` all
succeeded. The failure is within its `zend_compile_expr(&expr_node, expr_ast)`
call, before the ECHO opcode is emitted.

The 77-byte script has a ternary expression as the operand of `echo`:
`(2 + 2 === 4) ? "MICROPHP_RUNTIME_OK\\n" : "MICROPHP_RUNTIME_FAILED\\n"`.
Source inspection shows `zend_compile_expr()` checks the stack limit, takes a
short-circuit checkpoint, dispatches by AST kind through
`zend_compile_expr_inner()`, and commits that checkpoint. For a conditional
AST, the dispatch enters `zend_compile_conditional()`, which compiles the
condition, emits a conditional jump, compiles the true and false arms, and
emits their opcodes. Current markers cannot identify which of those steps
requests 32 KiB. No source evidence yet supports shrinking that request.

## Next instruction for Claude Code

Add one narrow, off-by-default diagnostic to split this expression path,
preserving all 29 current settings and allocation sizes.

1. Add a compact marker immediately before and after the outer
   `zend_compile_expr_inner(result, ast)` call in
   `Zend/zend_compile.c::zend_compile_expr()`. Since the function is recursive,
   ensure the output remains interpretable, for example by marking only the
   outermost call for this validation script or by adding a fixed, bounded
   depth indicator without allocation. Do not add long formatted reports.
2. Add compact markers in `zend_compile_conditional()` at entry and at least
   after compiling the condition, emitting the conditional jump, compiling
   the true arm, and compiling the false arm. Distinct short names should
   make the last completed step obvious. These calls must be guarded by the
   same new diagnostic flag.
3. Check whether `ZEND_CHECK_STACK_LIMIT` is enabled in this target. If it
   is, include a short marker after `zend_check_stack_limit()` in the
   diagnostic path, so an error before conditional dispatch can be separated
   from the conditional body. Do not alter the stack limit.
4. Keep the compiler arena, VM stack, AST arena, object store, symbol table,
   embedded script, module set, heap boundary, and linker layout unchanged.
   Do not reduce or bypass a 32 KiB allocation until its caller and purpose
   are proven.
5. Build from a clean checkout with all current 29 flags plus the new flag.
   Verify patch application, 30 flags reaching PHP and platform compilation,
   marker presence, zero unresolved symbols, ELF/UF2 sizes, UF2 SHA-256, and
   the 77-byte script. Commit the implementation and report for Codex review;
   do not flash this implementation stage.

The next hardware capture should distinguish an entry-path failure from the
conditional expression's condition, jump emission, or true/false arms. If
the 32 KiB request is in a nested condition compile, use that trace to narrow
further before proposing a memory change.
