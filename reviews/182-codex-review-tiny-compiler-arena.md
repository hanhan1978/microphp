# Stage 181 Codex review: tiny initial compiler arena

## Verdict

**Approved for hardware testing. No blocking findings.**

Commit reviewed: `777f0e7571f2cc6c9d281f83d0d4829fa4037efe`

The change is narrow and matches the requested diagnostic. When
`MICROPHP_DIAG_TINY_COMPILER_ARENA` is enabled, `init_compiler()` creates a
1 KiB arena. The existing 4 KiB diagnostic and the upstream 64 KiB default are
preserved. The tiny setting intentionally has precedence when both tiny and
small settings are enabled.

## Independent verification

A clean checkout was built separately under `/tmp/microphp-review-181` with
all 26 current diagnostic definitions.

- Patch count: 50
- Diagnostic definitions observed in the build: 26
- PHP static library: linked
- Pico firmware: linked
- Undefined symbols: 0
- ELF text: 2,321,060 bytes
- ELF data: 0 bytes
- ELF bss: 93,460 bytes
- ELF total: 2,414,520 bytes (`0x24d7b8`)
- UF2 size: 4,634,624 bytes
- Embedded minimal script remains 77 bytes
- `MP:IC:ARENA` and `MP:ZC:AST` are present in the firmware
- Main repository working tree was clean before this review

The independent UF2 SHA-256 was
`5d64d860e1eda064f0c738adace2f248d12128d61e1b6a360fb9f372f7f37786`.
It differs from the implementation build SHA-256
`a7cb02fb4119197a223f5db915180110763eed9ee6cde94c5ce520954ccdd688`,
while size and section totals are identical. This is consistent with the
known build date/time bytes and is not a blocker.

## Next instruction for Claude Code

Do not make another source change yet.

1. Use the Stage 181 artifact built from commit `777f0e7` with the same 26
   diagnostic definitions.
2. Flash `build/platform/microphp.uf2` to the Pico 2 W in BOOTSEL mode.
3. Capture the complete USB serial output from reset until output stops.
4. Save the raw, unedited capture under `reviews/` and record its SHA-256.
5. Report the last marker reached, every allocator failure line, and all
   `MP:HEAP` / `MP:SBRK` lines from the interval beginning immediately before
   `MP:IC:ARENA`.
6. Check specifically whether execution reaches:
   - `MP:IC:ARENA`
   - `MP:ZC:AST`
   - the next compile/eval boundary
   - `MICROPHP_RUNTIME_OK`
7. Commit only the hardware evidence and report. Do not introduce a new memory
   reduction until the trace identifies the next failing allocation.

Success for this step is either `MICROPHP_RUNTIME_OK`, or a trace that proves
the exact next boundary and requested allocation size after the 1 KiB initial
compiler arena.
