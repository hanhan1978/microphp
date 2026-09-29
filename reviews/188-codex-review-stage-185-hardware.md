# Stage 185 hardware review: 1 KiB VM stack

## Verdict

**Hardware evidence accepted. The 1 KiB VM stack worked; execution advanced
through RINIT and into compilation of the embedded PHP script.** The next
failure is a 32,768-byte allocation after AST arena creation. Its caller is
not yet established by the current markers.

Firmware implementation commit: `ca57d4c3ca7f582bef6471fcee814d3481aa488c`

Raw capture: `reviews/187-stage-185-raw-serial.log`

SHA-256:
`748eef1b6fe52bad46dd1fc56c292aaa8760a57a534322ab85c0827af264baa9`

Capture length: 21,895 bytes, 151 lines. The last line has no newline; the
serial stream stopped after `malloc 32768 failed to allocate memory`. Treat
the missing panic text as a capture limit, not as evidence of recovery.

## Observed sequence

- MINIT completed.
- `init_compiler()` completed with heap break `0x2007f000` and 4,096 bytes
  remaining to the configured stack limit.
- `MP:IE:VMSTACK` and `MP:IE:OBJSTORE` appeared.
- `init_executor()`, `zend_activate()`, and request RINIT completed. The heap
  break remained `0x2007f000` after those steps.
- `MicroPHP: PHP initialized; executing embedded script.` appeared.
- `MP:ZC:AST` appeared, proving that the diagnostic 1 KiB AST arena was
  created successfully.
- The next captured event was `malloc 32768 failed to allocate memory`.
- `MICROPHP_RUNTIME_OK` and `MicroPHP: script executed successfully.` did not
  appear.

The previous Stage 181 stopped before `MP:IE:VMSTACK` at the 4 KiB VM-stack
request. Stage 185 crossed that boundary and reached compilation. The source
shows `MP:ZC:AST` immediately after `CG(ast_arena) =
zend_arena_create(1024)` in `Zend/zend_language_scanner.l::zend_compile()`;
the next large block is `zendparse()`, followed by op-array setup and AST
compilation. The current trace does **not** distinguish which of those later
steps requested 32 KiB. Do not attribute this failure to the AST arena's
creation: its success marker is present.

## Next instruction for Claude Code

Add one narrow, off-by-default compilation-boundary diagnostic. Preserve the
27 current settings and all memory sizes.

1. In `Zend/zend_language_scanner.l::zend_compile()`, add an
   allocation-free compact marker immediately before `zendparse()` and another
   immediately after its return. Use unique short names such as
   `MP:ZC:PARSE:B` and `MP:ZC:PARSE:A`.
2. If parsing completes, add similarly short markers around op-array
   initialization and `zend_compile_top_stmt(CG(ast))` so the next hardware
   capture can distinguish parser, op-array setup, and AST compilation.
   Markers must not allocate or print heap reports.
3. Keep the markers under a new off-by-default diagnostic flag in one new
   numbered patch. Do not edit generated `zend_language_scanner.c` as a source
   patch; confirm the build regenerates it from `.l` with the markers.
4. Keep the 1 KiB compiler arena, 1 KiB VM stack, 1 KiB AST arena, object
   store, symbol table, script, module set, heap boundary, and linker layout
   unchanged. Do not reduce a 32 KiB allocation before its caller is proven.
5. Run a clean build with all existing 27 flags plus the new flag. Verify the
   new markers are present in the ELF, all patches apply, all 28 flags reach
   PHP and platform compilation, and the firmware links without unresolved
   symbols. Record sizes, UF2 SHA-256, and the 77-byte script.
6. Commit the implementation and report for Codex review. Do not flash in
   this implementation stage.

The next hardware trace should identify which exact compiler interval
contains the 32 KiB request. If `MP:ZC:PARSE:B` appears but
`MP:ZC:PARSE:A` does not, investigate parser or lexer allocations first. If
both appear, use the later markers to identify the next interval before
changing allocation sizes.
