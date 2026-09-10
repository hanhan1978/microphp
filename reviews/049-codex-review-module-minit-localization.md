# Codex review: Stage 48 module MINIT localization

Date: 2026-09-10

## Verdict

**Accepted.** Patch 020 is small, correctly preserves the original module-startup control flow, and produced the exact hardware evidence it was intended to obtain.

## Review and independent verification

- `git show --check 0e31797` is clean.
- The added markers surround each extension `module_startup_func` call and report start, completion, failure, or the absence of MINIT without changing the success/failure decision.
- A clean independent container build applied all 20 patches, linked all firmware formats, and reported zero unresolved symbols.
- The independently built UF2 was flashed to the actual Raspberry Pi Pico 2 W (`74CBADE893B9FB1E`).
- Firmware size was 2,699,828 bytes text, 0 bytes data, and 93,772 bytes BSS.

The clean-build UF2 SHA-256 was `0b4bf8a4f1b38b0533d0421a290d45464eb946ef868ec6e3b39d8f7a0e1dd41f`, while Stage 48 records `b4298e5d...`. This shows the artifact is not currently byte-for-byte reproducible across clean builds. It does not invalidate this stage because the independently built artifact passed the structural checks and generated the expected markers, but later release work should identify and remove the nondeterministic input and record the exact hash of the flashed artifact.

## Hardware result

The serial transcript ended as follows:

```text
MicroPHP: initializing PHP (embed SAPI)...
MicroPHP: embed_init: signal startup...
MicroPHP: embed_init: signal startup done.
MicroPHP: embed_init: sapi_startup...
MicroPHP: embed_init: sapi_startup done.
MicroPHP: embed_init: MINIT (php_module_startup)...
MicroPHP: MINIT: sapi_activate done.
MicroPHP: MINIT: zend_startup (engine core) done.
MicroPHP: MINIT: php_init_config (ini) done.
MicroPHP: MINIT: module 'Core' starting...

*** PANIC ***

Out of mem
```

This replaces the previous “startup hang” hypothesis with a concrete result: Pico SDK's allocator panics during the `Core` extension's MINIT. The call does not return, no later module starts, and RINIT/evaluation are not reached.

PHP 8.5's Core MINIT first calls `zend_register_default_classes()`, then registers `stdClass`. The default-class function calls, in order:

1. `zend_register_interfaces()`
2. `zend_register_default_exception()`
3. `zend_register_iterator_wrapper()`
4. `zend_register_closure_ce()`
5. `zend_register_generator_ce()`
6. `zend_register_weakref_ce()`
7. `zend_register_attribute_ce()`
8. `zend_register_enum_ce()`
9. `zend_register_fiber_ce()` only when `ZEND_FIBER_SUPPORT` is enabled

The current markers do not yet distinguish those registrations or the final `stdClass` registration.

The target already uses Zend's supported system-allocator mode, so switching back to Zend MM is not appropriate: its normal chunk strategy is unsuitable for Pico RAM. Pico SDK wraps `malloc`, `calloc`, and `realloc`; after the underlying newlib allocator returns null (or an allocation crosses `__StackLimit`), `PICO_MALLOC_PANIC` emits the observed panic. Its `_sbrk()` grows from linker symbol `end` toward `__StackLimit` and returns failure at that boundary.

## Direction for the next stage

Create one diagnostic patch named for **Core MINIT heap localization**. The goal is to identify the last completed Core registration step and decide whether exhaustion is cumulative or caused by one unusually large request. Do not try to fix or remove a PHP feature in this stage.

1. Add flushed before/after markers around every call listed above and around `register_class_stdClass()`. Keep the existing Stage 19, 20, and module-level markers.
2. Add target-only, allocation-safe heap telemetry. Inspect the actual Pico SDK `pico_malloc/malloc.c`, `pico_clib_interface/newlib_interface.c`, and the firmware map/linker symbols before choosing the hook.
3. At minimum, report the current program-break/high-water position and remaining distance to `__StackLimit` at each Core subphase. If safely possible, also retain the operation kind and requested byte count for the allocation that returns null.
4. Avoid logging every successful allocation. Printing from inside an allocator may recurse; use fixed-size static state and a non-allocating output path, or sample outside the allocator between registration calls. Document why the chosen instrumentation cannot allocate recursively.
5. Distinguish these outcomes in the report:
   - many successful allocations cumulatively consume the heap;
   - one large `malloc`/`calloc`/`realloc` request fails;
   - the allocation crosses the stack boundary despite a non-null return.
6. Do not add external memory, enlarge RAM assumptions, restore Zend MM, disable Core wholesale, or remove unrelated extensions. Keep the PHP feature set unchanged until the exact Core substep is known.
7. Perform a clean container build, preserve the zero-unresolved-symbol check, flash the actual Pico 2 W, and capture the complete serial transcript from reset through panic or the next phase.

## Acceptance criteria for the next review

- The transcript names the exact last completed Core registration and the registration active at OOM.
- It includes enough heap or failed-request data to separate cumulative exhaustion from a single oversized allocation.
- The telemetry has an explicit recursion-safety explanation.
- The patch remains diagnostic and does not prematurely delete language features.
- The report records the exact SHA-256 of the UF2 actually flashed.

