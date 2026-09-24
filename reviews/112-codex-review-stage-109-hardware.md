# Stage 109 Hardware Review: 4 KiB compiler arena cannot be allocated

Date: 2026-09-24

## Verdict

Stage 109's compact markers worked. The hardware run conclusively shows that
the Stage 101 4 KiB initial compiler arena itself cannot be allocated with the
current persistent startup footprint.

The unedited 104-line transcript is preserved as
`reviews/111-stage-109-raw-serial.log`.

## Hardware evidence

The independently reviewed Stage 109 UF2 (SHA-256
`9dca71011d4aa79420abd1474b58202511e9518d93a41daa639ffa22f68b51fb`)
was loaded with picotool. A privileged serial reader was active before reboot
and captured for 180 seconds.

The final complete compact marker is:

`MicroPHP: MP:ZA:IC:B`

It is immediately followed by:

`malloc 4096 fai...`

No `MP:IC:ARENA` marker appears. Because that marker is placed immediately
after the complete `CG(arena) = zend_arena_create(4 * 1024)` assignment, the
evidence proves the 4 KiB allocation did not complete. The earlier ambiguity
caused by the long heap-report write is resolved.

Do not shrink the compiler arena further. Persistent module-startup memory must
be recovered.

## Selected recovery target: `user_streams`

Two prior hardware transcripts (`reviews/099` and `reviews/103`) independently
show the same allocation change around standard's `user_streams` MINIT:

- before: break `0x2007f000`, 4,096 bytes remaining
- after: break `0x20080000`, 0 bytes remaining

Thus `PHP_MINIT(user_streams)` consumes exactly the final 4 KiB heap page that
the compiler arena now needs.

Source inspection confirms:

- `PHP_MINIT(user_streams)` registers the userspace stream-wrapper resource
  destructor and the `stream_wrapper_register`/unregister/restore symbols.
- There is no matching user-streams MSHUTDOWN, RINIT, or RSHUTDOWN submodule
  call requiring lifecycle symmetry.
- The currently active curated standard function table exposes only `count`
  and `strtoupper`; none of the userspace stream-wrapper functions are exposed.
- User-defined stream wrappers are outside the current minimum embedded PHP
  execution target.

This is an evidence-backed, isolated 4 KiB recovery candidate.

## Next implementation instruction

Add one new off-by-default diagnostic switch in a new patch, for example:

`MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE`

When enabled, skip only `BASIC_MINIT_SUBMODULE(user_streams)` inside
`PHP_MINIT_FUNCTION(basic)`. When disabled, preserve upstream PHP 8.5 behavior
exactly.

Requirements:

1. Do not remove `main/streams/userspace.c` from compilation in this stage.
2. Do not alter generic streams, built-in URL wrappers, stream contexts,
   standard/user filters, or any other standard submodule.
3. Do not change the 4 KiB compiler arena or shrink it further.
4. Do not combine another memory reduction with this patch.
5. Add a clear skipped marker under the new flag. Reuse the existing
   allocation-free diagnostic reporting infrastructure; avoid adding another
   helper.
6. Document that the active curated function table omits all three PHP-visible
   userspace wrapper registration functions, preventing an exposed API from
   depending on the skipped resource type in this candidate.
7. Keep Stage 109's quiet twelve flags, continue omitting
   `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`, and add this switch as the
   thirteenth candidate flag.
8. Build diagnostics-off and thirteen-flag candidate configurations from a
   clean pinned PHP 8.5 tree. Confirm all patches apply, compile commands carry
   the intended flags, the omitted telemetry flag remains absent, the embed
   library and Pico firmware link, and the ELF has no unresolved symbols.
9. Record ELF sizes, warning status, required symbols, and candidate UF2 hash.
10. Do not flash hardware during the implementation stage.

## Next hardware interpretation

After independent review, the hardware transcript should first prove that the
skip leaves at least one page available at the end of module startup. Then use
the compact markers:

- `MP:IC:ARENA` proves the recovered page satisfies the 4 KiB compiler arena.
- Later compact markers identify any subsequent `init_compiler()` boundary.
- `MP:IC:EXIT` and `MP:ZA:IC:A` prove `init_compiler()` completes.
- Continue through the existing `zend_activate()` markers to the next unmatched
  operation.

If the arena still fails, do not shrink it; investigate why the expected 4 KiB
was not recovered. Do not combine the hardware-evidence commit with a source
change.
