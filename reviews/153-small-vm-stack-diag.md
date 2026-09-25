# Stage 153 (reviews/152 next stage) — small initial Zend VM-stack page diagnostic

Date: 2026-09-25

Status: `patches/044-small-vm-stack-diag.patch` (new, `php-src`) adds
`MICROPHP_DIAG_SMALL_VM_STACK`, a new off-by-default diagnostic that
replaces `Zend/zend_execute_API.c`'s `init_executor()`'s
`zend_vm_stack_init()` call with Zend's own existing
`zend_vm_stack_init_ex(4 * 1024)`, followed by one allocation-free
compact marker, `MP:IE:VMSTACK`, placed before the following
`zend_hash_init(&EG(symbol_table), ...)` call. Neither
`ZEND_VM_STACK_PAGE_SLOTS`, `zend_vm_stack_init_ex()`,
`zend_vm_stack_extend()`, nor call-frame sizing is modified. The
candidate (the eighteen Stage 149 flags plus this new one, nineteen
total) builds cleanly with zero unresolved symbols; the ELF carries
all nineteen macros, the new `MP:IE:VMSTACK` marker exactly once, and
all seven previously-established compact compiler markers. **Per
reviews/152's explicit instruction, no hardware flash was performed in
this implementation stage.**

## Result

- `Zend/zend_execute_API.c`'s `init_executor()`: the single
  `zend_vm_stack_init();` statement is wrapped in `#ifdef
  MICROPHP_DIAG_SMALL_VM_STACK / #else / #endif`. Under the
  diagnostic, a local `extern void microphp_compact_marker(const char
  *marker);` declaration (this file had no prior declaration of it) is
  followed by `zend_vm_stack_init_ex(4 * 1024);` and one
  `microphp_compact_marker("MP:IE:VMSTACK")` call, placed immediately
  before the following `zend_hash_init(&EG(symbol_table), ...)` call
  so hardware can distinguish failure of the VM-stack page itself from
  a later executor allocation. Under `#else`, the original
  `zend_vm_stack_init()` call is byte-for-byte unchanged.
- No other statement in `init_executor()` — before or after this one
  — is touched.
- All forty-four patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to the
  current nineteen-flag combination.
- `PORTING.md`'s changelog updated to narrate Stage 149's hardware
  milestone (first complete `init_compiler()` on real hardware) and
  this stage, and its patch-count/list bullet updated from 43 to 44
  patches (twenty-six temporary diagnostic patches, `patches/019`-`044`).

## Starting point

`reviews/150-...` (approval) accepted Stage 149 (the standard
`url_scanner_ex` four-lifecycle omission, patches/043) for hardware
validation. `reviews/152-codex-review-stage-149-hardware.md` reported
the real hardware transcript (`reviews/151-stage-149-raw-serial.log`):
the new omission branch executed and retained the page Stage 141
recovered (break `0x2007e000`, 8,192 bytes remaining, 42 `sbrk`
calls), which held through standard MINIT completion, module startup,
request-startup entry, interned-string activation, output activation,
`zend_activate()` entry, and `gc_reset()` completion. For the first
time, every `init_compiler()` marker appeared in order (`MP:ZA:IC:B`,
`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
`MP:IC:EXIT`, `MP:ZA:IC:A`) — conclusive evidence `init_compiler()`
completed on the real RP2350.

Immediately afterward, with break `0x20080000` and zero bytes
remaining to the configured stack limit, `init_executor()` failed:
`malloc 262144 failed to allocate memory`. The review confirmed the
exact request size matches Zend's default VM-stack page
(`ZEND_VM_STACK_PAGE_SLOTS` is `16*1024`; a 32-bit `zval` is 16 bytes;
`16,384*16 = 262,144`) — a stock desktop/server default that can never
fit in the remaining RP2350 SRAM. Source review found Zend already
provides `zend_vm_stack_init_ex(size_t page_size)`, which stores the
given size in `EG(vm_stack_page_size)`, allocates one page of exactly
that size, and preserves the normal paged-growth mechanism
(`zend_vm_stack_extend()` adds another page later when a call frame
does not fit). reviews/152 directed a 4 KiB initial page as a
reasonable first embedded diagnostic size, noting the Stage 149
compiler arena's own 4 KiB request already consumed the currently
available region via an 8 KiB `sbrk` increment, so this candidate may
still fail until another page is recovered — that does not change the
source decision, and this change must be tested in isolation before
another memory reduction is selected.

## Verification performed this stage

- Rebuilt the candidate (forty-four patches applied, the eighteen
  Stage 149 flags plus `MICROPHP_DIAG_SMALL_VM_STACK`, via
  `MICROPHP_DIAG_CFLAGS`, with `prepare-php` re-run to capture the
  flags at `./configure` time) inside the pinned Docker builder image:
  the firmware link completed, and `arm-none-eabi-nm -u` on the final
  ELF reports **zero** unresolved symbols.
- Confirmed the actual compile command lines in the build log carry
  exactly nineteen macros: the eighteen Stage 149 flags plus the new
  one; both detailed telemetry flags remain absent.
- Confirmed via `strings` on the final ELF that the new marker string
  `"MP:IE:VMSTACK"` appears **exactly once** (exact-line match).
- Confirmed all seven previously-established compact compiler markers
  (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:B`, `MP:ZA:IC:A`) remain present in the
  binary alongside the new one.
- FLASH `text` 2,321,364 bytes / `bss` 93,460 bytes (dec 2,414,824, hex
  `0x24d8e8`) — only 16 bytes larger than Stage 149's own candidate
  (2,321,348 bytes), consistent with adding one function-pointer swap
  and one short marker-string call, with no other code-size effect.
- `microphp.uf2`: size `4,635,136` bytes (unchanged from Stage 149's,
  consistent with the negligible size delta not crossing a flash-page
  boundary); SHA-256 (64 hex characters, verified via `awk '{print
  length($1)}'` on the raw `sha256sum` output before transcribing):
  `6f47410fb83995cf258ebfe91ca83600e113e8edf8b3aa0997e8c76b428de420`.
- The diagnostics-off baseline was not independently rebuilt in this
  stage; `patches/044`'s only functional-path hunk is a pure
  `#ifdef`/`#else`/`#endif` wrap around one pre-existing statement,
  with that statement preserved verbatim in `#else`, matching every
  prior diagnostic stage's established zero-cost-when-off pattern.

## Chosen change

`patches/044-small-vm-stack-diag.patch`, one file
(`Zend/zend_execute_API.c`): wraps the `zend_vm_stack_init()` call in
`init_executor()` so the diagnostic build replaces it with
`zend_vm_stack_init_ex(4 * 1024)` plus one `MP:IE:VMSTACK` compact
marker, while `#else` reproduces the original call byte-for-byte.
Reuses the existing `microphp_compact_marker()` helper; introduces no
new reporter and touches no other file. `ZEND_VM_STACK_PAGE_SLOTS`,
`zend_vm_stack_init_ex()`, and `zend_vm_stack_extend()` are untouched.

## Patch dependencies

Layered on top of `patches/001`-`043` (all kept active, unchanged).
First patch to touch `Zend/zend_execute_API.c` — confirmed by `patch
--fuzz=0` applying all forty-four patches cleanly in sequence with no
fuzz or offset warnings.

## Scope limits observed

Per reviews/152's explicit prohibitions: `ZEND_VM_STACK_PAGE_SLOTS` is
not redefined globally; `zend_vm_stack_init_ex()`, `zend_vm_stack_extend()`,
and call-frame sizing are unmodified; the compiler arena, allocator
behavior, and stack boundary are unchanged; no other module or
memory-reduction change was combined into this candidate. No hardware
flash was performed and no runtime success is claimed in this stage.

## Next stage

Per reviews/152's expected hardware discriminator: flash the candidate
UF2 (SHA-256 above) to the RP2350 Pico 2 W with a privileged serial
reader already active, capture at least 180 seconds of transcript, and
observe the outcome immediately after the existing `init_compiler()`
markers complete:

- if `malloc 4096` fails and `MP:IE:VMSTACK` is absent, the small
  VM-stack allocation itself needs another retained allocator page;
- if `MP:IE:VMSTACK` appears, the 4 KiB VM page succeeded and any
  later failure belongs to the following executor-initialization
  operation;
- if executor initialization completes, continue through PHP code
  evaluation and look for `MICROPHP_RUNTIME_OK`.

Do not combine the small VM stack with another module omission or
memory reduction in the same candidate.
