# Stage 105 Hardware Review: long boundary report still stalls

Date: 2026-09-16

## Verdict

The quiet Stage 105 candidate was loaded successfully, but the hardware result
is still inconclusive about the 4 KiB compiler arena. Reducing the earlier
standard-MINIT output did not change the final boundary.

The unedited 103-line transcript is preserved as
`reviews/107-stage-105-raw-serial.log`.

## Hardware evidence

The independently reviewed quiet UF2 (SHA-256
`659150ae26508a02277f081164e999951bf98513ab0d4eaec30d8562f48575ca`)
was loaded with picotool. A privileged serial reader was started before reboot
and captured for 180 seconds.

The quiet build reduced the transcript from 145 to 103 lines, confirming that
`MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` was removed. All configured module
MINITs still completed and request startup again reached `zend_activate()`.
`gc_reset()` completed. The final output again truncates during:

`MicroPHP: HEAP[zend_activate: before init_compiler]: ...`

Neither `malloc 4096 failed` nor `zend_activate: after init_compiler` appears.
The identical boundary after removing roughly forty earlier records disproves
the hypothesis that cumulative serial-output volume caused the stall.

## Source finding

`platform/pico/heap_probe.c::microphp_heap_report()` prints the long heap line
with `printf()` and immediately calls `fflush(stdout)`. The truncated record
therefore shows that this final long diagnostic write/flush does not complete
reliably at the zero-headroom boundary. It does not prove whether the following
4 KiB arena allocation succeeds.

## Next implementation instruction: compact `init_compiler()` breadcrumbs

Add one new off-by-default diagnostic switch, for example:

`MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`

Its only purpose is to replace the unreliable long report immediately before
`init_compiler()` and add short, explicitly flushed breadcrumbs inside that
function. Do not change PHP behavior or allocation sizes.

Required implementation:

1. Add a platform helper with external linkage, for example
   `microphp_compact_marker(const char *marker)`, in
   `platform/pico/heap_probe.c`. It must emit one short fixed-prefix line and
   immediately `fflush(stdout)`. It must not allocate, query `_sbrk`, or call
   `microphp_heap_report()`.
2. In `Zend/zend.c`, when the new flag is enabled, replace only
   `microphp_heap_report("zend_activate: before init_compiler")` with a short
   marker such as `MP:ZA:IC:B`. Keep the existing long report when the new flag
   is disabled.
3. Keep the existing long `zend_activate: after init_compiler` report for
   compatibility, but emit a compact `MP:ZA:IC:A` marker immediately before it
   when the new flag is active. The compact marker is the decisive success
   signal even if the following long report stalls.
4. In `Zend/zend_compile.c::init_compiler()`, emit compact markers immediately
   after each of these existing operations, without reordering them:
   - compiler arena creation: `MP:IC:ARENA`
   - `zend_init_compiler_data_structures()`: `MP:IC:DATA`
   - `zend_init_rsrc_list()`: `MP:IC:RSRC`
   - `zend_stream_init()`: `MP:IC:STREAM`
   - final successful exit: `MP:IC:EXIT`
5. Do not add a marker between arena creation and assignment to `CG(arena)`;
   the marker belongs after the complete original assignment statement.
6. Do not change the 4 KiB Stage 101 diagnostic, generic arena behavior, the
   32 KiB AST arena, or any compiler/executor operation.
7. Keep the quiet Stage 105 eleven flags and add this new flag as the twelfth
   candidate flag. Continue omitting
   `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`.
8. Build diagnostics-off and compact-candidate configurations from a clean
   pinned PHP 8.5 tree. Confirm all compile flags, zero unresolved symbols,
   required symbols including the new helper, ELF sizes, warnings, and UF2
   hash.
9. Do not flash hardware during the implementation stage.

The breadcrumbs must be short literal messages. Avoid heap counters and
formatted numeric fields in this diagnostic. The next hardware run will use
the last complete compact marker to distinguish failure of the 4 KiB arena
from failure in one of the later `init_compiler()` operations.

## Expected interpretation

- No `MP:IC:ARENA`: the 4 KiB arena allocation did not complete.
- `MP:IC:ARENA` but no `MP:IC:DATA`: failure is in
  `zend_init_compiler_data_structures()`.
- Later markers localize the corresponding helper.
- `MP:IC:EXIT` and `MP:ZA:IC:A`: `init_compiler()` completed; continue with
  the existing `zend_activate()` phase markers.

Do not combine the hardware-evidence commit with a runtime source change.
