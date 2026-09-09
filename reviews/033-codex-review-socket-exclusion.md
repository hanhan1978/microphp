# Stage 033 — Codex review of built-in socket transport exclusion

Date: 2026-09-09

Reviewed commit: `dcbedd3 Fourteenth porting patch: exclude the built-in BSD socket transport`

## Verdict

Accepted. Keep commit `dcbedd3`.

The patch removes the concrete BSD socket transport only where no socket API exists, preserves Windows and socket-capable Unix behavior, and leaves PHP's generic transport registry initialized and usable. No fake networking behavior is exposed.

Proceed to making `Zend/zend_alloc.c` compile and initialize safely without `mmap`, using the C allocator backed by Pico's internal SRAM. Keep Fiber work separate; Fiber will be disabled in a later stage as explicitly decided by the project owner.

## Independent verification

`git show --check dcbedd3` reports no whitespace errors.

All fourteen patches apply through the official preparation path.

The generated target Makefile omits:

```text
main/streams/xp_socket.lo
```

and retains:

```text
main/streams/transports.lo
```

The official PHP build was independently rerun. It passes all stream transport sources and much of Zend Optimizer, then stops at:

```text
Zend/zend_alloc.c:91:11: fatal error: sys/mman.h: No such file or directory
make: *** [Makefile:1661: Zend/zend_alloc.lo] Error 1
PHP library build failed
```

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Patch review

The patch correctly handles the full symbol boundary rather than merely dropping `xp_socket.c`:

- the Unix source list includes `xp_socket.c` only with `sys/socket.h`;
- Windows retains it through `win32/build/config.w32`;
- TCP, UDP, Unix, and UDG registration is skipped on the target;
- wrapper, filter, and generic transport hashes still initialize;
- `php_init_stream_wrappers()` returns `SUCCESS` for that valid empty registry;
- socket ops declarations and remaining references are guarded;
- wrapping an external socket descriptor returns `NULL` where sockets cannot exist;
- `transports.c` and its generic registration/create APIs remain.

There are no blocking review findings.

## Next isolated stage: use the internal-SRAM C allocator when mmap is unavailable

The next error is not an optional PHP feature file. `Zend/zend_alloc.c` supplies PHP's memory allocation layer and must remain in the build.

The upstream Zend MM default obtains 2 MiB-aligned, 2 MiB chunks through `mmap` or `VirtualAlloc`. Pico 2 W has far less internal SRAM than a single default Zend chunk, so replacing `mmap` with an apparent equivalent while retaining the 2 MiB chunk design cannot work.

Zend already has a supported “system allocator” mode used by `USE_ZEND_ALLOC=0`. In that mode it creates a small custom-heap descriptor and routes PHP allocation through `__zend_malloc`, `__zend_free`, and `__zend_realloc`. On this target those functions ultimately use newlib/Pico's allocator and therefore consume bounded internal SRAM. The target has no environment from which to set `USE_ZEND_ALLOC=0`, so the selection must be compile-time when `sys/mman.h` is absent on non-Windows builds.

This stage is about allocator selection and compilation only. Do not resize Zend's page/chunk geometry, and do not modify or disable Fiber yet.

## Required work

1. Read and document all OS-allocation paths in `Zend/zend_alloc.c`:
   - the `sys/mman.h` include;
   - `zend_mm_mmap()`;
   - `zend_mm_mmap_fixed()`;
   - `zend_mm_munmap()`;
   - `zend_mm_chunk_alloc_int()`;
   - `zend_mm_chunk_extend()`;
   - `zend_mm_init()`;
   - `alloc_globals_ctor()`;
   - `zend_mm_shutdown()`.
2. Confirm the normal `USE_ZEND_ALLOC=0` code path, including initialization, allocation, reallocation, free, usage reporting, memory-limit behavior, and shutdown.
3. Add a compile-time no-`mmap`, non-Windows path that selects the same standard C allocator behavior without consulting an environment variable.
4. Guard the `sys/mman.h` include and the mmap-only implementation so `zend_alloc.c` compiles with `HAVE_SYS_MMAN_H` unset.
5. Any fallback needed only to satisfy internal unreachable default-Zend-MM helpers must fail explicitly and safely. Do not present an unavailable mapping or 2 MiB allocation as successful, and do not call `free()` on aligned interior pointers.
6. Keep Windows `VirtualAlloc` and Unix-with-`mmap` behavior unchanged.
7. Do not change `ZEND_MM_CHUNK_SIZE`, `ZEND_MM_PAGE_SIZE`, or allocator metadata geometry in this stage.
8. Do not allocate a static 2 MiB buffer. Do not use external RAM, flash, PSRAM, SD, or a filesystem.
9. Confirm the target's selected runtime path uses `malloc/free/realloc` backed by internal SRAM and does not call `mmap/munmap/mremap`.
10. Preserve honest out-of-memory behavior: allocation failure must remain failure and must not wrap, alias, or silently reuse storage.
11. Record this as one focused new patch, add it to `patches/series`, update `PORTING.md`, and add an implementation review.
12. Run whitespace checks and the official `prepare-php` path.
13. Compile `Zend/zend_alloc.lo` directly.
14. Inspect undefined symbols in the resulting object and verify no `mmap`, `munmap`, or `mremap` dependency remains for the target.
15. Run the existing allocator/link probe and record exactly what it proves. It must use only internal/default Pico heap linkage.
16. Run the official `scripts/build.sh php` path and record the next first compile or link failure without fixing it.
17. Commit one verified stage and stop for review.

## Acceptance

The stage is complete when:

- `Zend/zend_alloc.lo` compiles without `sys/mman.h`;
- the target selects the standard C allocator path at compile time;
- no 2 MiB Zend chunk is requested at startup;
- no mmap-family undefined symbol remains in the target object;
- allocation, reallocation, free, failure, usage, limit, and shutdown semantics are accurately documented;
- Windows and mmap-capable Unix retain upstream behavior;
- no external memory or fake successful allocation is introduced;
- all patches apply cleanly;
- whitespace checks pass;
- the official build advances to the next real result;
- PHP library, firmware, runtime, and device states are reported accurately;
- the repository is clean after one commit.

## Fiber decision recorded

The project owner has explicitly decided that Fiber is outside the minimum Pico build. When the build later reaches `Zend/zend_fibers.c`, exclude Fiber as a complete feature:

- do not compile its implementation on the target;
- do not register `Fiber`, `FiberError`, or `FiberExit`;
- remove or guard all remaining engine references;
- preserve ordinary calls, generators, and non-Fiber execution;
- preserve Windows and supported Unix behavior.

That is a later isolated stage. Do not mix it into this allocator patch.

## Scope limits

Do not disable or remove `zend_alloc.c`.

Do not reduce Zend's chunk/page constants as an unmeasured shortcut.

Do not address `Zend/zend_fibers.c` or `Zend/zend_call_stack.c` in this stage.

Do not address existing `VCWD_UTIME`, lock macro, integer-format, or pointer-type warnings yet.

Do not implement Wi-Fi, lwIP, filesystem, or external-memory support.

A later compile or link failure is acceptable when it is the first real failure after `Zend/zend_alloc.c` compiles and is recorded without concealment.
