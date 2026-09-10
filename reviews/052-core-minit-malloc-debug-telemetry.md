# Stage 052 (reviews/051 next stage) — Core MINIT malloc-debug failure telemetry

Date: 2026-09-10

Status: enabled the Pico SDK's own `PICO_DEBUG_MALLOC` instrumentation
path (`platform/pico/CMakeLists.txt`, no `php-src` patch needed this
stage) so the failing `malloc`/`calloc`/`realloc` call's requested byte
count prints immediately before `pico_malloc/malloc.c`'s `check_alloc()`
panics — closing the observability gap reviews/051 identified in Stage
050's `_sbrk`-wrap-only telemetry, whose static failure counters are
recorded but never printed once the panic fires. Stage 050's `patches/021`
markers and `platform/pico/heap_probe.c`'s `_sbrk` telemetry are kept
unchanged, per the review's explicit instruction. Corrected
`reviews/050-core-minit-heap-localization.md`'s incorrect claim that the
post-failure counters would be visible via a later checkpoint. All
twenty-one patches still apply cleanly; the firmware still builds,
links, and fits within internal FLASH/RAM with zero unresolved symbols.
**This stage's newly built UF2 has not yet been flashed or observed on
real hardware** — the connected Pico 2 W is in application-USB mode
(`2e8a:0009`), and the flash-and-capture cycle is the next action for
whoever has physical hardware access.

## Result

- `platform/pico/CMakeLists.txt`'s `microphp` target now defines
  `PICO_DEBUG_MALLOC=1` and `PICO_DEBUG_MALLOC_LOW_WATER=0x20078000`.
  No `php-src` patch was needed: `Zend/zend_default_classes.c` and
  `Zend/zend_builtin_functions.c`'s existing Stage 050 markers
  (`patches/021`) and `platform/pico/heap_probe.c`'s `_sbrk` wrap are
  unchanged.
- All twenty-one patches apply cleanly; the full clean pipeline
  (`apply-patches.sh` → `prepare-php` → `build.sh php`) exits 0;
  `pico_malloc/malloc.c` (an `INTERFACE` source of the SDK's
  `pico_malloc` component, compiled as part of the `microphp` target
  itself with `microphp`'s own compile definitions — confirmed by
  reading `pico_malloc/CMakeLists.txt` directly, not assumed) compiles
  with zero new warnings under `PICO_DEBUG_MALLOC=1`.
- The Pico firmware link succeeds; `microphp.elf`/`.uf2`/`.bin`/`.hex`
  are all regenerated; `arm-none-eabi-nm -u` on the final ELF is still
  empty (zero unresolved symbols); `arm-none-eabi-nm` (unfiltered)
  confirms `__wrap__sbrk` and `microphp_heap_report` are both still
  present in the final image, alongside `__wrap_malloc` (pico_malloc's
  own wrap, now compiled with its debug-print branches active).
- FLASH usage: 2,697,164/4,194,304 bytes (64.3%, 1,497,140 bytes free).
  Main-bank RAM usage: 104,868/524,288 bytes (20.0%, 419,420 bytes
  free) — both essentially unchanged from Stage 050. No FLASH/RAM
  overflow diagnostic appeared.
- Instrumented `microphp.uf2` SHA-256:
  `c852dfc7d01d275a10f476eea2e943d6cad673fe37c2eb8265694f5b9fcab7ad`.
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.
- Corrected `reviews/050-core-minit-heap-localization.md`'s "Steps
  needed for hardware verification" section, which had incorrectly
  claimed a hardware transcript could show `sbrk_fails`/`last_sbrk_incr`
  "at the point of failure" — struck through and replaced with a note
  pointing to this stage's fix, per reviews/051's explicit instruction
  (item 5).

## Starting point

`reviews/051-codex-review-core-minit-heap-telemetry.md` accepted Stage
050's Core-substep markers and `_sbrk` telemetry as "useful and
correctly linked," but requested changes before hardware acceptance: an
independent rebuild confirmed the design, but identified a blocking
observability gap. `__wrap__sbrk()` records a failing `_sbrk` call's
data (`last_sbrk_incr`, `last_sbrk_result`, `sbrk_fail_count`) into
static variables, but when the underlying allocator returns `NULL`,
`pico_malloc/malloc.c`'s `check_alloc()` calls `panic("Out of memory")`
immediately — execution never returns to Core's registration function,
so its matching `microphp_heap_report("after ...")` call (which would
have printed those variables) never runs. The review confirmed the
recursion-safety argument for `__wrap__sbrk()` and the ordinary
checkpoint `printf`s was sound and should be kept, and directed making
the failing allocation's operation and requested byte count visible
*before* the panic, preferring the Pico SDK's own `PICO_DEBUG_MALLOC`
path over a second malloc wrapper.

## Investigation (per the review's required reading)

- **`pico_malloc/malloc.c`** (re-read, focusing on the debug-print
  branches this time): every one of `WRAPPER_FUNC(malloc)`,
  `WRAPPER_FUNC(calloc)`, and `WRAPPER_FUNC(realloc)` has a
  `#if PICO_DEBUG_MALLOC` block that runs *before* `check_alloc()`:
  ```c
  #if PICO_DEBUG_MALLOC
      if (!rc) {
          printf("malloc %d failed to allocate memory\n", (uint) size);
      } else if (((uint8_t *)rc) + size > (uint8_t*)PICO_DEBUG_MALLOC_LOW_WATER) {
          printf("malloc %d %p->%p\n", (uint) size, rc, ((uint8_t *) rc) + size);
      }
  #endif
      check_alloc(rc, size);
  ```
  The failure branch (`if (!rc)`) is gated only on `PICO_DEBUG_MALLOC`
  itself, not on `PICO_DEBUG_MALLOC_LOW_WATER` — so enabling
  `PICO_DEBUG_MALLOC=1` alone is sufficient to make the failing
  allocation's requested size print unconditionally, regardless of the
  low-water threshold's value. The `else if` branch (a *successful*
  allocation whose end address exceeds `PICO_DEBUG_MALLOC_LOW_WATER`)
  is what makes the second `check_alloc()` panic path (a non-null
  result that would still cross `__StackLimit`) observable.
- **`pico/malloc.h`**: `PICO_DEBUG_MALLOC` defaults to `0`;
  `PICO_DEBUG_MALLOC_LOW_WATER` defaults to `0` — meaning if
  `PICO_DEBUG_MALLOC` were enabled with the default low-water of `0`,
  *every* successful allocation would print (any non-null pointer's
  address is greater than `0`), directly violating the review's own
  "successful ordinary allocations are not all printed" requirement.
  This is exactly why the review's item 3 asks for a "suitable
  low-water threshold."
- **`pico_malloc/CMakeLists.txt`**: `pico_malloc` is an `INTERFACE`
  library — `target_sources(pico_malloc INTERFACE
  ${CMAKE_CURRENT_LIST_DIR}/malloc.c)` — meaning `malloc.c` is compiled
  as a source file of whatever target links against it (here,
  `microphp`), with *that* target's own compile definitions, not a
  separately pre-built static library with fixed definitions from the
  SDK's own build. This is why adding `PICO_DEBUG_MALLOC=1` to
  `microphp`'s own `target_compile_definitions` is sufficient — no SDK
  vendor file needed modification, matching the review's explicit
  preference.
- **Board memory map** (established since reviews/044): `RAM` is
  `0x20000000`, length `0x00080000`, so `__StackLimit` = `0x20080000` on
  this board's linker script. `0x20078000` (32 KB below that) was chosen
  as `PICO_DEBUG_MALLOC_LOW_WATER` — a heuristic threshold, not derived
  from any hard requirement, that surfaces successful allocations only
  in the final approach to exhaustion rather than from the start of the
  program. It does **not** gate the unconditional failure-print branch
  above, so the critical, review-mandated visibility does not depend on
  this value being well-tuned.

## Chosen change

`platform/pico/CMakeLists.txt`: added
```cmake
target_compile_definitions(microphp PRIVATE
    PICO_DEBUG_MALLOC=1
    PICO_DEBUG_MALLOC_LOW_WATER=0x20078000
)
```
immediately after the existing `_GNU_SOURCE`/
`ZEND_ENABLE_STATIC_TSRMLS_CACHE=1` block, with a comment explaining the
choice and referencing this review. No other file changed. Stage 050's
`patches/021` (Core-substep before/after markers) and
`platform/pico/heap_probe.c` (`_sbrk` wrap and
`microphp_heap_report()`) are unchanged — kept per the review's item 1,
since they still provide the cumulative-trend view across checkpoints
that `PICO_DEBUG_MALLOC` alone does not (a single failure print shows
the failing request in isolation; the existing before/after heap reports
around it show the trend leading up to it).

### Recursion-safety argument for the newly enabled printf calls (review item 4)

`PICO_DEBUG_MALLOC`'s `printf()` calls run *inside*
`WRAPPER_FUNC(malloc)`/`calloc`/`realloc`, after the underlying
allocation attempt already completed (success or failure) and after
`MALLOC_EXIT` has already run (releasing pico_malloc's mutex, if any —
and in this build, `PICO_USE_MALLOC_MUTEX` is not forced on, since
`microphp` does not link `pico_multicore`, so `MALLOC_ENTER`/
`MALLOC_EXIT` compile to plain no-ops here, confirmed via
`pico/malloc.h`'s own `#if LIB_PICO_MULTICORE && !defined(...)` guard —
there is no mutex to hold or deadlock on in this specific build). This
is, by definition, "printing from inside an allocator" — but it is safe
in this specific boot phase for a reason that does not generalize to
every possible call site: by the time execution can reach Core's MINIT
at all, `main()`'s very first line
(`printf("MicroPHP: initializing PHP (embed SAPI)...\n")`) and dozens of
further phase markers from `patches/019`/`020`/`021` have already
printed successfully. Newlib's stdio streams allocate their line buffer
lazily on first use; that first use happened at the very top of
`main()`, at a point where heap usage is minimal and malloc trivially
succeeds. By the time `PICO_DEBUG_MALLOC`'s own `printf("malloc %d
failed...")` runs, `stdout`'s buffer already exists and is stable, and
the format specifiers used throughout (`%d`, `%p`) do not themselves
require any further heap allocation to format. This printf call
therefore cannot recurse into `malloc()` merely to establish its own
output buffer — the one scenario that would create genuine reentrancy
risk here.

## Patch dependencies

Independent of every other patch — this is a pure CMake compile-
definition change to the platform layer, touching no `php-src` file.
Complements `patches/019`/`020`/`021` (kept active, unchanged).

## Before / after evidence

### Build/link outcome

| | Before (Stage 050) | After (this stage) |
|---|---|---|
| Patches applied | 21 (unchanged) | 21 (unchanged) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| `__wrap__sbrk`/`microphp_heap_report` present | yes | yes (unchanged) |
| FLASH usage | 2,696,844 / 4,194,304 (64.3%) | 2,697,164 / 4,194,304 (64.3%) |
| RAM usage (through heap end) | 104,868 / 524,288 (20.0%) | 104,868 / 524,288 (20.0%) |
| New compiler warnings | — | none |

### Real-hardware state at the end of this stage

Not yet observed with this stage's instrumentation. The connected Pico
2 W (application USB `2e8a:0009`, same board identified in every prior
hardware stage) has not yet had this stage's UF2 transferred to it.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive,
   USB ID `2e8a:000f`).
2. Copy `build/platform/microphp.uf2`
   (SHA-256 `c852dfc7d01d275a10f476eea2e943d6cad673fe37c2eb8265694f5b9fcab7ad`)
   onto that drive; the board flashes and reboots automatically into the
   new firmware (application USB `2e8a:0009`, serial `74CBADE893B9FB1E`).
3. Capture serial from
   `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00` from
   before the first `MINIT: module 'Core' starting...` line through
   panic or the next phase marker.
4. Read the transcript for:
   - The last-printed `before <call>`/`MicroPHP: HEAP[...]` line with no
     matching `after <call>` line — identifies the active Core
     registration (unchanged from Stage 050's plan).
   - Immediately before `Out of mem`: a `malloc N failed to allocate
     memory` / `calloc N failed to allocate memory` / `realloc N failed
     to allocate memory` line (from this stage's `PICO_DEBUG_MALLOC`
     path) — names the failing operation kind and its exact requested
     byte count, satisfying the review's hardware acceptance criterion
     directly.
   - Any `malloc N ptr1->ptr2` / `calloc ...` / `realloc ...` lines
     printed in the checkpoints leading up to the failure (from
     `PICO_DEBUG_MALLOC_LOW_WATER`'s success-path branch) — their
     addresses climbing steadily toward `0x20080000` across several such
     lines indicates cumulative exhaustion; a single such line
     immediately followed by the failure print, with a large requested
     size, indicates one oversized final request; if no such success
     line appears at all before the failure print, the failing request
     itself is the first one to approach the boundary, also indicating a
     single large request rather than gradual cumulative exhaustion.

## Scope limits observed

Per the review's explicit prohibitions: no PHP feature was removed;
Stage 050's Core-substep markers and `_sbrk` telemetry were kept, not
replaced; no second `malloc` wrapper was introduced (the Pico SDK's own
existing debug path was used instead, exactly as directed); no external
memory, enlarged RAM assumption, or restored Zend MM was introduced.

## Next stage

Once the real transcript shows the failing allocation's kind and size
(and the accompanying before/after Core-substep markers and `_sbrk`
telemetry establish whether it was cumulative or a single request), the
following stage should investigate and fix only that concrete bare-metal
assumption, then rerun the full runtime test toward
`MICROPHP_RUNTIME_OK`.
