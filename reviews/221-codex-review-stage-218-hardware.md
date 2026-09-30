# Stage 218 hardware review: failure inside string interning

## Verdict

**Hardware evidence accepted.** The 32,768-byte allocation failure occurs inside `zval_make_interned_string()` while inserting the true-arm string literal. Literal-array growth completed earlier and is not the failing operation in this observed run. The exact downstream allocation inside string interning remains to be confirmed.

Firmware implementation commit: `03273b4533e60c1c32a73e528385352954cafc5a`.
Approval commit: `8e422cb`.
Flashed 31-flag UF2 SHA-256: `9eb14810841ec0e95797dda7adcb61a109dc6545b6da353e4df88a6e8861f3fa`.

The unedited `reviews/220-stage-218-raw-serial.log` is 15,847 bytes, 141 lines, SHA-256 `e2edfa91e660eb0c413b9adcf2179a5e6c28eb638c459340d09fe6e64de43968`. Its relevant final sequence is complete:

```text
MP:EOT:GETOP:A
MP:EOT:OP1:B
MP:EOT:OP1:CONST
MP:AL:INS:B
MP:IL:STR:B
malloc 32768 failed to allocate memory
*** PANIC ***
Out of memory
```

`MP:IL:STR:A`, `MP:AL:INS:A`, `MP:EOT:OP1:A`, and `MICROPHP_RUNTIME_OK` did not appear. An earlier `MP:AL:GROW:B`/`:A` pair completed while compiling the condition; no `MP:AL:GROW:B` occurs in the failing true-arm insertion. The constant branch of `SET_NODE` is proven, as is entry into `zval_make_interned_string()`; the failure lies before it returns.

Source inspection shows `zval_make_interned_string()` calls the `zend_new_interned_string` handler. The request handler in `Zend/zend_string.c` checks the permanent and request intern tables, may copy a multiply referenced string, then calls `zend_add_interned_string()`, which calls `zend_hash_add_new()`. The request intern table is initialized with capacity 1024 via `zend_hash_init()` and allocated lazily. That size makes first-insertion hash allocation a plausible explanation for the failure, **not yet an observed allocation site**; the 32 KiB message may be a lower-level allocator chunk rather than the exact hash-table request.

## Next instruction for Claude Code

Add one narrow, reversible, off-by-default diagnostic patch in `Zend/zend_string.c` to distinguish the string-interning branches. Preserve the Stage 218 quiet 31-flag profile, all 57 existing patches, the 77-byte script, and all allocation sizes. Add only the new flag for a 32-flag candidate.

1. In `zend_new_interned_string_request()`, use allocation-free compact markers at entry; after the permanent-table lookup and after the request-table lookup (including distinct fixed markers if either lookup returns an existing string); around the conditional `zend_init_string_for_interning()` copy; and immediately before/after `zend_add_interned_string()`. Keep their existing order and early-return behavior.
2. In `zend_add_interned_string()`, bracket the `zend_hash_add_new()` call with two compact markers under that same flag. A before marker without its after marker would identify hash insertion as the failing operation. Avoid formatted or heap-allocating logging. If the request-handler entry marker is absent despite `MP:IL:STR:B`, document the alternative handler path rather than assuming request storage.
3. Document the request intern table's 1024 initial capacity and lazy allocation as a hypothesis, not a proven cause. Do not shrink the table or change the hash implementation before the hardware trace confirms the insertion boundary.
4. Clean-build with the 31 quiet flags plus the new one passed to PHP and Pico compilation. Verify 58 patches, 32 flags, marker presence, zero unresolved symbols, ELF/UF2 sizes and SHA-256, and the unchanged 77-byte script. Commit the implementation and report for Codex review; do not flash during implementation.

No change to literal-array growth, string interning semantics, compiler arena, VM stack, AST arena, object store, symbol table, heap boundary, module set, or linker layout is justified yet.
