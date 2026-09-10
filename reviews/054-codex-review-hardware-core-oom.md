# Codex review: Stage 52 hardware Core OOM evidence

Date: 2026-09-10

## Verdict

**Stage 52 hardware verification accepted.** The instrumentation worked and resolves both questions from reviews/049 and reviews/051. The failure is cumulative heap exhaustion during `zend_register_default_exception()`, ending with an ordinary 88-byte allocation request. It is not a single oversized allocation.

## Flashed artifact

- Board: Raspberry Pi Pico 2 W, serial `74CBADE893B9FB1E`
- UF2 SHA-256 immediately before flashing: `c852dfc7d01d275a10f476eea2e943d6cad673fe37c2eb8265694f5b9fcab7ad`
- Raw serial transcript: `reviews/054-stage-052-raw-serial.log`

The BOOTSEL mass-storage device disconnected during the UF2 copy and Linux reported `No space left on device`; the board then enumerated as the application device (`2e8a:0009`). This is the RP2350 boot drive disappearing as it accepts and boots the UF2, not evidence that the application remained in BOOTSEL. The subsequent Stage 52-only heap and malloc lines confirm that the intended firmware executed.

## Hardware findings

Immediately before Core's default classes:

```text
MicroPHP: HEAP[before zend_register_default_classes]: brk=20079000 used=392796 remaining_to_stack_limit=28672 sbrk_calls=39 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=20078000
MicroPHP: HEAP[before zend_register_interfaces]: brk=20079000 used=392796 remaining_to_stack_limit=28672 sbrk_calls=39 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=20078000
```

`zend_register_interfaces()` completed:

```text
MicroPHP: HEAP[after zend_register_interfaces]: brk=2007C000 used=405084 remaining_to_stack_limit=16384 sbrk_calls=42 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007B000
MicroPHP: HEAP[before zend_register_default_exception]: brk=2007C000 used=405084 remaining_to_stack_limit=16384 sbrk_calls=42 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007B000
```

Interfaces therefore grew the program break by 12,288 bytes. Default exception registration then performed a long series of small allocations, including class-entry-sized 328-byte blocks, 256-byte and 512-byte blocks, and many 16-112-byte blocks. It consumed the remaining four 4-KiB heap increments. The transcript ends:

```text
malloc 88 2007FEE8->2007FF40
malloc 88 2007FF48->2007FFA0
malloc 88 failed to allocate memory

*** PANIC ***
```

There is no `after zend_register_default_exception` marker. The active substep is conclusively `zend_register_default_exception()`. The final request is a normal 88-byte `malloc`; the failure follows hundreds of small successful allocations and a steady approach to `__StackLimit`. This is cumulative exhaustion.

The more important system-level result is that PHP had already consumed 392,796 heap bytes before `zend_register_default_classes()` began, leaving only 28,672 bytes for all Core classes. Core still had default exceptions, iterator wrapper, Closure, Generator, WeakReference, Attribute, enums, and `stdClass` remaining. Narrowing only within exception registration will not make the current startup fit.

## Direction for the next stage

Investigate and quantify the **392,796 bytes consumed before Core MINIT**. Do not remove exception classes or patch around the failed 88-byte allocation.

1. Keep the current heap probe and add coarse heap checkpoints within `php_module_startup()` at least:
   - immediately before and after `zend_startup()`;
   - after main-symbol and binary initialization;
   - after ini-entry registration;
   - after stream-wrapper, auto-global, and SAPI content-type initialization;
   - immediately before and after `php_register_internal_extensions_func()`;
   - immediately before `zend_startup_modules()`.
2. Instrument internal module **registration**, not only module MINIT. Around each entry passed through `php_register_extensions()`/`zend_register_module_ex()`, report the module name and heap before/after. The current internal set is `date`, `pcre`, `hash`, `json`, `random`, `reflection`, `standard`, `spl`, and `uri`; Core's built-in function registration during `zend_startup()` must also be measured.
3. Keep reporting allocation-free high-water data at checkpoints. The malloc low-water log may remain for this diagnostic run, but increase or disable its successful-allocation verbosity if it obscures the coarse phase results; failure output must remain enabled.
4. Produce a table of heap growth by phase and by registered module. Explain which allocations are persistent startup metadata rather than temporary memory that could be released.
5. Based on that table, propose the smallest supported configuration that leaves enough heap for mandatory Core classes and a trivial script. The product requirement permits a very small PHP feature set. Treat exceptions and the core language runtime as mandatory; evaluate optional extensions and their registered function tables first.
6. Do not yet delete `date`, `pcre`, `hash`, `json`, `random`, `reflection`, `standard`, `spl`, or `uri` merely by assumption. Identify dependencies and estimate or measure the recovered heap for each candidate. `standard` in particular has broad engine and stream dependencies and must not be removed wholesale without a link/runtime plan.
7. Clean-build, verify zero unresolved symbols, record the exact UF2 hash, and prepare the next hardware measurement.

## Acceptance criteria for the next review

- A buildable diagnostic patch measures the major pre-Core phases.
- Internal module registration costs are reported individually.
- The report accounts for the 392,796-byte pre-Core high-water mark closely enough to identify the dominant consumers.
- Any proposed feature exclusions include dependency evidence and expected heap recovery.
- No mandatory Core exception semantics are removed.
