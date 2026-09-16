# Stage 97 Hardware Review: `init_compiler()` 64 KiB arena boundary

Date: 2026-09-16

## Verdict

Stage 97 telemetry is accepted. The real-hardware run identifies the next
allocation boundary precisely: the first statement of `init_compiler()` tries
to allocate the compiler arena with `zend_arena_create(64 * 1024)` and fails.

The unedited 146-line transcript is preserved as
`reviews/099-stage-097-raw-serial.log`.

## Hardware evidence

The independently reviewed Stage 97 UF2 (SHA-256
`5273e2a99cd7ee34d45ed5102240be73300da346540d587d54c758d2828b43af`)
was loaded into the RP2350 Pico 2 W with USB-capable picotool and booted in
application mode.

The transcript confirms:

- All configured module MINITs complete.
- Request startup reaches `zend_activate()`.
- `zend_activate: entry` appears.
- `gc_reset()` completes with no heap-page growth.
- The final complete phase marker is
  `zend_activate: before init_compiler`.
- The next and final serial output is `malloc 65536 failed to allo`.
- No `zend_activate: after init_compiler`, catch marker, or runtime-success
  marker appears.

At the boundary, the allocator reports:

- break: `0x20080000`
- used: 421,800 bytes
- remaining to stack limit: 0 bytes
- successful `_sbrk` calls: 44
- failed `_sbrk` calls before the allocation: 0

Source inspection confirms that the first statement of `init_compiler()` in
`Zend/zend_compile.c` is:

```c
CG(arena) = zend_arena_create(64 * 1024);
```

`zend_arena_create()` passes that size directly to `emalloc()`. The arena
allocator can add another arena block later when the current block is full, so
the 64 KiB value is an initial growth quantum rather than a requirement that
every minimal script must consume 64 KiB at once.

## Interpretation

The Stage 97 markers worked and narrowed the previous compound
`zend_activate()` boundary to a single allocation. No evidence supports
skipping `init_compiler()`; the compiler is required to evaluate the embedded
PHP source. The next experiment should change only the initial compiler-arena
allocation quantum.

This does not yet prove that total free memory is sufficient. The Zend memory
manager may be able to satisfy a small allocation from space inside its
existing pages even though `_sbrk` cannot add another page. A smaller arena is
therefore an evidence-producing experiment. If it succeeds, later arena growth
or the scanner's separate 32 KiB arena may expose the next boundary.

## Next implementation instruction

Add one new off-by-default diagnostic switch in a new patch, for example:

`MICROPHP_DIAG_SMALL_COMPILER_ARENA`

When enabled, change only the initial compiler arena in
`Zend/zend_compile.c::init_compiler()` from 64 KiB to 4 KiB. When disabled,
retain upstream PHP 8.5 behavior exactly. A suitable structure is a local
compile-time constant or a narrowly guarded alternative argument to
`zend_arena_create()`.

Requirements:

1. Do not skip `init_compiler()` or any operation inside it.
2. Do not modify generic `zend_arena_create()` or arena growth behavior.
3. Do not change the separate 32 KiB AST arena in
   `Zend/zend_language_scanner.c` in this stage.
4. Do not add another functional reduction in the same patch.
5. Keep all eleven previously accepted diagnostic flags enabled and add this
   as the twelfth flag for the candidate build.
6. Confirm the diagnostics-off build retains the literal upstream
   `zend_arena_create(64 * 1024)` behavior.
7. From a clean pinned PHP 8.5 tree, verify all patches apply, the PHP embed
   library and Pico firmware link, all twelve flags appear in the actual
   `Zend/zend_compile.c` compile command, and the final ELF has no unresolved
   symbols.
8. Record ELF sizes, required symbols, warnings, and the candidate UF2 hash.
9. Do not flash hardware during the implementation stage.

The implementation report should be the next numbered review document. After
independent review, the hardware run should determine whether the 4 KiB arena
allows `init_compiler()` to complete. If it fails immediately with
`malloc 4096`, the next work must recover startup memory rather than shrinking
this arena further. If it completes, follow the existing phase markers to the
next unmatched operation and make no additional reduction until that evidence
is captured.

## picotool note

Picotool continues to work for loading and rebooting a board already in
BOOTSEL mode. Forced transition from the exhausted application firmware into
BOOTSEL still times out. During this run, serial capture also required root or
`dialout` access to `/dev/ttyACM0`; future capture commands should establish
the privileged reader before rebooting or power-cycling the board.
