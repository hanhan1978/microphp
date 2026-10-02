# Stage 222 correction hardware review: request intern-table insertion

## Verdict

**Hardware evidence accepted.** The 32,768-byte allocation failure occurs inside `zend_hash_add_new()` while adding the true-arm string literal to the request intern table. This now justifies a narrowly scoped experiment reducing that table's initial capacity; it does not justify changing the permanent table or the general hash allocator.

Corrected firmware implementation commit: `9a6d74913d076c479fa8578b67bf469d97961722`.
Approval commit: `8f70775`.
Flashed UF2 SHA-256: `f74e380dd2ecb7ca125def25014cbef532dcd00516ff1a4d72fa3585171ed4f5`.

The unedited `reviews/225-stage-222fix-raw-serial.log` is 16,017 bytes, 147 lines, SHA-256 `954e7221b72492a51ceeea622da292c26960b987e29d88102f8e42e5b412bedd`. Its relevant sequence is complete, though the final panic message cuts off after `Out of memo`:

```text
MP:IL:STR:B
MP:NSR:B
MP:NSR:PERM:MISS
MP:NSR:REQ:MISS
MP:NSR:COPY:B
MP:NSR:COPY:A
MP:NSR:ADD:B
MP:AIS:HASH:B
malloc 32768 failed to allocate memory
*** PANIC ***
```

`MP:AIS:HASH:A`, `MP:NSR:ADD:A`, `MP:IL:STR:A`, and `MICROPHP_RUNTIME_OK` did not appear. `MP:AIS:HASH:B` appears only once in this capture, confirming the correction prevented the permanent-startup log flood. Both lookups missed, the optional string copy completed, and the failure happened during the request-table hash insertion.

Source inspection: `zend_interned_strings_activate()` initializes `CG(interned_strings)` through `zend_init_interned_strings_ht()`, whose `zend_hash_init(..., 1024, ..., permanent)` sets a 1024-entry initial capacity. The request table's backing storage is allocated lazily on first insertion. That combination plausibly explains why the first request string insertion cannot fit into the remaining heap. The `malloc 32768` message may reflect a lower-level allocation chunk, so do not equate it to `HT_SIZE_EX(1024, ...)` without direct accounting.

## Next instruction for Claude Code

Make one reversible, off-by-default experiment that reduces **only the request intern table's initial capacity** from 1024 to 16 entries. Leave the permanent table at 1024 and leave `zend_hash_add_new()`, Zend's hash growth policy, string interning semantics, and all other memory sizes unchanged.

1. Add one narrow patch in `Zend/zend_string.c::zend_init_interned_strings_ht()` under a new flag such as `MICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE`. When the flag is enabled, pass capacity 16 to `zend_hash_init()` only if `permanent == false`; pass 1024 when `permanent == true`. When the flag is disabled, preserve the original `zend_hash_init(interned_strings, 1024, NULL, _str_dtor, permanent)` behavior exactly.
2. Keep the quiet 32-flag Stage 222 correction profile and its boundary markers, adding only the new flag (33 total). Keep all 58 existing patches active; this becomes patch 059. The 77-byte script, module set, heap boundary, compiler arena, VM stack, AST arena, object store, and symbol table stay unchanged. Document that HashTable can grow later if needed; this is an initial-capacity experiment, not a fixed capacity.
3. Clean-build with all 59 patches and 33 flags passed to PHP and Pico compilation. Verify the permanent and request branches from source, marker presence, zero unresolved symbols, ELF/UF2 sizes and SHA-256, and the unchanged 77-byte script. Commit the implementation and report for Codex review; do not flash during implementation.

The next hardware result should show whether `MP:AIS:HASH:A` and subsequent compile/runtime markers appear after this smaller initial request table. If another allocation fails, preserve that raw trace and investigate its new caller before changing any other size.
