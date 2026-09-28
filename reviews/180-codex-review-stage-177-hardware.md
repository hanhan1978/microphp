# Codex review — Stage 177 hardware result and next direction

Date: 2026-09-29

## Verdict

**Stage 177 correctly reached the AST-arena boundary, but the 1KiB arena could
not be allocated because the earlier 4KiB compiler arena had already caused
the Pico heap to consume its final 8KiB growth block. Preserve the AST change
and reduce only the compiler arena's initial growth quantum.**

Implementation commit: `642e3495c4382e7afff78d483092d29000302c3d`

Approval commit: `cccb59b83907599fc74bda05d76b7c64ad82cdbd`

Hardware artifact:

- path: `/tmp/microphp-review-177/build/platform/microphp.uf2`
- SHA-256: `6218ac0dc8a32cfcde5b70d582a15905daf5126ec417ef6e6772fdfeb5ce3c2d`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 195 seconds after USB serial enumeration
- raw transcript: `reviews/179-stage-177-raw-serial.log`
- transcript size: 21,813 bytes, 154 newline-terminated lines
- transcript SHA-256:
  `a5d599b92e257e1b8f031c8df781f70ef462a321ad56bbac1c5df796d6a8f496`

## Hardware result

PHP initialization and request initialization again succeeded. Script
compilation then produced:

```text
MicroPHP: PHP initialized; executing embedded script.
malloc 1024 failed to allocate memory
*** PANIC ***
```

`MP:ZC:AST` did not appear, so the failure is the new
`zend_arena_create(1024)` itself, before parsing.

## Heap evidence and direction

Before `init_compiler()`, the heap break was `0x2007e000`, leaving 8,192 bytes
to the configured stack limit. The existing small compiler-arena diagnostic
requests 4KiB. Including allocator metadata, that request does not fit in one
4KiB lower-level growth unit, so the Pico heap grows by 8,192 bytes:

```text
last_sbrk_incr=8192
last_sbrk_result=2007E000
brk=20080000
remaining_to_stack_limit=0
```

The compiler arena then remains alive for request compilation. Consequently,
the later 1KiB AST arena has no uncommitted SRAM available. Reducing the AST
arena below 1KiB would only work around the symptom and leave no useful room
for op-array construction. The compiler arena itself already uses Zend's
linked-block growth path, so reducing its initial quantum from 4KiB to 1KiB is
the appropriate next isolated change. A roughly 1KiB request should fit in a
4KiB lower-level growth unit, preserving about 4KiB for AST/op-array work.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_TINY_COMPILER_ARENA`

In `init_compiler()` in `Zend/zend_compile.c`:

1. Give the new flag precedence over `MICROPHP_DIAG_SMALL_COMPILER_ARENA`:

   ```c
   #if defined(MICROPHP_DIAG_TINY_COMPILER_ARENA)
       CG(arena) = zend_arena_create(1024);
   #elif defined(MICROPHP_DIAG_SMALL_COMPILER_ARENA)
       CG(arena) = zend_arena_create(4 * 1024);
   #else
       CG(arena) = zend_arena_create(64 * 1024);
   #endif
   ```

2. Preserve the existing 4KiB diagnostic path and original 64KiB path
   unchanged. Keep both flags active in the candidate so precedence is tested
   explicitly.
3. Reuse the existing `MP:IC:ARENA` marker; add no new marker.
4. Do not change `zend_arena_create()`, arena allocation/growth/destruction,
   the 1KiB AST arena, parser/compiler structures, source script, VM stack,
   allocator, or stack boundary.
5. Add patch 050 after the existing 49 patches. Update the series,
   `PORTING.md`, and reproducible flag example. Keep it off by default.

Build with all 25 Stage 177 flags plus
`MICROPHP_DIAG_TINY_COMPILER_ARENA=1`, exactly 26 active definitions. Keep both
detailed telemetry flags absent. Report commit, 50-patch order/count,
flags/count in PHP and platform compilation, ELF/UF2 sizes and SHA-256,
unresolved symbols, the 77-byte script, `MP:IC:ARENA`, `MP:ZC:AST`, and prior
markers. Do not flash hardware during implementation.

## Expected hardware discriminator

The next run should show `MP:IC:ARENA` while leaving measurable space below
`0x20080000` after `init_compiler()`. It should then reach script compilation
and emit `MP:ZC:AST`. Continue through parsing, op-array construction,
execution, output, or the next exact failure. Full success requires both
`MICROPHP_RUNTIME_OK` and `MicroPHP: script executed successfully.`. Do not
combine another memory change.
