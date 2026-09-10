# Stage 050 (reviews/049 next stage) — Core MINIT heap localization instrumentation

Date: 2026-09-10

Status: `patches/021-core-minit-heap-markers.patch` (new, `php-src`) adds
before/after markers around every one of Core MINIT's nine class/
exception/iterator/closure/generator/weakref/attribute/enum/fiber
registration calls plus `register_class_stdClass()`, each paired with a
call into new, allocation-safe heap telemetry
(`platform/pico/heap_probe.c`) that reports the current heap high-water
mark and remaining distance to the Pico SDK's `__StackLimit` via a
non-allocating `_sbrk(0)` query. All twenty-one patches apply cleanly;
the firmware still builds, links, and fits within internal FLASH/RAM
with zero unresolved symbols. **This stage's newly built UF2 has not yet
been flashed or observed on real hardware** — per this project's
established two-role pattern for hardware stages, this session prepares
and verifies the build; the physical flash-and-capture cycle is the next
action, performed by whoever has hardware access, exactly as happened
between Stage 46/reviews/047 and Stage 48/reviews/049.

**Correction (added by Stage 052, per
`reviews/051-codex-review-core-minit-heap-telemetry.md`):** the "Steps
needed for hardware verification" section below incorrectly claimed that
a hardware transcript could show `sbrk_fails`/`last_sbrk_incr`
incrementing "at the point of failure." This is not achievable with this
stage's own instrumentation: `__wrap__sbrk()` records the failing
`_sbrk` call's data into static variables, but `pico_malloc/malloc.c`'s
`check_alloc()` panics immediately once the underlying allocator returns
`NULL`, so execution never returns to any of this stage's Core
registration checkpoints to print those variables — they remain
recorded but permanently unprinted once the panic fires. The two bullet
points under "Read the transcript for" that rely on `sbrk_fails`
incrementing to distinguish a single oversized request from a
non-null-but-crosses-`__StackLimit` allocation do not hold for the
failure mode actually observed (reviews/049's transcript). Stage 052
addresses this gap by enabling the Pico SDK's own `PICO_DEBUG_MALLOC`
path, which prints the failing `malloc`/`calloc`/`realloc` call's
requested byte count *before* `check_alloc()` panics — see
`reviews/052-core-minit-malloc-debug-telemetry.md`.

## Result

- `patches/021-core-minit-heap-markers.patch` adds an `extern void
  microphp_heap_report(const char *phase);` declaration and a call
  immediately before and immediately after each of:
  `zend_register_interfaces()`, `zend_register_default_exception()`,
  `zend_register_iterator_wrapper()`, `zend_register_closure_ce()`,
  `zend_register_generator_ce()`, `zend_register_weakref_ce()`,
  `zend_register_attribute_ce()`, `zend_register_enum_ce()` (all in
  `Zend/zend_default_classes.c`'s `zend_register_default_classes()`;
  `zend_register_fiber_ce()` too, inside the existing `#ifdef
  ZEND_FIBER_SUPPORT` guard, though that macro is undefined on this
  target so it is not compiled here), and
  `zend_register_default_classes()`/`register_class_stdClass()`
  themselves (in `Zend/zend_builtin_functions.c`'s
  `ZEND_MINIT_FUNCTION(core)`).
- `platform/pico/heap_probe.c` (new file) implements
  `microphp_heap_report()` and wraps `_sbrk()` via a new
  `"LINKER:--wrap=_sbrk"` link option on the `microphp` CMake target,
  added alongside `posix_shims.c` in `platform/pico/CMakeLists.txt`.
- All twenty-one patches apply cleanly; `Zend/zend_default_classes.c`
  and `Zend/zend_builtin_functions.c` compile with zero new warnings
  (the one warning present, `zend_types.h`'s pre-existing
  `arg_array.value.ww.w2 may be used uninitialized` inside
  `zend_fetch_debug_backtrace`, is confirmed present in Stage 048's own
  saved build log, unrelated to this change); `heap_probe.c` compiles
  and links with zero warnings, and its `__real__sbrk` reference
  resolves cleanly, confirming the `--wrap=_sbrk` linker option took
  effect.
- The Pico firmware link succeeds; `microphp.elf`/`.uf2`/`.bin`/`.hex`
  are all regenerated; `arm-none-eabi-nm -u` on the final ELF is still
  empty (zero unresolved symbols).
- FLASH usage: 2,696,844/4,194,304 bytes (64.3%, 1,497,460 bytes free).
  Main-bank RAM usage: 104,868/524,288 bytes (20.0%, 419,420 bytes
  free) — both essentially unchanged from Stage 048 (a few hundred
  bytes more, from the added diagnostic strings and telemetry code). No
  FLASH/RAM overflow diagnostic appeared.
- Instrumented `microphp.uf2` SHA-256:
  `2bbf88655fe570b013aa7db88c7f7d106dacf6f2a4497e7001d4ee0f632a9c59`.
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.

## Starting point

`reviews/049-codex-review-module-minit-localization.md` accepted the
Stage 048 per-module MINIT markers and reported flashing the
instrumented firmware to the positively identified Pico 2 W, capturing:

```
...
MicroPHP: MINIT: php_init_config (ini) done.
MicroPHP: MINIT: module 'Core' starting...

*** PANIC ***

Out of mem
```

This replaced the "startup hang" hypothesis with a concrete result:
Pico SDK's allocator panics during the `Core` extension's MINIT. The
review traced Core's MINIT to `zend_register_default_classes()`
(9 sub-registrations) followed by `register_class_stdClass()`, none of
which the existing per-module marker distinguished, and directed adding
finer-grained markers plus heap telemetry to identify the last completed
registration step and whether exhaustion is cumulative or caused by one
outsized request.

## Investigation (per the review's required reading)

- **Core's MINIT structure**: `Zend/zend_builtin_functions.c`'s
  `ZEND_MINIT_FUNCTION(core)` calls exactly two things:
  `zend_register_default_classes()` then `register_class_stdClass()`.
  `Zend/zend_default_classes.c`'s `zend_register_default_classes()`
  calls, in order, `zend_register_interfaces()`,
  `zend_register_default_exception()`,
  `zend_register_iterator_wrapper()`, `zend_register_closure_ce()`,
  `zend_register_generator_ce()`, `zend_register_weakref_ce()`,
  `zend_register_attribute_ce()`, `zend_register_enum_ce()`, and (only
  `#ifdef ZEND_FIBER_SUPPORT`, confirmed undefined on this target via
  `main/php_config.h`'s `/* #undef ZEND_SIGNALS */`-style entry, same as
  Stage 046's earlier finding) `zend_register_fiber_ce()`.
- **Hook-point selection** (`pico_malloc/malloc.c`, read directly):
  `WRAPPER_FUNC(malloc)`/`calloc`/`realloc`/`free` already claim
  `--wrap=malloc` etc. (declared by the Pico SDK's own `pico_malloc`
  CMake target, transitively linked via `pico_stdlib`) to add their
  `check_alloc()` panic check — those symbol names cannot be wrapped a
  second time by this project. `check_alloc()`'s panic condition is
  `!mem || (((char *)mem) + size) > &__StackLimit`: either the
  underlying allocator genuinely returned `NULL`, or the returned block
  (even if non-NULL) would extend past the stack-limit boundary.
- **`_sbrk()`** (`pico_clib_interface/newlib_interface.c`, read
  directly): a `__weak` function, not wrapped by anything in the Pico
  SDK or this project, that every allocator path eventually calls when
  newlib's internal free list needs replenishing. Its `heap_end` is a
  function-local `static char *`, not exposed anywhere else — the only
  standard, allocation-free way to read the current break externally is
  `_sbrk(0)` (the classic Unix idiom: an increment of `0` returns the
  current break without growing it). Chosen as the wrap target because
  it is the one lower-level primitive nothing else already claims, and
  wrapping it (rather than trying to also intercept
  `malloc`/`calloc`/`realloc`) required no change to any Pico SDK vendor
  file — only `platform/pico/CMakeLists.txt`'s own
  `target_link_options`.
- **Firmware map/linker symbols**: `__StackLimit` and `end` (the heap's
  start) are both linker-script symbols already referenced by
  `pico_malloc/malloc.c` and `newlib_interface.c` respectively —
  reused directly (via `extern char __StackLimit;` / `extern char
  end;`) rather than re-deriving them.

## Chosen change

- **`platform/pico/heap_probe.c`** (new file): `__wrap__sbrk(int incr)`
  calls through to `__real__sbrk(incr)` (the linker-renamed original
  `_sbrk`, now callable under this name because of `--wrap=_sbrk`) and
  records the call count, last requested increment, last result, and
  failure count into four fixed-size static variables — no `printf`, no
  allocation of any kind, so it is safe to call from inside any
  allocator's own call chain. `microphp_heap_report(const char *phase)`
  queries the current break via `__real__sbrk(0)` directly (bypassing
  `__wrap__sbrk`, so this query itself is never counted in the running
  totals), computes `used` (bytes since `end`) and
  `remaining_to_stack_limit` (bytes until `__StackLimit`), and prints
  one line with the phase name, both figures, and the running `_sbrk`
  counters — this is the only function in the file that prints, and
  every one of its call sites is ordinary code between Core's
  registration substeps, never from inside `malloc`/`calloc`/`realloc`/
  `free`/`_sbrk` itself. By the time execution reaches Core's MINIT,
  dozens of earlier phase markers (`patches/019`/`020`) have already
  printed successfully, so `stdout`'s own buffer is already established
  and this `printf` cannot recurse into `malloc` merely to grow it.
- **`Zend/zend_default_classes.c`** / **`Zend/zend_builtin_functions.c`**:
  an `extern void microphp_heap_report(const char *phase);` declaration
  in each (no header is shared between `php-src` and the platform
  layer), and a call immediately before and immediately after each of
  the nine/two calls listed above.
- **`platform/pico/CMakeLists.txt`**: `heap_probe.c` added to the
  `microphp` target's sources; `"LINKER:--wrap=_sbrk"` added to its
  `target_link_options`.

Per the review's explicit prohibitions: no external memory, no enlarged
RAM assumption, no restoration of Zend's own memory manager, no
disabling of Core or any other extension, and no PHP feature set change
of any kind. Every successful allocation is *not* individually logged —
only 22 fixed checkpoints (11 phases × before/after) print, each a
plain, non-recursive `printf` call from ordinary code.

## Patch dependencies

Independent of every other patch — it only adds calls to a new,
self-contained platform function and a link option. Layered on top of
`patches/019` and `patches/020` (Stage 046/048's broader phase markers),
which remain active for this diagnostic run per the review's explicit
instruction (item 1).

## Before / after evidence

### Build/link outcome

| | Before (Stage 048) | After (this stage) |
|---|---|---|
| Patches applied | 20 | 21 |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| FLASH usage | 2,695,756 / 4,194,304 (64.3%) | 2,696,844 / 4,194,304 (64.3%) |
| RAM usage (through heap end) | 104,852 / 524,288 (20.0%) | 104,868 / 524,288 (20.0%) |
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
   (SHA-256 `2bbf88655fe570b013aa7db88c7f7d106dacf6f2a4497e7001d4ee0f632a9c59`)
   onto that drive; the board flashes and reboots automatically into the
   new firmware (application USB `2e8a:0009`, serial `74CBADE893B9FB1E`).
3. Capture serial from
   `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00` from
   before the first `MINIT: module 'Core' starting...` line until output
   stops (panic or the next phase marker,
   `MINIT: module 'Core' completed.`).
4. Read the transcript for:
   - The last-printed `before <call>` line with no matching `after
     <call>` line — that call is the one that does not return (matches
     acceptance criterion "the exact last completed Core registration
     and the registration active at OOM").
   - Each `MicroPHP: HEAP[...]` line's `used`/`remaining_to_stack_limit`
     figures across successive checkpoints: a steadily shrinking
     `remaining_to_stack_limit` across many checkpoints indicates
     cumulative exhaustion; a single checkpoint showing `remaining`
     dropping sharply just before the panic suggests one large request
     within that checkpoint interval.
   - **(Corrected by reviews/051/Stage 052 — see the note above: this
     bullet, as originally written, is not achievable.)** ~~`sbrk_fails`
     incrementing at the point of failure, or a large `last_sbrk_incr`,
     cannot be read from a later checkpoint: `check_alloc()` panics
     immediately once `_sbrk`/`malloc`/`calloc`/`realloc` returns `NULL`,
     before any subsequent checkpoint call runs to print those static
     variables.~~ Use Stage 052's `PICO_DEBUG_MALLOC`-based telemetry
     instead to see the failing call's kind and requested byte count
     printed immediately before the panic.

## Scope limits observed

Per the review's explicit prohibitions: no PHP feature was removed or
added; the compatibility layer (`platform/pico/posix_shims.c`) was not
touched; no external memory, enlarged RAM assumption, restored Zend MM,
wholesale Core disable, or unrelated extension removal was introduced.
This stage produces evidence-gathering instrumentation only.

## Next stage

Once the real transcript names the exact registration call responsible
(or shows every one of Core's registrations completing, moving the
boundary to `register_class_stdClass()` or past Core's MINIT entirely)
and the heap telemetry distinguishes cumulative exhaustion from a single
oversized request, the following stage should investigate and fix only
that concrete bare-metal assumption (e.g. a specific class-registration
path allocating more than this target's heap can hold, or a linker/heap
sizing decision), then rerun the full runtime test toward
`MICROPHP_RUNTIME_OK`.
