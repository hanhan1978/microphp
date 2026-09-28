# Stage 181 hardware review: 1 KiB compiler arena

## Verdict

**Hardware evidence accepted. The diagnostic worked and moved the failure to
the first VM-stack allocation in `init_executor()`.**

Firmware source commit: `777f0e7571f2cc6c9d281f83d0d4829fa4037efe`

Raw capture: `reviews/183-stage-181-raw-serial.log`

SHA-256:
`18a1974e49f827210ce5e3cfc478264846b2a1d17047c447929d2446ee0b8965`

## Hardware result

The complete 122-line, 16,935-byte capture shows:

- MINIT completed.
- RINIT entered `zend_activate()`.
- `MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, and
  `MP:IC:EXIT` all appeared.
- The heap break after `init_compiler()` was `0x2007f000`, with 4,096 bytes
  remaining to the configured stack limit.
- Execution reached `zend_activate: before init_executor`.
- The next event was `malloc 4096 failed to allocate memory` and panic.
- `MP:IE:VMSTACK` did not appear.
- `MP:ZC:AST` and `MICROPHP_RUNTIME_OK` did not appear.

This is a clear improvement over Stage 177. The previous 4 KiB compiler arena
caused an 8 KiB heap growth and exhausted the remaining SRAM before compilation.
The new 1 KiB arena caused one 4 KiB heap growth and left one 4 KiB page.

Source localization is unambiguous: under
`MICROPHP_DIAG_SMALL_VM_STACK`, `init_executor()` next calls
`zend_vm_stack_init_ex(4 * 1024)`, and the marker is emitted only after that
call. The observed 4,096-byte failure before `MP:IE:VMSTACK` matches that
allocation exactly.

## Next instruction for Claude Code

Add one narrow, off-by-default diagnostic for a 1 KiB initial VM-stack page.

1. Introduce `MICROPHP_DIAG_TINY_VM_STACK` in a new numbered patch.
2. In `Zend/zend_execute_API.c::init_executor()`, make it call
   `zend_vm_stack_init_ex(1 * 1024)` when the new setting is enabled.
3. Give the new 1 KiB setting precedence over the existing
   `MICROPHP_DIAG_SMALL_VM_STACK` 4 KiB setting when both are enabled.
4. Preserve the existing 4 KiB diagnostic and the upstream default path
   byte-for-byte when the new setting is disabled.
5. Reuse the existing allocation-free `MP:IE:VMSTACK` marker immediately
   after the selected VM-stack initialization. Add no verbose marker.
6. Keep all 26 current diagnostic settings enabled and add the new setting as
   the 27th. Keep both old and new VM-stack settings enabled to test precedence.
7. Do not change the 1 KiB compiler arena, object store, symbol table, AST
   arena, embedded script, heap boundary, linker layout, or module set.
8. Run a clean `prepare-php` and `php` build, verify all 51 patches apply,
   verify all 27 settings reach both PHP and platform compilation, and verify
   zero unresolved symbols.
9. Record ELF/UF2 sizes, UF2 SHA-256, the 77-byte embedded script, and marker
   presence in the implementation report.
10. Commit the implementation and report, but do not flash hardware yet.

The expected next hardware result is that `MP:IE:VMSTACK` appears. The 1 KiB
request should fit within the final 4 KiB heap page and may leave enough space
inside that page for the already reduced object store and later compiler data.
If it still fails, preserve the exact allocator request and boundary as the
next diagnostic evidence rather than combining additional reductions.
