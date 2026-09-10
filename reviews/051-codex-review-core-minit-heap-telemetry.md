# Codex review: Stage 50 Core MINIT heap telemetry

Date: 2026-09-10

## Verdict

**Changes requested before hardware acceptance.** The Core subphase markers and `_sbrk` high-water sampling are useful and correctly linked. One observability gap prevents this build from meeting Stage 49's acceptance criteria: the telemetry records a failed `_sbrk` only in static variables, but Pico SDK immediately panics in `check_alloc()` before the next `microphp_heap_report()` call can print those variables.

## Verified

- `git show --check 830959f` is clean.
- All 21 patches apply and the PHP static library and Pico 2 W firmware build successfully using the documented container pipeline.
- `__wrap__sbrk`, the original `_sbrk`, and `microphp_heap_report` are present in the final ELF.
- `arm-none-eabi-nm -u` produces no unresolved symbols.
- The independently rebuilt firmware size is 2,700,956 bytes text, 0 bytes data, and 93,788 bytes BSS.
- The independently rebuilt UF2 SHA-256 is `5001ba0ec10d940b52d65fb1a7c88cb7bde7772ab6bc0d74965aa13fbb24e8e1`, different from Stage 50's recorded `2bbf8865...`. As already observed in Stage 49, clean artifacts are not byte reproducible. Record the exact flashed hash; investigate reproducibility after runtime startup works.
- The connected board is currently in application mode (`2e8a:0009`), so this Stage 50 image was not flashed during this review.

## Blocking finding

`__wrap__sbrk()` calls the real `_sbrk()`, then records `last_sbrk_incr`, `last_sbrk_result`, and `sbrk_fail_count`. When the real allocator subsequently returns null, Pico SDK's `pico_malloc/malloc.c` immediately calls `panic("Out of memory")`. Execution never returns to the Core registration function, so its matching `after ...` checkpoint never runs.

Consequently, Stage 50's report statement that a hardware transcript can show “`sbrk_fails` incrementing at the point of failure” is not true for the failure already observed. The last visible checkpoint can identify the active Core registration and show the heap state before it, but the stored failure count, failed `_sbrk` increment, and result remain invisible. That may leave cumulative exhaustion and one large final request indistinguishable.

The present recursion-safety argument for `__wrap__sbrk()` itself is sound: it only updates fixed-size state. The ordinary checkpoint `printf` calls also occur outside the allocator. Keep both.

## Direction for the next stage

Amend the diagnostic implementation before flashing it:

1. Keep Patch 021's Core before/after markers and `_sbrk` checkpoint reports.
2. Make the failing allocation's operation and requested byte count visible **before** Pico SDK panics. Prefer Pico SDK's existing `PICO_DEBUG_MALLOC` path instead of introducing a second malloc wrapper.
3. Configure its low-water threshold so successful ordinary allocations are not all printed. The failure branches already print `malloc N failed`, `calloc N failed`, or `realloc N failed` immediately before `check_alloc()` panics. Also ensure the non-null “allocation end crosses `__StackLimit`” path is observable, either through a suitable low-water threshold or a small target-local change with equivalent behavior.
4. Confirm the chosen failure print cannot recursively allocate in this boot phase. If the SDK's `printf` path cannot be justified, emit a fixed-format record through a known non-allocating Pico stdio primitive; do not call formatted allocation or heap functions while inside the allocator.
5. Correct `reviews/050-core-minit-heap-localization.md` so it no longer claims the post-failure counters will be printed by a later checkpoint.
6. Rebuild and verify the final ELF still contains the intended hooks and no unresolved symbols.
7. Record the exact UF2 hash from that build. Then request BOOTSEL, flash it, and capture serial through panic.

## Hardware acceptance criteria

- The transcript identifies the active Core registration.
- The last checkpoint reports the heap break and remaining distance to `__StackLimit`.
- Immediately before `Out of mem`, the transcript reports whether `malloc`, `calloc`, or `realloc` failed and its requested byte count, or explicitly reports a non-null block crossing `__StackLimit`.
- The evidence distinguishes cumulative exhaustion from one oversized final request.
- No PHP feature is removed in this diagnostic stage.

