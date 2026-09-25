# Codex review: Stage 149 hardware validation and next direction

## Verdict

**Stage 149 is accepted and achieved the first complete compiler initialization on RP2350. The next blocker is the stock 256 KiB Zend VM-stack page allocated at the start of `init_executor()`. The next candidate should use Zend's existing small-page initialization API with a 4 KiB page.**

Implementation commit: `475fb45ee3b6da13072b1ef16841a7dea83c3067`

Approval commit: `7361323`

Hardware artifact:

- path: `/tmp/microphp-review-149/build/platform/microphp.uf2`
- SHA-256: `69be157d683599ff27ad0b86839c2000b956220d520d7dd8137bae19700ee647`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 180 seconds
- raw transcript: `reviews/151-stage-149-raw-serial.log`
- transcript size: `16,931` bytes, 122 newline-terminated lines
- transcript SHA-256: `1531a63657f2f0bd9a42de2def98f18cdbce28dc1c4418326fa93760afb83148`

## Hardware result

The new branch executed and retained the page:

`HEAP[standard MINIT: skipped url_scanner_ex (diagnostic)]: brk=2007E000 ... remaining_to_stack_limit=8192 sbrk_calls=42`

The same state remained through standard MINIT, module startup, request-startup entry, interned-string activation, output activation, `zend_activate()` entry, and `gc_reset()` completion.

For the first time, every compiler marker appeared in order:

- `MP:ZA:IC:B`
- `MP:IC:ARENA`
- `MP:IC:DATA`
- `MP:IC:RSRC`
- `MP:IC:STREAM`
- `MP:IC:EXIT`
- `MP:ZA:IC:A`

This is conclusive evidence that `init_compiler()` completed on the real RP2350.

Immediately afterward, the heap report showed break `0x20080000`, zero remaining to the configured stack limit, and the next operation was `init_executor()`. It failed with:

`malloc 262144 failed to allocate memory`

The exact request size matches Zend's default VM stack page:

- `ZEND_VM_STACK_PAGE_SLOTS` is `16 * 1024`;
- a 32-bit PHP `zval` is 16 bytes;
- `16,384 * 16 = 262,144` bytes; and
- `init_executor()` calls `zend_vm_stack_init()`, which allocates one default page of that size.

This stock desktop/server default can never fit in the remaining RP2350 SRAM. It is now the first proven executor blocker.

## Source review and chosen direction

Zend already provides `zend_vm_stack_init_ex(size_t page_size)`. It requires a positive power-of-two size, stores that size in `EG(vm_stack_page_size)`, allocates the first page, and allows `zend_vm_stack_extend()` to add another page later when a call frame does not fit.

A 4 KiB page is a reasonable first embedded diagnostic size: it is a valid power of two, retains the normal paged-growth mechanism, and supports far more than the minimal test script's initial call-frame requirement without reserving 256 KiB up front.

The Stage 149 compiler arena's 4 KiB logical request caused an 8 KiB `sbrk` increment and consumed the currently available region. Therefore the 4 KiB VM-stack candidate may still fail until another page is recovered. That does not change the source decision: replacing the impossible 256 KiB initial page is necessary, and it must be tested as a single isolated change before another memory reduction is selected.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_SMALL_VM_STACK`

Under that flag, in `Zend/zend_execute_API.c` inside `init_executor()`:

1. Replace only `zend_vm_stack_init()` with:

   `zend_vm_stack_init_ex(4 * 1024);`

2. Immediately after the call returns, emit one allocation-free compact marker:

   `MP:IE:VMSTACK`

   Reuse the existing `microphp_compact_marker()` helper and provide a flag-local declaration as needed. The marker must occur directly after VM-stack allocation, before `zend_hash_init(&EG(symbol_table), ...)`, so hardware can distinguish failure of the stack page from a later executor allocation.

3. Preserve the original `zend_vm_stack_init()` call unchanged in the `#else` branch.

4. Do not change `ZEND_VM_STACK_PAGE_SLOTS` globally. Do not alter `zend_vm_stack_init_ex()`, `zend_vm_stack_extend()`, call-frame sizing, the compiler arena, allocator behavior, or stack boundary.

5. Add patch 044 after the existing 43 patches, update `patches/series`, `PORTING.md`, and the reproducible build-flag example. Keep it inactive by default.

Build the next quiet candidate with all eighteen Stage 149 flags plus `MICROPHP_DIAG_SMALL_VM_STACK=1`, for exactly nineteen active diagnostic definitions. Keep both detailed telemetry flags absent.

Perform a clean RP2350 build and report the exact commit, 44-patch order/count, active definition list/count, ELF sizes, UF2 size/SHA-256, unresolved symbols, presence of `MP:IE:VMSTACK`, and all existing compiler markers. Do not flash hardware in the implementation stage.

## Expected hardware discriminator

On the next hardware run:

- if `malloc 4096` fails and `MP:IE:VMSTACK` is absent, the small VM-stack allocation itself needs another retained allocator page;
- if `MP:IE:VMSTACK` appears, the 4 KiB VM page succeeded and any later failure belongs to the following executor initialization operation;
- if executor initialization completes, continue through PHP code evaluation and look for `MICROPHP_RUNTIME_OK`.

Do not combine the small VM stack with another module omission or memory reduction in the same candidate.
