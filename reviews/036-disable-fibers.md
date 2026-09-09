# Stage 036 (reviews/035 next stage) — Disable Fiber as an explicit build feature

Date: 2026-09-09

Status: ready for user/reviewer inspection. Fiber is excluded as a
complete, explicitly-decided build feature; `libphp.a` **compiles and
links successfully for the first time in this project's history**; the
official build then reaches the Pico firmware link stage for the first
time and stops there, on a different, entirely new class of failure
(firmware image size and missing POSIX process/filesystem symbols) —
recorded below without concealment. Pico firmware linking, PHP
initialization, source execution, and device execution all remain
unverified.

## Result

Added `patches/016-disable-fibers.patch` and updated `scripts/build.sh` to
pass `--disable-fibers`. With all sixteen accepted patches applied:

- `Zend/zend_fibers.lo` and the Fiber context-switch assembly objects
  (`Zend/asm/make_arm_aapcs_elf_gas.lo`, `Zend/asm/jump_arm_aapcs_elf_gas.lo`)
  are **absent** from the generated Makefile.
- `ZEND_FIBER_SUPPORT` is confirmed absent from `main/php_config.h`
  (`/* #undef ZEND_FIBER_SUPPORT */`).
- `Zend/zend.lo`, `Zend/zend_default_classes.lo`, `Zend/zend_execute_API.lo`,
  `Zend/zend_observer.lo`, `Zend/zend_gc.lo`, and
  `ext/reflection/php_reflection.lo` all compile cleanly (only pre-existing,
  unrelated `-Wformat=` `uint32_t`/`%d` warnings — the already-tracked ARM
  integer-format class — and one pre-existing, unrelated
  `zend_timeout_handler defined but not used` warning in
  `zend_execute_API.c`, confirmed to come from that file's own two
  alternate signal-handler definitions, nothing to do with Fiber).
- `arm-none-eabi-nm -u .libs/libphp.a` shows **zero** undefined
  `zend_fiber_*`, `zend_ce_fiber`, or system `mmap`/`munmap`/`mremap`
  symbols anywhere in the built archive (the only `mmap`-named undefined
  references are `main/streams/mmap.c`'s own internal
  `_php_stream_mmap_range`/`_php_stream_mmap_unmap`/`_php_stream_mmap_unmap_ex`
  naming-convention symbols, unrelated to Fiber or system `mmap()`, and
  already resolved within the same archive).
- **`build/php-src/.libs/libphp.a` now compiles and links successfully —
  the first time the complete PHP library has linked in this project.**
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances past the entire PHP library build and, for the first
  time, reaches the Pico firmware build/link stage (`--- Configuring and
  building the Pico firmware (microphp target) ---`), which fails with a
  new, different class of error: the firmware image does not fit in
  flash/RAM, and dozens of POSIX process/filesystem symbols are undefined
  at the firmware link. See "Remaining failure" below.

## Starting point

`reviews/035-codex-review-system-allocator.md` accepted the Stage 034
no-mmap system-allocator selection and directed this stage: disable Fiber
as a complete, explicit MicroPHP build feature (an intentional product
decision recorded by the project owner, not merely inferred from
`HAVE_SYS_MMAN_H`), via a default-enabled `--disable-fibers` configure
switch, while preserving ordinary calls, generators, non-Fiber VM
execution, and normal cycle collection, and keeping Windows/upstream
Fiber behavior fully intact by default.

## Investigation before patching

Per the review's explicit instruction, read every Fiber reference across
Zend, Reflection, generated VM inputs/outputs, observers, and build files
before making any change:

1. **`Zend/zend_fibers.c`/`.h`**: the complete Fiber implementation
   (native stack allocation with guard pages, context switching, the
   `Fiber` class, GC destructor-fiber support). Excluded as a complete
   unit — the same pattern already used for `main/streams/glob_wrapper.c`
   and `main/streams/xp_socket.c` — untouched, simply never compiled.
2. **`Zend/zend_vm_def.h` and generated `Zend/zend_vm_execute.h`**: the
   `ZEND_TICKS` opcode handler calls `zend_fiber_switch_block()`/
   `_unblock()` around tick callbacks. Read `zend_fibers.c` fully to
   confirm these two functions (plus `zend_fiber_switch_blocked()`) do
   nothing but maintain a reentrant counter (`zend_fiber_switch_blocking`)
   that only `zend_fibers.c`'s own suspend/resume logic ever checks —
   confirming the review's own hint that they "may become compile-time
   no-ops only after proving they exist solely to prevent Fiber switches."
   Declaring them as always-present, no-op `static zend_always_inline`
   functions in `zend_fibers.h` (real implementation under
   `ZEND_FIBER_SUPPORT`, empty bodies otherwise) means **neither
   `zend_vm_def.h` nor the generated `zend_vm_execute.h` needed any
   change at all** — confirmed by compiling both unchanged.
3. **`Zend/zend_globals.h`**: `current_fiber_context`/`main_fiber_context`/
   `active_fiber`/`fiber_stack_size` executor-global fields and the
   `zend_fiber_context`/`zend_fiber` forward-declared opaque typedefs.
   Left unconditional and unchanged — always-NULL/zero pointer-sized
   fields that let `zend_generators.c`'s `EG(active_fiber)` checks and
   `zend_gc.c`'s `!EG(active_fiber)` check keep compiling and behaving
   correctly (always false/NULL) with **zero changes** to either file.
4. **`Zend/zend_generators.h`/`.c`**: `ZEND_GENERATOR_IN_FIBER` is a plain
   bit-flag constant; `check_node_running_in_fiber()` only tests
   `EG(active_fiber)`/the flag, never the full `zend_fiber` struct layout
   — confirmed dead-but-safe, no change needed.
5. **`Zend/zend_objects_API.c`**: only `#include`s `zend_fibers.h` with no
   other reference — no change needed, the include becomes an empty
   no-op.
6. **`Zend/zend_default_classes.c`**: guards the single
   `zend_register_fiber_ce()` call.
7. **`Zend/zend_execute_API.c`**: guards the per-request
   `zend_fiber_init()`/`zend_fiber_shutdown()` calls.
8. **`Zend/zend.c`**: guards `OnUpdateFiberStackSize()` (references
   `ZEND_FIBER_DEFAULT_C_STACK_SIZE`, only defined under
   `ZEND_FIBER_SUPPORT`) and the `fiber.stack_size` `STD_ZEND_INI_ENTRY`
   registration — the ini setting has no meaning without Fiber. The three
   `EG(...fiber...) = NULL` executor-globals initializations are left
   unconditional, matching field retention in `zend_globals.h`.
9. **`Zend/zend_observer.h`/`.c`**: the fiber-init/switch/destroy observer
   handler typedefs, registration functions, three `zend_llist` instances
   (plus init/destroy), and notify functions guarded as one unit —
   confirmed via grep that the notify functions are called only from
   `zend_fibers.c` and the register functions are called by nothing else
   in this tree, so nothing is lost excluding the whole subsystem.
10. **`Zend/zend_gc.c`** (the largest surface): `gc_call_destructors(uint32_t,
    uint32_t, zend_fiber *fiber)` is kept **unconditional** — `fiber` is
    only ever compared to `NULL`/`GC_G(dtor_fiber)`, never dereferenced, so
    it compiles fine with the always-available opaque `zend_fiber` type —
    except for one `GC_G(dtor_fiber)` comparison inside it, guarded since
    the `gc_globals.dtor_fiber`/`dtor_fiber_running` fields themselves are
    guarded out.
    `gc_create_destructor_fiber_error()`/`gc_start_destructor_fiber_error()`/
    `gc_create_destructor_fiber()`/`remember_prev_exception()`/
    `gc_call_destructors_in_fiber()`/`ZEND_FUNCTION(gc_destructor_fiber)`/the
    `gc_destructor_fiber` internal-function struct are all guarded as one
    contiguous unit. `zend_gc_collect_cycles()`'s call site now always
    takes the direct `gc_call_destructors(GC_FIRST_ROOT, end, NULL)` path
    when Fiber is disabled — matching the review's explicit instruction to
    "use the existing direct `gc_call_destructors(..., NULL)` path" —
    rather than branching on `EG(active_fiber)` (always `NULL` anyway, but
    the `else` arm calling `gc_call_destructors_in_fiber()` would not
    compile once that function is guarded out). `gc_init()`'s one line of
    real work (interning `"gc_destructor_fiber"` as a function name) is
    guarded; the function itself stays, since `Zend/zend.c` calls it
    unconditionally.
11. **`ext/reflection/php_reflection.h`/`.c`**: `reflection_fiber_ptr` and
    the six `ReflectionFiber` `ZEND_METHOD` implementations (`__construct`,
    `getFiber`, `getExecutingFile`, `getExecutingLine`, `getCallable`,
    `getTrace`, plus the `REFLECTION_CHECK_VALID_FIBER` macro) all
    dereference the full `zend_fiber`/`zend_fiber_context` structs and are
    guarded as one unit. The `REF_TYPE_FIBER` enum member and its
    switch-case in the reference destructor are left untouched — confirmed
    that constructing a `ReflectionFiber` is the only code path that ever
    sets `ref_type` to `REF_TYPE_FIBER`, so the case is simply never
    reached once that constructor is excluded, with no need to renumber
    the enum.
12. **`ext/reflection/php_reflection_arginfo.h`**: hand-edited, **not**
    regenerated through `build/gen_stub.php` — confirmed this
    cross-compilation builder image has no host `php` binary at all
    (`which php` finds nothing) to run that generator. Guards the
    `ReflectionFiber` arginfo declarations, the `ZEND_METHOD` forward
    declarations, `class_ReflectionFiber_methods[]`, and
    `register_class_ReflectionFiber()` to match `php_reflection.c`'s guard
    exactly. Recorded here explicitly rather than silently deviating from
    the stub/generated-file relationship this project otherwise preserves.
13. **`win32/build/config.w32`**: confirmed unmodified — Windows keeps
    Fiber enabled via its own build path, untouched by this
    `configure.ac`-only option, per the review's explicit instruction.

## Root cause

`Zend/zend_fibers.c` allocates a native C stack for each Fiber with guard
pages (`ZEND_FIBER_GUARD_PAGES`), which needs `mmap`/`mprotect`
(`sys/mman.h`) — the same gap already found for `Zend/zend_alloc.c`
(Stage 034) — but, as the review emphasized, this is not merely a header
gap: Fiber also needs a full context-switch mechanism, per-request
init/shutdown, class registration, GC destructor-fiber support,
`ReflectionFiber` support, and VM switch-blocking hooks, none of which
have any meaningful use case on this bare-metal, single-execution-context
target. The project owner's decision (recorded in `reviews/035`) is that
Fiber does not exist as a user-visible feature on MicroPHP at all.

## Chosen change

`patches/016-disable-fibers.patch` (`configure.ac` plus ten Zend/Reflection
files) plus a direct edit to `scripts/build.sh`:

- **`configure.ac`**: adds `AC_ARG_ENABLE([fibers], ..., [fibers='yes'])`
  — default-enabled, matching the existing `--disable-fiber-asm` option's
  style in the same "Configuring Zend" section — and defines
  `ZEND_FIBER_SUPPORT` via `AC_DEFINE` only when `$fibers = yes`. Wraps
  the existing fiber-asm/ucontext context-switch-backend detection in
  `if test "$fibers" = "yes"; then ... fi`, so no assembly objects are
  added and no `ucontext.h` probe (which could otherwise
  `AC_MSG_FAILURE` on a platform with neither) ever runs when Fiber is
  disabled. Removes the single `zend_fibers.c` line from the large,
  already-alphabetized Zend `PHP_ADD_SOURCES` file list and re-adds it via
  a separate, small conditional `PHP_ADD_SOURCES([Zend], [zend_fibers.c],
  ...)` call afterward — chosen over retyping the ~80-file list into a
  shell variable (as `patches/010`/`012`/`014` did for smaller lists),
  since removing one line and adding one small conditional call is far
  less error-prone for a list this size (an earlier stage's own
  hunk-line-count mistake on a much smaller list, caught and fixed during
  Stage 028's correction, made this risk concrete).
- **`scripts/build.sh`** (this repository, not a php-src patch): passes
  `--disable-fibers` on the `prepare-php` configure command line.
- **All ten Zend/Reflection files**: guard every real reference to Fiber
  implementation symbols with `#ifdef ZEND_FIBER_SUPPORT`, as detailed in
  Investigation above.

No reduced or single-Fiber shim was added. No Fiber class is left
registered only to throw at runtime — `Fiber`, `FiberError`, and
`ReflectionFiber` are not registered on this target at all. Ordinary
object destructors, cycle collection, generators, and the normal VM
execution loop are all fully preserved and unaffected.

## Disabled functionality / shim semantics

`Fiber`, `FiberError`, and `ReflectionFiber` do not exist as PHP classes
on this target — `class_exists('Fiber')` returns `false`, matching
accurate reporting rather than a class that exists only to throw. The
`fiber.stack_size` ini directive does not exist. Garbage collection's
object-destructor path always runs directly (never via a destructor
fiber) — this was already effectively the only reachable path on this
target (nothing could ever set `EG(active_fiber)`), so this is a
compile-time confirmation of existing behavior, not a functional change.
`declare(ticks=N)` tick callbacks are unaffected: the switch-block/unblock
calls around them are present as real no-ops rather than absent. Ordinary
function calls, closures, exceptions, generators (`yield`), and every
other VM execution path are completely unaffected.

## Patch dependencies

Independent in content from `patches/015-zend-alloc-system-allocator.patch`,
but Fiber's own `sys/mman.h` dependency only became the next reachable
blocker after that patch let `Zend/zend_alloc.c` compile. Independent of
`patches/001`–`014`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `grep -o 'Zend/zend_fibers\.lo' Makefile` | present | absent |
| `grep -o 'Zend/asm/[a-zA-Z0-9_]*\.lo' Makefile` | 2 assembly objects present | absent |
| `grep ZEND_FIBER_SUPPORT main/php_config.h` | (macro did not exist) | `/* #undef ZEND_FIBER_SUPPORT */` |
| `make Zend/zend.lo` / `zend_default_classes.lo` / `zend_execute_API.lo` / `zend_observer.lo` / `zend_gc.lo` / `ext/reflection/php_reflection.lo` | fails transitively (`zend_fibers.c` doesn't compile) | all exit 0, only pre-existing unrelated warnings |
| `arm-none-eabi-nm -u .libs/libphp.a \| grep -iE 'mmap\|fiber'` | not reachable (library never linked) | only `main/streams/mmap.c`'s own unrelated internal symbols |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 15 patches applied | 16 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | — | exit 0, confirmed on the exact 16-patch tree used for the final build attempt |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `Zend/zend_fibers.c:47`'s `sys/mman.h` | exit 1 — **but `build/php-src/.libs/libphp.a` now compiles and links successfully**; the build advances into the Pico firmware build/link stage for the first time and fails there instead (see below) |
| `git diff --check` on the new patch and doc changes | — | 0 warnings, exit 0 |

`git -C php-src status --porcelain` is empty before and after (checked
against the top-level `php-src` submodule, not the ephemeral
`build/php-src` working copy). Verified twice: once against a manually
edited tree, once against a completely fresh `apply-patches.sh` run, with
identical results both times.

## Remaining failure

**Milestone**: line `1687` of the full build log reads:

```
PHP library linked: build/php-src/.libs/libphp.a
--- Configuring and building the Pico firmware (microphp target) ---
```

This is the first time in this project that the complete PHP library has
compiled and linked into `libphp.a`. The official build script then
proceeds, for the first time, into the Pico SDK CMake/ninja build of the
actual `microphp` firmware target (`platform/pico/main_php.c` + `libphp.a`
+ the Pico SDK), which fails with two distinct, new classes of error —
recorded here without concealment, neither fixed in this stage:

**1. Firmware image does not fit in flash/RAM:**

```
microphp.elf section `.text' will not fit in region `FLASH'
microphp.elf section `.data' will not fit in region `RAM'
address 0x200d7e88 of microphp.elf section `.heap' is not within region `RAM'
section .stack_dummy VMA [20081000,200817ff] overlaps section .data VMA [20000110,200c0727]
region `FLASH' overflowed by 4590168 bytes
region `RAM' overflowed by 360072 bytes
```

The current, unstripped link of `libphp.a` (all of Zend, Optimizer,
`ext/standard`, `ext/date`, `ext/uri`, `ext/pcre`, `ext/spl`'s remaining
classes, etc.) plus the full Pico SDK/TinyUSB stack is roughly 4.4 MB over
Pico 2 W's flash budget and roughly 350 KB over its RAM budget as linked
today. This is an expected, not-yet-addressed consequence of the "minimize
footprint" work (feature trimming, dead-code elimination, possibly
`-flto`/`--gc-sections` tuning, and eventually reducing which `ext/*` and
Zend components are compiled at all) still being ahead of this project,
not a regression introduced by this stage.

**2. Undefined POSIX process/filesystem/user-info symbols at firmware
link time** (40 unique symbols, alphabetized):

```
_execve _fork _link _stat _unlink _wait chdir chmod chown creat dup dup2
execl execle execvp fsync ftruncate getcwd getdtablesize getgid getgrnam
getgroups gethostname getppid getpwnam getpwnam_r getpwuid getpwuid_r
getuid lstat mkdir pclose php_sys_readlink pipe popen rmdir select sleep
sysconf umask VCWD_UTIME waitpid
```

These come from `ext/standard/proc_open.c` (process spawning:
`fork`/`exec*`/`wait*`/`pipe`/`popen`/`pclose`/`chdir`), `main/main.c` and
`main/network.c` (`getcwd`/`chdir`/`getpwuid`/`sysconf`/`select`),
`ext/standard/php_glob.c` and `main/php_open_temporary_file.c`
(`lstat`/`getpwnam*`/`getuid`/`getcwd`), and newlib's own reentrant syscall
stubs (`_stat`/`_unlink`/`_execve`/`_fork`/`_wait`/`_link`) — all real
filesystem and process-management functions this bare-metal target does
not have. This is a substantially larger and more varied set than any
single previous stage's blocker, spanning many files rather than one, and
is recorded in full rather than narrowed to a single "first" symbol, since
narrowing it here would understate the actual scope of work remaining
before a real firmware link succeeds.

Neither the size overflow nor the missing symbols were addressed in this
stage, per its explicit scope limit — this stage was about Fiber only.

## Scope limits observed

Per `reviews/035`'s explicit prohibitions: no reduced or single-Fiber shim
was implemented; no Fiber class was left registered only to throw at
runtime; no object destructor was silently skipped and the garbage
collector was not disabled; `Zend/zend_call_stack.c` was not modified;
the pre-existing pointer-size, integer-format, `VCWD_UTIME`, and
lock-macro warnings were not addressed; no external memory, filesystem,
Wi-Fi, or lwIP support was added.

## Upgrade risk

Low-to-moderate. `ZEND_FIBER_SUPPORT` is a new macro this patch
introduces (not a pre-existing autoconf capability check), so its
continued correctness depends on this patch's own guards staying in sync
with any future PHP version's Fiber-related code shape — the same kind of
risk already accepted for `patches/010`/`012`'s hand-guarded class
registration tables. The hand-edited
`ext/reflection/php_reflection_arginfo.h` carries slightly higher risk
than a `configure.ac`-only change: a future PHP version's `gen_stub.php`
output could restructure `ReflectionFiber`'s arginfo/method-table shape in
a way this patch's hunks would fail to apply against (visible immediately
as a patch-apply failure, not a silent mis-guard).

## Next stage

Two independent, newly-discovered causes are now the reachable frontier,
both first visible only because `libphp.a` links for the first time:
(1) the firmware image's flash/RAM size overflow, and (2) ~40 undefined
POSIX process/filesystem/user-info symbols needed at the firmware link
step. `Zend/zend_call_stack.c` — flagged by `reviews/035` as "the likely
next boundary" for a separate `sys/mman.h` dependency — is confirmed
**not** a blocker: it appears compiling cleanly in this exact build log
(`Zend/zend_call_stack.lo`, no error) and is present in the final
`libphp.la`/`libphp.a` link line, so whatever `mman.h`-related code path
that file has is either already guarded upstream or not exercised by this
target's configure flags.
