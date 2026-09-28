# Stage 157 (reviews/156 next stage) — small initial Zend object-store capacity diagnostic

Date: 2026-09-28

Status: `patches/045-small-object-store-diag.patch` (new, `php-src`)
adds `MICROPHP_DIAG_SMALL_OBJECT_STORE`, a new off-by-default
diagnostic that replaces `Zend/zend_execute_API.c`'s `init_executor()`
call `zend_objects_store_init(&EG(objects_store), 1024)` with
`zend_objects_store_init(&EG(objects_store), 64)`, followed by one
allocation-free compact marker, `MP:IE:OBJSTORE`. It reuses the
`microphp_compact_marker()` extern declaration patches/044 already
introduced in this file, widening that declaration's guard so either
diagnostic works independently without a duplicate declaration.
Neither `zend_objects_store_init()`, `zend_objects_store_put_cold()`,
its doubling policy, object handles, VM-stack size, the compiler
arena, allocator behavior, nor the stack boundary is modified. The
candidate (the nineteen Stage 153 flags plus this new one, twenty
total) builds cleanly with zero unresolved symbols; the ELF carries
all twenty macros, both executor markers (`MP:IE:VMSTACK` and the new
`MP:IE:OBJSTORE`) exactly once each, and all seven previously-established
compiler markers. **Per reviews/156's explicit instruction, no
hardware flash was performed in this implementation stage.**

## Result

- `Zend/zend_execute_API.c`:
  - The `extern void microphp_compact_marker(const char *marker);`
    declaration patches/044 added (previously guarded solely by
    `MICROPHP_DIAG_SMALL_VM_STACK`, inline inside that diagnostic's own
    block) is hoisted just above that block, now guarded by `defined(
    MICROPHP_DIAG_SMALL_VM_STACK) || defined(MICROPHP_DIAG_SMALL_OBJECT_STORE)`
    so it is available to either diagnostic independently. Patches/044's
    own `#ifdef MICROPHP_DIAG_SMALL_VM_STACK` block otherwise keeps its
    exact behavior unchanged — it only swaps `zend_vm_stack_init()`
    for `zend_vm_stack_init_ex(4 * 1024)` plus `MP:IE:VMSTACK` when
    `MICROPHP_DIAG_SMALL_VM_STACK` itself is defined, unaffected by
    `MICROPHP_DIAG_SMALL_OBJECT_STORE` alone.
  - `init_executor()`'s `zend_objects_store_init(&EG(objects_store),
    1024);` statement is wrapped in `#ifdef
    MICROPHP_DIAG_SMALL_OBJECT_STORE / #else / #endif`: under the
    diagnostic, the call becomes `zend_objects_store_init(&EG(objects_store),
    64);` followed by one `microphp_compact_marker("MP:IE:OBJSTORE")`
    call; under `#else`, the original call is byte-for-byte unchanged.
    No other statement in `init_executor()` is touched.
- All forty-five patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current twenty-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 153's hardware
  result and this stage, and its patch-count/list bullet updated from
  44 to 45 patches (twenty-seven temporary diagnostic patches,
  `patches/019`-`045`).

## Starting point

`reviews/154-...` (approval) accepted Stage 153 (the small initial
VM-stack page, patches/044) for hardware validation.
`reviews/156-codex-review-stage-153-hardware.md` reported the real
hardware transcript (`reviews/155-stage-153-raw-serial.log`): compiler
initialization again completed through `MP:ZA:IC:A`, and the new
`MP:IE:VMSTACK` marker then appeared immediately after
`zend_vm_stack_init_ex(4 * 1024)`, proving the 4 KiB initial VM-stack
page was allocated successfully. The next observed event was `malloc
4096 failed to allocate memory`.

Source inspection in the review found the only immediate exact
4,096-byte allocation after the marker is
`zend_objects_store_init(&EG(objects_store), 1024)`: on this 32-bit
target, `zend_object*` is four bytes, and `zend_objects_store_init()`
performs `emalloc(init_size * sizeof(zend_object *))`, so
`1024 * 4 = 4,096` bytes, exactly matching the hardware failure. The
preceding hash and stack initializers (`zend_hash_init()`,
`zend_stack_init()`) are lazy or allocation-free at this point. The
object store already supports growth — `zend_objects_store_put_cold()`
doubles the current size and reallocates the bucket array once
`top == size` — so reviews/156 directed reducing only the initial
capacity to 64 (256 bytes on RP2350, still reserving handle zero as
required, ample for the minimal validation script) while retaining the
existing doubling path, and reusing patches/044's
`microphp_compact_marker()` declaration with its guard widened for
independent use by either diagnostic.

## Verification performed this stage

- Rebuilt the candidate (forty-five patches applied, the nineteen
  Stage 153 flags plus `MICROPHP_DIAG_SMALL_OBJECT_STORE`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly twenty macros: the nineteen Stage 153 flags plus the new
  one; both detailed telemetry flags remain absent.
- Confirmed via `strings` on the final ELF that both `"MP:IE:VMSTACK"`
  and the new `"MP:IE:OBJSTORE"` appear **exactly once each**
  (exact-line matches).
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the
  binary, alongside both executor markers — nine `MP:*` strings total.
- FLASH `text` 2,321,372 bytes / `bss` 93,460 bytes (dec 2,414,832, hex
  `0x24d8f0`) — only 8 bytes larger than Stage 153's own candidate
  (2,321,364 bytes), consistent with one integer-literal change (1024
  → 64) plus one short marker-string call, with no other code-size
  effect.
- `microphp.uf2`: size `4,635,136` bytes (unchanged from Stage 153's);
  SHA-256 (64 hex characters, verified via `awk '{print length($1)}'`
  on the raw `sha256sum` output before transcribing):
  `4a9a64208f588819a7da49378b696c80a6ddc1499048c450756d4a17654b220b`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage. `patches/045`'s functional-path change is a pure
  `#ifdef`/`#else`/`#endif` wrap around one pre-existing statement,
  with that statement preserved verbatim in `#else`; its declaration
  hoist is a pure move with a strictly widened (never narrower) guard,
  so `MICROPHP_DIAG_SMALL_VM_STACK`'s own behavior is unaffected when
  `MICROPHP_DIAG_SMALL_OBJECT_STORE` is also defined — verified
  directly by inspecting the diff. With both flags undefined, this
  file is byte-for-byte identical to its pre-patches/045 state.

## Chosen change

`patches/045-small-object-store-diag.patch`, one file
(`Zend/zend_execute_API.c`): hoists and re-guards the existing
`microphp_compact_marker()` declaration for shared, independent reuse,
and wraps the `zend_objects_store_init(&EG(objects_store), 1024)` call
in `init_executor()` so the diagnostic build reduces the initial
capacity to 64 and emits one `MP:IE:OBJSTORE` marker, while `#else`
reproduces the original call byte-for-byte. `zend_objects_store_init()`
itself, `zend_objects_store_put_cold()`, its doubling policy, object
handles, VM-stack size, the compiler arena, allocator behavior, and
the stack boundary are all untouched.

## Patch dependencies

Layered on top of `patches/001`-`044` (all kept active, unchanged).
Touches the same file as `patches/044`
(`Zend/zend_execute_API.c`), moving and re-guarding its declaration
rather than duplicating it — confirmed by `patch --fuzz=0` applying
all forty-five patches cleanly in sequence with no fuzz or offset
warnings.

## Scope limits observed

Per reviews/156's explicit prohibitions: `zend_objects_store_init()`,
`zend_objects_store_put_cold()`, its doubling policy, object handles,
VM-stack size, the compiler arena, allocator behavior, and the stack
boundary are all unmodified; no other memory reduction was combined
into this candidate. No hardware flash was performed and no runtime
success is claimed in this stage.

## Next stage

Per reviews/156's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture at least 180 seconds of transcript, and
confirm `MP:IE:VMSTACK` is followed by the new `MP:IE:OBJSTORE`. If it
appears, any later allocation failure belongs to the remaining
executor initialization after the object store — continue preserving
output through executor completion, PHP evaluation, or the next exact
boundary. Do not combine this change with another memory reduction.
