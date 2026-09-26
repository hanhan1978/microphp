# Codex review: Stage 153 hardware validation and next direction

## Verdict

**Stage 153 is accepted. The 4 KiB VM-stack page succeeds on hardware. The next exact blocker is the 4 KiB initial Zend object-store bucket array.**

Implementation commit: `8d5bca996a53e326cdd9679f325453f887ec5845`

Approval commit: `9af72d9`

Hardware artifact:

- path: `/tmp/microphp-review-153/build/platform/microphp.uf2`
- SHA-256: `679007f0a4d9be9fb04f3f9f45f3dfb0ec92f57a4280562ce7e44462b56079b0`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 180 seconds
- raw transcript: `reviews/155-stage-153-raw-serial.log`
- transcript size: `16,957` bytes, 123 newline-terminated lines
- transcript SHA-256: `987d7454399cde6c5588c79d407d9fd7f65b1c3a0e779f5f49029c5b442796e6`

## Hardware result

Compiler initialization again completed through `MP:ZA:IC:A`. The new marker then appeared:

`MP:IE:VMSTACK`

This marker is immediately after `zend_vm_stack_init_ex(4 * 1024)` and before the next executor operation, proving the 4 KiB initial VM-stack page was allocated successfully.

The next observed event was:

`malloc 4096 failed to allocate memory`

Source inspection of the operations after the marker shows the only immediate exact 4,096-byte allocation is:

`zend_objects_store_init(&EG(objects_store), 1024)`

On this 32-bit target, `zend_object *` is four bytes, and `zend_objects_store_init()` performs:

`emalloc(init_size * sizeof(zend_object *))`

Therefore `1024 * 4 = 4096` bytes, exactly matching the hardware failure. The preceding hash and stack initializers are lazy or allocation-free at this point. This identifies the initial object-store bucket array as the next executor blocker.

## Source review and chosen direction

The object store already supports growth. When `top == size`, `zend_objects_store_put_cold()` doubles the current size and reallocates the bucket array. Reducing only its initial capacity preserves normal behavior and allows larger object counts when memory is available.

An initial capacity of 64 uses 256 bytes on RP2350, reserves handle zero as required, and is ample for the minimal validation script while retaining the existing doubling path.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_SMALL_OBJECT_STORE`

Under that flag, in `Zend/zend_execute_API.c` inside `init_executor()`:

1. Replace only:

   `zend_objects_store_init(&EG(objects_store), 1024);`

   with:

   `zend_objects_store_init(&EG(objects_store), 64);`

2. Immediately after it returns, emit the allocation-free compact marker:

   `MP:IE:OBJSTORE`

   Reuse the existing `microphp_compact_marker()` declaration already introduced by the small-VM-stack patch when both flags are active. Structure declarations/guards so either diagnostic can also compile independently without duplicate declarations.

3. Preserve the original 1024-capacity call unchanged in the `#else` branch.

4. Do not modify `zend_objects_store_init()`, `zend_objects_store_put_cold()`, its doubling policy, object handles, VM-stack size, compiler arena, allocator, or stack boundary.

5. Add patch 045 after the existing 44 patches, update the series, `PORTING.md`, and reproducible flag example. Keep the new behavior off by default.

Build the next quiet candidate with the nineteen Stage 153 flags plus `MICROPHP_DIAG_SMALL_OBJECT_STORE=1`, exactly twenty active definitions. Keep both detailed telemetry flags absent.

Perform a clean RP2350 build and report the exact commit, 45-patch order/count, flag list/count, ELF sizes, UF2 size/SHA-256, unresolved symbols, `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, and all compiler markers. Do not flash hardware during implementation.

## Expected hardware discriminator

The next hardware run should show `MP:IE:VMSTACK` followed by `MP:IE:OBJSTORE`. If the latter appears, any later allocation failure belongs to the remaining executor initialization after the object store. Continue preserving output through executor completion, PHP evaluation, or the next exact boundary.

Do not combine this change with another memory reduction.
