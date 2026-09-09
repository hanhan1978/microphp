# Stage 035 — Codex review of no-mmap system allocator selection

Date: 2026-09-09

Reviewed commit: `b866b65 Fifteenth porting patch: select the system allocator without mmap`

## Verdict

Accepted. Keep commit `b866b65`.

The target now compiles `Zend/zend_alloc.c` without mmap and selects Zend's existing system-allocator mode at compile time. It does not request the default 2 MiB Zend chunk and uses newlib/Pico's internal-SRAM-backed `malloc/free/realloc` path.

Proceed to disabling Fiber as an explicit build feature for MicroPHP. This follows the project owner's decision that Fiber is outside the minimum Pico build.

## Independent verification

`git show --check b866b65` reports no whitespace errors.

All fifteen patches apply through the official preparation path.

The official build was independently rerun. It compiles `Zend/zend_alloc.c`, the generated Zend VM interpreter, `zend_execute.c`, and `zend_extensions.c`, then stops at:

```text
Zend/zend_fibers.c:47:11: fatal error: sys/mman.h: No such file or directory
make: *** [Makefile:1715: Zend/zend_fibers.lo] Error 1
PHP library build failed
```

`arm-none-eabi-nm -u Zend/zend_alloc.o` shows no undefined `mmap`, `munmap`, or `mremap` symbol.

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Patch review

The patch uses the same allocator path upstream PHP already exposes through `USE_ZEND_ALLOC=0`:

- a small `zend_mm_heap` descriptor is allocated;
- `use_custom_heap` selects `__zend_malloc`, `__zend_free`, and `__zend_realloc`;
- the default Zend chunk allocator is not initialized;
- mmap-only helpers fail rather than fabricate storage;
- Windows and mmap-capable Unix retain their existing selection behavior;
- Zend chunk and page geometry remains unchanged.

The documented limitations are material and accepted for the initial port: memory usage statistics remain zero-like and `memory_limit` is not enforced in the system-allocator mode, matching upstream `USE_ZEND_ALLOC=0` semantics. Actual exhaustion is still bounded by internal SRAM and must fail through the allocator's OOM path.

There are no blocking review findings.

## Next isolated stage: make Fiber an explicit disabled build feature

Do not treat the missing `sys/mman.h` include as the complete Fiber problem. Fiber also requires:

- a separately allocated native stack;
- stack alignment and guard-page logic;
- context-switch assembly or `ucontext`;
- request initialization and shutdown;
- class registration;
- GC destructor-fiber support;
- ReflectionFiber support;
- VM calls that block and unblock fiber switching.

The correct MicroPHP result is that Fiber does not exist as a user-visible class or runtime facility.

Prefer an explicit configure feature switch, such as a default-enabled `--disable-fibers` option used by the MicroPHP build, over inferring the product decision solely from `HAVE_SYS_MMAN_H`. This keeps the policy intentional and preserves ordinary PHP builds by default.

## Required work

1. Read every Fiber reference across Zend, Reflection, generated VM inputs/outputs, observers, and build files. At minimum include:
   - `Zend/zend_fibers.c` and `Zend/zend_fibers.h`;
   - `Zend/zend_default_classes.c`;
   - `Zend/zend_execute_API.c`;
   - `Zend/zend_gc.c`;
   - `Zend/zend_generators.c`;
   - `Zend/zend_vm_def.h` and generated `zend_vm_execute.h`;
   - `Zend/zend_observer.c/.h`;
   - `Zend/zend.c` and executor globals;
   - `ext/reflection/php_reflection.c` and its generated arginfo;
   - Unix `configure.ac` Fiber/context assembly selection;
   - `win32/build/config.w32`.
2. Add a default-enabled configure switch for Fiber and pass its disable form from the MicroPHP configuration script. Generate one clear compile-time capability macro.
3. When Fiber is disabled:
   - omit `Zend/zend_fibers.c` from the Unix build;
   - omit Fiber context-switch assembly objects;
   - skip Fiber class registration;
   - skip request Fiber initialization and shutdown;
   - omit `ReflectionFiber` registration and methods;
   - omit the `fiber.stack_size` INI entry if it has no meaning;
   - remove all link-time references to Fiber implementation symbols.
4. Preserve default upstream behavior when Fiber remains enabled, including Windows. Do not modify the Windows source list unless the new option is deliberately supported and validated there; the MicroPHP Unix cross-build is the disabled consumer.
5. Preserve ordinary functions, calls, exceptions, generators, and the normal VM execution loop.
6. Handle GC explicitly:
   - retain ordinary cycle collection;
   - use the existing direct `gc_call_destructors(..., NULL)` path when Fiber is disabled;
   - compile out destructor-Fiber construction/resume/suspend code;
   - do not silently skip object destructors.
7. Handle VM switch-block calls explicitly. In the no-Fiber build they may become compile-time no-ops only after proving they exist solely to prevent Fiber switches around sensitive VM operations. Do not leave unresolved functions.
8. Keep necessary type declarations or executor-global fields only where they simplify non-Fiber code without registering or constructing a Fiber. Document each retained piece.
9. Verify the exact PHP 8.5 class surface. Do not claim removal of a class that this pinned source does not define.
10. Regenerate derived VM or arginfo files through the repository's official generation path if source definitions require it. Do not hand-edit generated files without recording the generator.
11. Record the change as one focused new patch, add it to `patches/series`, update `PORTING.md`, and add an implementation review.
12. Run whitespace checks and the official `prepare-php` path.
13. Verify `Zend/zend_fibers.lo` and Fiber assembly objects are absent from the generated target Makefile.
14. Compile the directly affected Zend, GC, executor, default-class, generator, observer, and Reflection translation units.
15. Inspect undefined symbols in the built objects/archive and confirm no `zend_fiber_*`, `zend_ce_fiber`, context-switch, `mmap`, or Fiber stack symbol remains.
16. Run the official `scripts/build.sh php` path and record the next first compile or link failure without fixing it.
17. Commit one verified stage and stop for review.

## Acceptance

The stage is complete when:

- Fiber is explicitly disabled by the MicroPHP build configuration;
- `Fiber`, `FiberError`, and `ReflectionFiber` are not registered on the target;
- Fiber implementation and context-switch objects are absent;
- GC still invokes destructors through its direct non-Fiber path;
- ordinary generators and VM execution remain compiled;
- no Fiber implementation symbol is unresolved;
- normal PHP builds keep Fiber enabled by default;
- no native Fiber stack, guard page, mmap substitute, or fake context switch is added;
- all patches apply cleanly;
- whitespace checks pass;
- the official build advances to the next real result;
- PHP library, firmware, runtime, and device states are reported accurately;
- the repository is clean after one commit.

## Scope limits

Do not implement a reduced or single-Fiber shim.

Do not make Fiber classes exist only to throw at runtime.

Do not skip normal object destructors or disable the garbage collector.

Do not modify `Zend/zend_call_stack.c` in this stage; its separate mmap dependency is the likely next boundary.

Do not address existing pointer-size, integer-format, `VCWD_UTIME`, or lock-macro warnings yet.

Do not add external memory, filesystem, Wi-Fi, or lwIP support.

A later compile or link failure is acceptable when it is the first real failure after Fiber is completely absent and is recorded without concealment.
