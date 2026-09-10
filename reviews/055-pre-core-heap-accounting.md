# Stage 055 (reviews/054 next stage) — Pre-Core heap accounting instrumentation

Date: 2026-09-10

Status: `patches/022-pre-core-heap-markers.patch` (new, `php-src`) adds
seven coarse heap checkpoints throughout `main/main.c`'s
`php_module_startup()` and per-extension registration telemetry
(`php_register_extensions()`, wrapping every call to
`zend_register_internal_module()` with a before/after
`microphp_heap_report()` naming the module) — quantifying reviews/054's
finding that 392,796 bytes were already consumed before Core's MINIT
even begins. `platform/pico/CMakeLists.txt`'s `PICO_DEBUG_MALLOC_LOW_WATER`
was raised from 32 KB below `__StackLimit` to exactly `__StackLimit`
itself, to stop the malloc-debug success-path log from drowning out
these new coarse checkpoints (per reviews/054's explicit permission to
reduce that verbosity). All twenty-two patches apply cleanly; the
firmware still builds, links, and fits within internal FLASH/RAM with
zero unresolved symbols. **This stage's newly built UF2 has not yet been
flashed or observed on real hardware** — the connected Pico 2 W is in
application-USB mode (`2e8a:0009`), and the flash-and-capture cycle is
the next action for whoever has physical hardware access.

## Result

- `main/main.c`: an `extern void microphp_heap_report(const char
  *phase);` declaration (matching the existing convention from
  `patches/021`), a checkpoint call at each of the seven requested
  `php_module_startup()` points, and `php_register_extensions()`'s loop
  wrapped with a before/after report naming each module via
  `(*ptr)->name` (formatted into a small, non-allocating stack buffer
  with `snprintf`).
- `platform/pico/CMakeLists.txt`: `PICO_DEBUG_MALLOC_LOW_WATER` raised
  from `0x20078000` to `0x20080000` (`__StackLimit` itself) — the
  success-path debug print now fires only when an allocation's end
  address reaches or exceeds `__StackLimit`, eliminating the very large
  volume of ordinary-allocation noise reviews/054's transcript showed
  once the heap was already operating within a few tens of KB of that
  boundary from early in startup. The failure-path print (unconditional
  on `PICO_DEBUG_MALLOC` alone) is unaffected.
- All twenty-two patches apply cleanly; `main/main.c` compiles with zero
  new warnings (the one warning present, `OnSetFacility`'s pre-existing
  `facility` unused-variable warning, is confirmed present since Stage
  42's build log, unrelated to this change).
- The Pico firmware link succeeds; `microphp.elf`/`.uf2`/`.bin`/`.hex`
  are all regenerated; `arm-none-eabi-nm -u` on the final ELF is still
  empty (zero unresolved symbols).
- FLASH usage: 2,697,804/4,194,304 bytes (64.3%, 1,496,500 bytes free).
  Main-bank RAM usage: 104,868/524,288 bytes (20.0%, 419,420 bytes
  free) — both essentially unchanged from Stage 052. No FLASH/RAM
  overflow diagnostic appeared.
- Instrumented `microphp.uf2` SHA-256:
  `e2adf5f317f69f8cddf8125a9f86cb2bcd0f465ee2e0bdc2bd8aa89493a3e210`.
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.

## Starting point

`reviews/054-codex-review-hardware-core-oom.md` accepted Stage 052's
hardware verification and reported the captured transcript: cumulative
heap exhaustion during `zend_register_default_exception()`, ending with
an ordinary 88-byte `malloc` failing after hundreds of small successful
allocations — not a single oversized request. Critically, the same
transcript showed **392,796 bytes were already consumed by the time
`zend_register_default_classes()` began**, leaving only 28,672 bytes for
all nine of Core's registration calls (interfaces, default exception,
iterator wrapper, closure, generator, weakref, attribute, enum, and
`stdClass`). The review concluded that narrowing further within
exception registration alone would not make startup fit, and directed
quantifying the pre-Core consumption instead: add coarse checkpoints
throughout `php_module_startup()` and instrument each internal
extension's *registration* (not MINIT) individually.

## Investigation (per the review's required reading)

- **The internal-extension registration path**:
  `php_register_internal_extensions_func` (`main/php.h`, a function
  pointer) is set to `main/internal_functions.c`'s generated
  `php_register_internal_extensions()`, which calls
  `php_register_extensions(php_builtin_extensions, EXTCOUNT)` — a
  simple loop over the array of 9 static extension entries, calling
  `zend_register_internal_module()` on each. `main/internal_functions.c`
  is auto-generated from the tracked, patchable
  `main/internal_functions.c.in` template at configure time (confirmed
  by reading the template directly: only the `#include` list and the
  `php_builtin_extensions[]` array contents are substituted; the
  `php_register_internal_extensions()` function body itself is static
  boilerplate in the template). Rather than patch the generated file (or
  its template, which would still only affect this one specific caller),
  `php_register_extensions()` itself — defined in `main/main.c`, the one
  common function every internal extension's registration passes
  through regardless of caller — was chosen as the instrumentation
  point, matching this project's established pattern (Stage 048
  instrumented `zend_startup_module_ex()` rather than each extension's
  MINIT separately, for the same reason).
- **What "registration" actually measures**: `zend_register_internal_module()`
  (`Zend/zend_API.c`) inserts the module into `module_registry` and, for
  a module with functions, calls `zend_register_functions()` to copy its
  `zend_function_entry[]` table into the persistent function hash table
  — this is metadata/function-table setup, entirely separate from and
  prior to that module's own `MINIT` (`zend_startup_module_ex()`, already
  instrumented since `patches/020`, which runs later inside
  `zend_startup_modules()`). This distinction is exactly what the review
  asked to preserve: registration cost and MINIT cost are now measured
  separately, for every one of `date`, `pcre`, `hash`, `json`, `random`,
  `reflection`, `standard`, `spl`, and `uri`.
- **Why the malloc-debug success log needed retuning**: reviews/054's
  transcript showed the heap already operating within roughly 28 KB of
  `__StackLimit` by the time Core's MINIT starts, and Stage 052's
  `PICO_DEBUG_MALLOC_LOW_WATER=0x20078000` (32 KB below `__StackLimit`)
  consequently printed essentially every successful allocation from
  early in Core's registration onward — hundreds of lines. Adding this
  stage's coarse checkpoints on top of that volume would make the
  transcript far harder to read for its intended purpose (per-phase and
  per-module totals), exactly the "obscures the coarse phase results"
  concern reviews/054 named. Raising the threshold to `__StackLimit`
  itself preserves the one thing that threshold is uniquely able to show
  (a successful-but-boundary-crossing allocation, `check_alloc()`'s
  second panic condition) while eliminating the noise from ordinary
  allocations elsewhere in the heap.

## Chosen change

`patches/022-pre-core-heap-markers.patch`, one file (`main/main.c`):

- `extern void microphp_heap_report(const char *phase);` declared
  immediately before `php_register_extensions()`.
- `php_register_extensions()`'s existing `while (ptr < end) { if (*ptr)
  { ... } ptr++; }` loop unchanged in structure — a `char
  microphp_phase_buf[96]` local is added, filled via `snprintf(...,
  "register_extensions: before %s", (*ptr)->name)` before the
  `zend_register_internal_module()` call and `"register_extensions:
  after %s"` after it, each immediately passed to
  `microphp_heap_report()`. The `if (zend_register_internal_module(*ptr)==NULL)
  { return FAILURE; }` early-return is unchanged.
- Seven `microphp_heap_report("php_module_startup: ...")` calls added at
  the exact points requested: before/after `zend_startup(&zuf)`; after
  `register_main_symbols(module_number)`; after
  `zend_register_standard_ini_entries()`; after
  `php_startup_sapi_content_types()`; before/after
  `php_register_internal_extensions_func()`; before
  `zend_startup_modules()`.

`platform/pico/CMakeLists.txt`: `PICO_DEBUG_MALLOC_LOW_WATER` changed
from `0x20078000` to `0x20080000`, with an updated comment explaining
why.

No control flow, return value, iteration order, or module-registration
semantics were changed anywhere — confirmed by the patch's own diff
(every added line is either a declaration, a local buffer, an
`snprintf`/`microphp_heap_report` call, or a comment) and by the clean,
warning-free rebuild.

## Patch dependencies

Independent of every other patch — it only adds calls to the existing
`microphp_heap_report()` (defined in `platform/pico/heap_probe.c`,
introduced in Stage 050/`patches/021`) and one CMake compile-definition
value change. Layered on top of `patches/019`/`020`/`021` (kept active,
unchanged) and complements Stage 052's `PICO_DEBUG_MALLOC` telemetry
(retuned, not removed).

## Before / after evidence

### Build/link outcome

| | Before (Stage 052) | After (this stage) |
|---|---|---|
| Patches applied | 21 | 22 |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| FLASH usage | 2,697,164 / 4,194,304 (64.3%) | 2,697,804 / 4,194,304 (64.3%) |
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
2. Verify the UF2's SHA-256 is
   `e2adf5f317f69f8cddf8125a9f86cb2bcd0f465ee2e0bdc2bd8aa89493a3e210`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware (application USB `2e8a:0009`, serial `74CBADE893B9FB1E`).
3. Capture serial from
   `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00` from
   the earliest available boot output through `Out of mem` (or through
   `MICROPHP_RUNTIME_OK` if startup unexpectedly advances that far).
   Preserve the complete raw transcript in the repository, as reviews/054
   and reviews/053 both required — do not summarize away the
   `HEAP[...]`/`register_extensions:`/`malloc`/`calloc`/`realloc` lines.
4. Build a table of heap growth by phase (`php_module_startup: ...`
   checkpoints, in order) and by registered extension
   (`register_extensions: before/after <name>`, for each of `date`,
   `pcre`, `hash`, `json`, `random`, `reflection`, `standard`, `spl`,
   `uri`), reading the `used`/`remaining_to_stack_limit` figures at each.
5. Identify the dominant consumer(s) of the 392,796 pre-Core bytes: is
   it concentrated in `zend_startup()` itself (the Zend engine's own
   persistent tables), in one or two extensions' registration
   (`register_extensions: after <name>` showing a large jump), or spread
   evenly across many phases/extensions?
6. With that table, propose the smallest supported configuration that
   leaves enough heap for mandatory Core classes and a trivial script —
   per reviews/054's explicit constraint, do not delete `date`, `pcre`,
   `hash`, `json`, `random`, `reflection`, `standard`, `spl`, or `uri`
   merely by assumption; identify dependencies and estimate or measure
   the recovered heap for each candidate exclusion first, and treat
   `ext/standard` (broad engine/stream dependencies) with particular
   care.

## Scope limits observed

Per the review's explicit prohibitions: no PHP feature was removed;
`date`, `pcre`, `hash`, `json`, `random`, `reflection`, `standard`,
`spl`, and `uri` are all still registered and unchanged; no Core
exception class or semantics were touched; this stage produces
evidence-gathering instrumentation only, not a speculative fix.

## Next stage

Once the real transcript provides the phase/module heap-growth table,
the following stage should identify the dominant pre-Core consumer(s),
propose (with dependency evidence, not assumption) the smallest
supported feature configuration that leaves enough heap for Core plus a
trivial script, and only then implement that specific, evidence-based
exclusion.
