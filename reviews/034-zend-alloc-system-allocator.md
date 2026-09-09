# Stage 034 (reviews/033 next stage) — Select the system allocator when mmap is unavailable

Date: 2026-09-09

Status: ready for user/reviewer inspection. `Zend/zend_alloc.c` compiles
without `sys/mman.h`, unconditionally selects the system allocator on this
target, and the real build advances dramatically further — through the
entire Zend VM interpreter (`zend_vm_execute.h`, `zend_execute.c`) and
into `Zend/zend_fibers.c` — before stopping at the already-known, deferred
Fiber cause. PHP library linking, Pico firmware linking, and device
execution all remain unverified. This patch is about allocator *selection
and compilation* only; nothing here has been exercised on real hardware.

## Result

Added `patches/015-zend-alloc-system-allocator.patch`. With all fifteen
accepted patches applied:

- `Zend/zend_alloc.c` compiles with **zero warnings and zero errors**,
  both in isolation and from a completely fresh official pipeline run.
- `arm-none-eabi-nm -u Zend/zend_alloc.o` shows **no `mmap`, `munmap`, or
  `mremap` undefined symbol** — confirmed on both the manually-edited and
  freshly-repatched object files. The full undefined-symbol list is
  ordinary libc (`malloc`, `free`, `realloc`, `memcpy`, `memset`, `getenv`,
  `abort`, `exit`, ...) and Zend-internal symbols only.
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances **substantially further than any previous stage** —
  through `Zend/zend_execute.c`, the entire generated
  `Zend/zend_vm_execute.h` interpreter loop, and `Zend/zend_extensions.c`
  — before stopping at `Zend/zend_fibers.c:47`'s own, separate `#include
  <sys/mman.h>` fatal error, the next already-known cause, explicitly
  deferred to its own stage per the project owner's decision recorded in
  `reviews/033`.

## Starting point

`reviews/033-codex-review-socket-exclusion.md` accepted the Stage 032
socket-transport exclusion and directed this stage: make
`Zend/zend_alloc.c` compile and initialize safely without `mmap`, by
compile-time-selecting Zend's existing, supported "system allocator" mode
(normally toggled at runtime via `USE_ZEND_ALLOC=0`) rather than resizing
Zend's chunk/page geometry or emulating `mmap`. Fiber
(`Zend/zend_fibers.c`) is explicitly out of scope for this stage — the
project owner has decided it will be excluded as a complete feature in a
later, separate stage.

## Investigation before patching

Per the review's explicit instruction, read and documented every
OS-allocation path in `Zend/zend_alloc.c` before making any change:

- The `#include <sys/mman.h>` block (plus its `MAP_ANON`/`MAP_FAILED`/
  `MAP_POPULATE`/`MAP_HUGETLB` fallback macros and the `_real_page_size`
  variable) is guarded only by a bare `#ifndef _WIN32`, with **no
  `HAVE_SYS_MMAN_H` check at all** — the same class of implicit
  full-POSIX-headers assumption already found and fixed for `DIR`/dirent
  (`patches/003`/`005`), sockets (`patches/004`/`006`/`014`), and syslog
  (`patches/008`).
- `zend_mm_mmap()`, `zend_mm_mmap_fixed()`, and `zend_mm_munmap()` each
  already branch on `#ifdef _WIN32` / `#else`; the `#else` (non-Windows)
  arm calls `mmap()`/`munmap()` directly and unconditionally.
- `zend_mm_chunk_alloc_int()` and `zend_mm_chunk_extend()` call only
  those three primitives (`zend_mm_chunk_extend()`'s `#ifdef HAVE_MREMAP`
  branch is already dead regardless of `sys/mman.h` — `HAVE_MREMAP` is
  unset on this target, confirmed via `main/php_config.h`) — once the
  three primitives fail safely, both of these already propagate failure
  correctly with **no separate change needed**, confirmed by reading their
  full bodies rather than assuming.
- `zend_mm_chunk_truncate()` has its own `#ifndef _WIN32` real-`munmap`
  implementation returning `1` (success); its `#else` (Windows) arm
  already returns `0`, since Windows can't truncate a mapping in place
  either — exactly the "unsupported, report failure" shape this target
  needs, just extended to cover the no-`sys/mman.h` case too.
- `zend_mm_init()` calls `zend_mm_chunk_alloc_int()` and already returns
  `NULL` with an explicit `"Can't initialize heap"` message on failure —
  no change needed; confirmed it is simply never called once
  `alloc_globals_ctor()` always selects the system allocator.
- `zend_mm_shutdown()` already checks `heap->use_custom_heap` first and
  routes to `heap->custom_heap._free()` (our `__zend_free()`, i.e. plain
  `free()`) before ever reaching the chunk-unmapping code below — no
  change needed, confirmed by reading the full function.
- `start_memory_manager()` unconditionally assigns `REAL_PAGE_SIZE =
  sysconf(_SC_PAGESIZE)` under a bare `#ifndef _WIN32`. **Confirmed via a
  preprocessor probe that newlib's `<unistd.h>` does define
  `_SC_PAGESIZE`** (it is a plain POSIX constant, unrelated to whether
  `sysconf()` does anything meaningful) — so this assignment was *not*
  already excluded and needed its own guard: once the `sys/mman.h` block
  is guarded, `REAL_PAGE_SIZE` falls back to the plain macro constant
  `ZEND_MM_PAGE_SIZE` (not the mutable `_real_page_size` variable), and
  assigning to a macro-expanded constant is a compile error. This
  consequence was found only by tracing the fallback-macro chain through,
  not by a narrow grep for "mmap" — the same kind of second-order
  reference this project's discipline has repeatedly required (e.g.
  Stage 022's third SPL reference point).
- `alloc_globals_ctor()` is the actual allocator-selection point: under
  `#if ZEND_MM_CUSTOM`, it only takes the system-allocator branch when
  `getenv("USE_ZEND_ALLOC")` is set to a falsy value, otherwise falling
  through to `zend_mm_init()` (the real, mmap-based chunk allocator).
  Confirmed this target has no environment (`getenv()` would return
  `NULL`), which would take the **wrong** branch if left unchanged —
  confirming the review's point that this decision cannot be
  environment-based here and must be forced at compile time.
- `__zend_malloc()`/`__zend_realloc()`/`__zend_free()` already wrap
  `malloc()`/`realloc()`/`free()` with explicit `zend_out_of_memory()`
  calls on failure — honest out-of-memory behavior, confirmed already
  correct and unchanged.
- `_emalloc()`/`_efree()`/`_erealloc()` (the engine's primary allocation
  API) already check `heap->use_custom_heap` first and route to
  `heap->custom_heap._malloc/_free/_realloc` before ever reaching the
  chunk-based `zend_mm_alloc_heap()`/`zend_mm_free_heap()`/
  `zend_mm_realloc_heap()` — confirming that forcing `use_custom_heap` at
  `alloc_globals_ctor()` time is sufficient to route *all* of PHP's
  allocation through the system allocator, with no other engine-level
  change required.
- `zend_memory_usage()`/`zend_memory_peak_usage()`/
  `zend_set_memory_limit()` read/write `zend_mm_heap` fields
  (`size`/`real_size`/`peak`/`real_peak`/`limit`) that the
  system-allocator branch `memset`s to zero and never updates again (only
  the internal chunked allocator's entry points update them). This is
  **pre-existing, documented upstream `USE_ZEND_ALLOC=0` behavior**, not
  something this patch changes: `memory_get_usage()` reports `0` and the
  `memory_limit` ini directive is not enforced when the system allocator
  is selected — exactly as already happens today on any platform where a
  user sets `USE_ZEND_ALLOC=0`.

## Root cause

`Zend/zend_alloc.c`'s default memory manager (Zend MM) allocates PHP's
heap in 2 MiB-aligned, 2 MiB chunks via `mmap()` (or `VirtualAlloc()` on
Windows). This target has no `sys/mman.h` (`HAVE_SYS_MMAN_H` unset,
confirmed absent from the toolchain since `reviews/001`) — and,
independently, Pico 2 W's internal SRAM is far smaller than a single
default Zend chunk, so even an apparent `mmap`-equivalent could not
satisfy the existing 2 MiB chunk design without redesigning it (explicitly
out of scope here per `reviews/033`).

## Chosen change

`patches/015-zend-alloc-system-allocator.patch`, one file:

- Guards the `sys/mman.h` include block, the non-Windows bodies of
  `zend_mm_munmap()`/`zend_mm_mmap_fixed()`/`zend_mm_mmap()`/
  `zend_mm_chunk_truncate()`, and `start_memory_manager()`'s
  `REAL_PAGE_SIZE` assignment with `#if !defined(_WIN32) &&
  defined(HAVE_SYS_MMAN_H)` (or the equivalent `#elif`/`#else` arms
  inserted into each function's existing `#ifdef _WIN32` structure). The
  three OS-allocation primitives fail explicitly on this target with the
  same value their real implementations already return on error (`NULL`
  for the pointer-returning ones; `zend_mm_munmap()` is `void` and simply
  has nothing to unmap; `zend_mm_chunk_truncate()` returns `0`, matching
  Windows's own existing "unsupported" return value).
- Changes `alloc_globals_ctor()` to compute a `use_system_allocator` bool:
  forced to `true` at compile time under `#if !defined(_WIN32) &&
  !defined(HAVE_SYS_MMAN_H)`, or the original
  `getenv("USE_ZEND_ALLOC")`-based check otherwise — Windows and
  mmap-capable Unix behavior is byte-for-byte unchanged.

`ZEND_MM_CHUNK_SIZE`, `ZEND_MM_PAGE_SIZE`, and all other allocator
metadata geometry are untouched. No static 2 MiB (or any other
fixed-size) buffer was introduced. No external RAM, flash, PSRAM, SD, or
filesystem is used. `Zend/zend_fibers.c` was not addressed.

## Disabled functionality / shim semantics

On this target, PHP's memory manager always uses the system allocator
(the same code path `USE_ZEND_ALLOC=0` selects on any platform): every
`emalloc()`/`efree()`/`erealloc()` call becomes a plain `malloc()`/
`free()`/`realloc()` call (via `__zend_malloc`/`__zend_free`/
`__zend_realloc`), ultimately backed by newlib's allocator and Pico's
internal SRAM (via the Pico SDK's own `_sbrk` retargeting — confirmed at
link time by the pre-existing `microphp_allocator_probe` target, not by
execution; see Verification below). `zend_mm_init()`'s real, mmap-based
chunk allocator is defined (it still compiles, unchanged) but is never
invoked. As a direct, accurate consequence of using the system allocator
— not a regression this patch introduces — `memory_get_usage()`/
`memory_get_peak_usage()` report `0`, and the `memory_limit` ini directive
has no enforcement effect; both match documented upstream
`USE_ZEND_ALLOC=0` behavior exactly. `is_zend_mm()` correctly reports
`false`. Out-of-memory behavior remains honest: `__zend_malloc`/
`__zend_realloc` call `zend_out_of_memory()` on a real allocation failure,
unchanged.

## Verification of the allocator/link probe

Rebuilt the pre-existing, PHP-independent `microphp_allocator_probe`
target (`platform/pico/allocator_probe.c`, from `reviews/018`) via `ninja
microphp_allocator_probe` and re-inspected its linker map:

```
3271: .text._sbrk    0x1000262c       0x2c CMakeFiles/microphp_allocator_probe.dir/opt/pico-sdk/src/rp2_common/pico_clib_interface/newlib_interface.c.o
```

`_sbrk` still resolves from the Pico SDK's own newlib retargeting, not
from a `--specs=nosys.specs` stub (that flag is only ever used for
`build/php-src`'s own compile-time checks, per `reviews/016`). This
confirms — at build/link time only, exactly as this probe has always been
scoped to prove — that the plain C allocator this stage's
`__zend_malloc`/`__zend_free`/`__zend_realloc` now unconditionally route
through would, if linked into real firmware, draw from Pico's internal
SRAM. This probe does not link `libphp.a` (which does not exist yet) and
proves nothing about `Zend/zend_alloc.c`'s new compile-time selection
initializing correctly on real hardware — that remains unverified.

## Patch dependencies

None new. Independent of `patches/001`–`014`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `make Zend/zend_alloc.lo` | fails: `fatal error: sys/mman.h: No such file or directory` | exit 0, zero warnings |
| `arm-none-eabi-nm -u Zend/zend_alloc.o \| grep -E 'mmap\|munmap\|mremap'` | not reachable (compile already failed) | no matches — confirmed no mmap-family undefined symbol |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 14 patches applied | 15 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | — | exit 0, confirmed on the exact 15-patch tree used for the final build attempt |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `Zend/zend_alloc.c:91`'s `sys/mman.h` | exit 1, now stops much later, at `Zend/zend_fibers.c:47`'s own, separate `sys/mman.h` fatal error (the next already-known, explicitly-deferred cause) |
| `ninja microphp_allocator_probe` (platform-only, PHP-independent) | — | up to date, `_sbrk` still resolves from the Pico SDK's newlib retargeting |
| `git diff --check` on the new patch and doc changes | — | 0 warnings, exit 0 |

`git -C php-src status --porcelain` is empty before and after (checked
against the top-level `php-src` submodule, not the ephemeral
`build/php-src` working copy).

## Remaining failure

```
/work/build/php-src/Zend/zend_fibers.c:47:11: fatal error: sys/mman.h: No such file or directory
   47 | # include <sys/mman.h>
      |           ^~~~~~~~~~~~
compilation terminated.
make: *** [Makefile:1715: Zend/zend_fibers.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

This is `Zend/zend_fibers.c`'s own, independent `sys/mman.h` dependency
(Fiber stacks are allocated via `mmap` for guard-page support), already
identified as the next stage in `reviews/033`'s own "Fiber decision
recorded" section: the project owner has explicitly decided Fiber is
outside the minimum Pico build and will be excluded as a complete feature
in its own isolated stage. Not addressed here, per this stage's explicit
scope limit. Between the Stage 032 stopping point and this one, the build
compiled the remainder of `Zend/Optimizer`, `Zend/zend_execute.c`, the
entire generated `Zend/zend_vm_execute.h` interpreter (`execute_ex()` and
every opcode handler), and `Zend/zend_extensions.c` — no new,
previously-unseen cause was found in that span, only the pre-existing,
already-tracked class of ARM pointer-width warnings
(`-Wint-to-pointer-cast` in `zend_vm_execute.h`/`zend_execute.c`, casting
`uintptr_t` to a narrower/wider pointer type — the same "integer format /
pointer-type warnings" category explicitly deferred since earlier stages).

## Scope limits observed

Per `reviews/033`'s explicit prohibitions: `Zend/zend_alloc.c` was not
disabled or removed; `ZEND_MM_CHUNK_SIZE`/`ZEND_MM_PAGE_SIZE` and
allocator metadata geometry were not changed; `Zend/zend_fibers.c` and
`Zend/zend_call_stack.c` were not addressed; the pre-existing
`VCWD_UTIME`, lock-macro, integer-format, and pointer-type warnings were
not addressed; no Wi-Fi, lwIP, filesystem, or external-memory support was
implemented; no static 2 MiB buffer or fake successful mapping was
introduced.

## Upgrade risk

Low. `HAVE_SYS_MMAN_H` is the same kind of standard, already-relied-upon
capability macro as `HAVE_DIRENT_H`/`HAVE_SYS_SOCKET_H`
(`patches/003`/`005`/`010`/`012`/`013`/`014`). The one point of
non-trivial future risk: this patch relies on the exact current shape of
`alloc_globals_ctor()`'s `getenv("USE_ZEND_ALLOC")` branch (declaring
`bool tracked = ...` as its first statement) staying structurally
similar; a future PHP version restructuring this function would need this
patch's hunk re-derived rather than silently mis-applying, since `patch
--fuzz=0` will refuse a mismatched hunk outright (visible immediately).

## Next stage

`Zend/zend_fibers.c`'s `sys/mman.h` dependency (Fiber stack allocation) is
the next, and last currently known, independent, reachable cause on the
real firmware build path. Per `reviews/033`'s recorded project-owner
decision, this will be addressed by excluding Fiber as a complete
feature — not compiling its implementation, not registering `Fiber`/
`FiberError`/`FiberExit`, removing or guarding all remaining engine
references, while preserving ordinary calls, generators, and non-Fiber
execution, and preserving Windows/supported-Unix behavior.
