# Stage 048 (reviews/047 next stage) — Per-module MINIT phase markers

Date: 2026-09-10

Status: `patches/020-module-minit-phase-markers.patch` (new, `php-src`)
instruments the one common call site every registered extension's MINIT
passes through, so the next captured serial transcript will name the
exact module whose `MINIT` never returns. All twenty patches apply
cleanly; the firmware still builds, links, and fits within internal
FLASH/RAM with zero unresolved symbols. **This stage's newly built UF2
has not yet been flashed or observed on real hardware** — per this
project's established two-role pattern (this session prepares and
verifies the build; the reviewer, who has physical access to the Pico
2 W, performs the actual flash-and-capture cycle and reports the
transcript in the next review, exactly as happened between Stage 046 and
reviews/047), the instrumented UF2 and its hash are recorded here for
that next step.

## Result

- `patches/020-module-minit-phase-markers.patch` adds flushed
  `printf`s immediately before and immediately after the one call site
  in `Zend/zend_API.c`'s `zend_startup_module_ex()` that invokes a
  module's `module_startup_func` (MINIT), naming the module and, after
  the call returns, reporting `completed` or `FAILED`. Modules with no
  `module_startup_func` at all now also print a `has no MINIT, skipping`
  line, so the transcript accounts for every module in registration
  order.
- All twenty patches apply cleanly; `libphp.a` builds with zero new
  warnings (confirmed by diffing the full build log's warning list
  against Stage 046's — every warning present is one of the
  already-known, pre-existing ones; none are near the edited lines).
- The Pico firmware link succeeds; `microphp.elf`/`.uf2`/`.bin`/`.hex`
  are all regenerated; `arm-none-eabi-nm -u` on the final ELF is still
  empty (zero unresolved symbols).
- FLASH usage: 2,695,756/4,194,304 bytes (64.3%, 1,498,548 bytes free —
  320 bytes more than Stage 046's image, from the added diagnostic
  strings). Main-bank RAM usage: unchanged at 104,852/524,288 bytes
  (20.0%, 419,436 bytes free). No FLASH/RAM overflow diagnostic
  appeared.
- Instrumented `microphp.uf2` SHA-256:
  `b4298e5d01cb51a5f3f860c93e58104075ea59464bfed4d929a440bb4c201e18`.
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.
- The connected Pico 2 W (application USB `2e8a:0009`, serial
  `74CBADE893B9FB1E`, same board reviews/047 identified) is still
  running the prior (Stage 046) firmware — a bounded `sudo timeout 8 cat
  /dev/ttyACM0` capture observed zero bytes, consistent with it remaining
  parked exactly where reviews/047's own transcript left it (after
  `MINIT: php_init_config (ini) done.`, since Stage 046's firmware has no
  per-module markers to print anything further). This stage's new,
  instrumented UF2 has not been transferred to the board.

## Starting point

`reviews/047-codex-review-runtime-instrumentation.md` accepted the Stage
046 phase markers and reported flashing the instrumented firmware to the
positively identified Pico 2 W, capturing:

```
MicroPHP: initializing PHP (embed SAPI)...
MicroPHP: embed_init: signal startup...
MicroPHP: embed_init: signal startup done.
MicroPHP: embed_init: sapi_startup...
MicroPHP: embed_init: sapi_startup done.
MicroPHP: embed_init: MINIT (php_module_startup)...
MicroPHP: MINIT: sapi_activate done.
MicroPHP: MINIT: zend_startup (engine core) done.
MicroPHP: MINIT: php_init_config (ini) done.
```

with no later marker appearing. This proved signal/SAPI startup, the
Zend engine core, and php.ini suppression all complete, and localized
the hang to somewhere inside `zend_startup_modules()`, before it
returns, without yet naming which extension's `MINIT` is responsible.
The review directed instrumenting the common module-startup path rather
than patching each extension separately.

## Investigation (per the review's required reading)

Read `Zend/zend_API.c`'s `zend_startup_modules()`,
`zend_startup_module_ex()`, and the dependency-ordering machinery before
editing:

- `zend_startup_modules()` (line 2599) is two calls:
  `zend_hash_sort_ex(&module_registry, zend_sort_modules, NULL, 0)`
  (topologically reorders modules so a module's declared dependencies —
  `MODULE_DEP_REQUIRED`/`MODULE_DEP_OPTIONAL` — are started first), then
  `zend_hash_apply(&module_registry, zend_startup_module_zval)`, which
  calls `zend_startup_module_ex()` once per module in that sorted order.
- `zend_startup_module_zval()` (line 2470) is a thin
  `zend_hash_apply`-callback wrapper around `zend_startup_module_ex()` —
  not itself a candidate for extra instrumentation.
- `zend_startup_module_ex()` (line 2417) is the actual common function,
  in order:
  1. `if (module->module_started) return SUCCESS;` — an idempotency
     guard (relevant to `zend_startup_module()`, used for
     dynamically-loaded modules elsewhere; not exercised by the
     `zend_startup_modules()` path itself, since every module here is
     unstarted on first pass).
  2. Dependency check (`if (module->deps) { ... }`): iterates each
     `MODULE_DEP_REQUIRED` entry and looks up the dependency by name in
     `module_registry`; this does **not** recursively call
     `zend_startup_module_ex()` on the dependency (unlike some historical
     PHP versions) — it merely verifies `req_mod->module_started` is
     already true, relying entirely on `zend_sort_modules()`'s prior
     reordering to guarantee that. There is no dependency-recursive
     startup call in this PHP 8.5 tree to instrument.
  3. `module->globals_ctor(module->globals_ptr)` on non-ZTS builds (this
     target) — a small per-module globals initializer, not a candidate
     for the observed multi-second-or-longer hang given every extension's
     globals struct here is a plain `memset`-equivalent initializer.
  4. **`if (module->module_startup_func) { ... module->module_startup_func(module->type,
     module->module_number) ... }`** — the one call site every module's
     real MINIT work passes through. This is the instrumentation point
     the review asked for.
- `module->name` (`const char *`) is always a valid, non-NULL string
  literal set at module registration time (confirmed by spot-checking
  `ext/date/php_date.c`, `ext/standard/basic_functions.c`, and others'
  `zend_module_entry` literals) — safe to print unconditionally, no
  guard needed.

## Chosen change

`patches/020-module-minit-phase-markers.patch`, one file
(`Zend/zend_API.c`):

- Immediately before the `module->module_startup_func(...)` call:
  `printf("MicroPHP: MINIT: module '%s' starting...\n", module->name);`
  + `fflush(stdout)`.
- The call's return value is now captured into a local
  (`zend_result module_minit_result = ...`) instead of being compared
  inline, so it can be printed before the existing `FAILURE` check.
- Immediately after: `printf("MicroPHP: MINIT: module '%s' %s.\n",
  module->name, module_minit_result == SUCCESS ? "completed" :
  "FAILED");` + `fflush(stdout)`.
- The existing `if (module_minit_result==FAILURE) { zend_error_noreturn(...);
  EG(current_module) = NULL; return FAILURE; }` and the trailing
  `EG(current_module) = NULL;` on success are byte-for-byte unchanged —
  only the condition's operand changed from a direct call to the
  captured local.
- A new `else` branch (for `module->module_startup_func == NULL`) prints
  `"MicroPHP: MINIT: module '%s' has no MINIT, skipping.\n"` — this
  reuses the original `if`'s own closing brace as the `else`'s opening
  point, so no control flow outside the diagnostic prints changed at
  all.

No module registration order, dependency sort, or return-handling
semantics were altered — confirmed by diffing the patch itself (zero
lines removed outside the one comparison-operand change described
above) and by the clean, warning-free rebuild.

## Patch dependencies

Independent of every other patch — it only adds `printf`/`fflush` calls
and one local variable around an unchanged call and comparison.
Layered on top of `patches/019` (Stage 046's broader phase markers),
which remain active for this diagnostic run per the review's explicit
instruction (item 4).

## Before / after evidence

### Build/link outcome

| | Before (Stage 046) | After (this stage) |
|---|---|---|
| Patches applied | 19 | 20 |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| FLASH usage | 2,695,436 / 4,194,304 (64.3%) | 2,695,756 / 4,194,304 (64.3%) |
| RAM usage (through heap end) | 104,852 / 524,288 (20.0%) | 104,852 / 524,288 (20.0%) |
| New compiler warnings | — | none |

### Real-hardware state at the end of this stage

The connected Pico 2 W is unchanged from reviews/047's own observation:
still running the Stage 046 firmware (no per-module markers), confirmed
by a fresh, independent `sudo timeout 8 cat /dev/ttyACM0` capture
observing zero bytes during this stage — consistent with the board
remaining parked exactly after `MINIT: php_init_config (ini) done.`,
since that firmware has nothing further to print. This stage's own
newly built, instrumented UF2 (hash above) has not yet been transferred
to the board.

## Next step (flash and capture, performed outside this stage)

Per this project's established pattern for real-hardware stages (Stage
046 prepared instrumentation and documented the exact resume steps;
reviews/047 then performed the physical flash and reported the
transcript), the next action is:

1. Enter BOOTSEL mode on the Pico 2 W (disconnect, hold BOOTSEL, reconnect,
   release — enumerates as the `RPI-RP2` mass-storage drive, USB ID
   `2e8a:000f`).
2. Copy this stage's `build/platform/microphp.uf2`
   (SHA-256 `b4298e5d01cb51a5f3f860c93e58104075ea59464bfed4d929a440bb4c201e18`)
   onto that drive; the board flashes and reboots automatically.
3. Capture serial from
   `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00`
   from before the first `MINIT: module '...' starting...` line until
   output stops.
4. Compare the last-printed `starting` module against the last-printed
   `completed`/`FAILED`/`has no MINIT, skipping` module. If they match,
   `zend_startup_modules()` finished and the boundary has moved onward
   (to `zend_post_startup()`, RINIT, or evaluation); if the last
   `starting` module has no matching `completed`/`FAILED` line, that
   module's `MINIT` is the one that does not return.

## Scope limits observed

Per the review's explicit prohibitions: no PHP feature, compatibility-
layer semantics, or memory model was changed. No extension was disabled,
no heap was added, and no platform shim was touched in this commit —
this stage produces evidence-gathering instrumentation only, not a
speculative fix. Module registration, dependency sorting, and startup
order are unchanged. The existing Stage 046 phase markers
(`patches/019`) were kept active, not removed, for this diagnostic run.

## Next stage

Once the real transcript names the exact module (or proves every module
completes and the boundary moves past `zend_startup_modules()`), the
following stage should investigate and fix only that module's concrete
bare-metal assumption (or continue localizing forward, e.g. into RINIT
or the allocator, if the boundary moved), then rerun the full runtime
test toward `MICROPHP_RUNTIME_OK`.
