# Stage 018 (reviews/017 correction stage) — Execution status correctness and heap probe

Date: 2026-09-08

Status: ready for user/reviewer inspection. Two documentation/behavior
corrections plus new, real link-time evidence for the heap strategy. Per
`reviews/017`'s explicit scope limit, `ext/spl/spl_directory.c` and every
other DIR/dirent/socket/mmap/fiber cause remain untouched — this stage does
not attempt to make `libphp.a` link.

## Result

- `platform/pico/main_php.c` no longer treats "the try block returned" as
  success: it captures `zend_eval_string()`'s actual return value, detects
  a Zend bailout via `zend_catch`, and prints three distinct outcomes
  (success / ordinary failure / bailout) instead of one unconditional
  "finished" message.
- `reviews/016-pico-embed-integration.md`'s heap-strategy section is
  corrected: it no longer implies the Stage 0 probe validated a working
  malloc/`_sbrk` path (it never called `malloc()`).
- A new, isolated `microphp_allocator_probe` Pico SDK target
  (`platform/pico/allocator_probe.c`) was added, has **no PHP dependency**,
  and both compiles and links successfully today, without
  `--specs=nosys.specs`. Its generated linker map confirms `_sbrk` resolves
  to Pico SDK's `pico_clib_interface/newlib_interface.c.o` — real link-time
  evidence, not just source inspection.

## Correction 1: `platform/pico/main_php.c` execution-status handling

**Before** (Stage 016): `zend_eval_string()`'s return value was discarded,
and there was no `zend_catch`, so any outcome — success, an ordinary
compile/runtime failure, or a fatal-error/`exit()` bailout — printed the
same "script execution finished; shutting PHP down" message. A failure
could be misreported as if nothing went wrong.

**After**:

```c
zend_result eval_result = FAILURE;
bool bailed_out = false;

zend_first_try {
    eval_result = zend_eval_string(MICROPHP_SCRIPT, NULL, "MicroPHP main.php");
} zend_catch {
    bailed_out = true;
} zend_end_try();

if (bailed_out) {
    printf("MicroPHP: script execution bailed out (fatal error or exit()).\n");
} else if (eval_result == SUCCESS) {
    printf("MicroPHP: script executed successfully.\n");
} else {
    printf("MicroPHP: script execution failed (compile or runtime error).\n");
}
```

`eval_result` is initialized to `FAILURE` before the try block, so a
bailout (which `longjmp`s past the assignment entirely) cannot leave a
stale `SUCCESS` value behind. `php_embed_shutdown()` is called whenever
`php_embed_init()` succeeded, in all three eval outcomes — documented in a
comment explaining why: every real PHP SAPI (CLI included) calls
`php_request_shutdown()`/`php_module_shutdown()` after its `zend_catch`
unconditionally, because shutdown is what restores consistent state, not
something a bailout makes unsafe to call; it is not a retry and does not
undo whatever caused the bailout.

**Verification**: `main_php.c` cannot yet be linked into a working firmware
(`libphp.a` does not exist — see Stage 016/`reviews/014`'s remaining
causes), so this was verified by compiling it directly as part of the real
`microphp` CMake target:

```sh
ninja -C build/platform CMakeFiles/microphp.dir/main_php.c.o
```

Result: exit 0. Only pre-existing, unrelated warnings appear
(`memrchr`/`mempcpy` implicit-declaration warnings from `Zend/zend_operators.h`,
present regardless of this stage's changes — this target's newlib lacks
these GNU extensions; out of scope here). Linking `microphp.elf` itself
still fails for the same, already-known, unfixed reason
(`build/php-src/.libs/libphp.a` missing).

## Correction 2: `reviews/016`'s heap-strategy documentation

Added a correction note directly in `reviews/016-pico-embed-integration.md`
(rather than silently rewriting the original claim) stating precisely what
`reviews/017` required:

- the Stage 0 probe only calls `puts()`/`sleep_ms()`, never
  `malloc()`/`free()`/`_sbrk()`, and its ELF contains none of those symbols;
- Pico SDK's internal-RAM `_sbrk` and the relevant linker symbols were
  inspected in source (during the `reviews/017` review itself), which is
  evidence but not a link or runtime test;
- symbol selection for the actual `microphp`/`libphp.a` link remains
  unverified;
- allocation success and usable headroom remain unverified on device.

It links forward to this stage's allocator probe for the link-time
evidence that inspection alone could not provide.

## New: `microphp_allocator_probe` — link-time heap evidence

`platform/pico/allocator_probe.c`: a minimal, PHP-independent program that
calls `malloc(4096)`, writes a known byte pattern through the returned
buffer, verifies every byte, and calls `free()`. Added as its own
`add_executable` target in `platform/pico/CMakeLists.txt`, linking only
`pico_stdlib` (same as the Stage 0 probe) — deliberately isolated from the
PHP-dependent `microphp` target so it can build and link today, unblocked
by the DIR/dirent causes.

### Build/link result

```sh
cmake -S platform/pico -B build/platform -G Ninja \
  -DPICO_BOARD=pico2_w -DPICO_PLATFORM=rp2350-arm-s -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build/platform --target microphp_allocator_probe
```

Exit 0. `build/platform/microphp_allocator_probe.elf` produced (507752
bytes on disk; see size report below for the actual Flash/RAM figures). No
`--specs=nosys.specs` was used anywhere in this configuration — confirmed
by inspecting `platform/pico/CMakeLists.txt`, which has never referenced
that flag for any target; it is only ever exported inside
`scripts/build.sh`'s `prepare-php` stage for `build/php-src`'s own
configure/compile, never for a Pico CMake build.

### Symbol resolution evidence

```sh
$ arm-none-eabi-nm build/platform/microphp_allocator_probe.elf | grep -i sbrk
1000262c W _sbrk
10004e70 T _sbrk_r
```

`_sbrk` links as a defined (not undefined) weak symbol. The generated
linker map (`build/platform/microphp_allocator_probe.elf.map`) identifies
its exact source:

```
.text._sbrk    0x1000262c       0x2c CMakeFiles/microphp_allocator_probe.dir/opt/pico-sdk/src/rp2_common/pico_clib_interface/newlib_interface.c.o
                0x1000262c                _sbrk
```

This confirms, empirically, that Pico SDK's own
`pico_clib_interface/newlib_interface.c` provides `_sbrk` for a program
built this way — exactly matching the source-level prediction in
`reviews/017`, now backed by a real link.

(Note: `pico_add_extra_outputs` already generates
`<target>.elf.map` automatically; the `target_link_options(... "LINKER:-Map=...")`
line added to both the `microphp` and `microphp_allocator_probe` targets in
`platform/pico/CMakeLists.txt` is redundant with that default and was not
the map actually produced — a minor, harmless inconsistency left as-is
rather than expanded into an unrelated cleanup.)

### Flash/RAM size

```sh
$ arm-none-eabi-size build/platform/microphp_allocator_probe.elf
   text    data     bss     dec     hex filename
  31704       0    2692   34396    865c microphp_allocator_probe.elf
```

## What this is not

This is compile/link evidence only. `malloc()`/`free()` were never
executed — no board was connected, flashed, or observed in this stage.
Whether the allocation actually succeeds, what headroom remains inside the
520 KB SRAM budget once PHP's own memory manager is added, and whether the
write-verification in `allocator_probe.c` passes are all unverified until a
real device runs this firmware.

## Disabled functionality / shim semantics

None. No PHP source or configure files were touched. `ext/spl/spl_directory.c`
and all other `reviews/014`-tracked causes remain exactly as they were.

## Patch dependencies

None — no `patches/*.patch` file was added in this stage.

## Scope limits observed

Per `reviews/017`'s explicit prohibitions: `ext/spl/spl_directory.c`, other
DIR/dirent code, socket streams, mmap handling, fibers, and Zend allocation
internals were not modified. No attempt was made to make `libphp.a` link by
adding unrelated stubs. No hardware was flashed. No external RAM or Flash
was assumed.

## Before / after

| Check | Before (Stage 016) | After (Stage 018) |
|---|---|---|
| `main_php.c` on eval failure/bailout | prints the same "finished" message as success | prints a distinct message per outcome (success / failure / bailout) |
| `reviews/016` heap claim | implied Stage 0 already validated a working heap | corrected: Stage 0 never called malloc; only source inspection existed |
| `_sbrk` symbol resolution | source inspection only (`reviews/017`) | confirmed via a real linked ELF + map: `pico_clib_interface/newlib_interface.c.o` |
| `microphp_allocator_probe` target | did not exist | compiles and links, exit 0, no `--specs=nosys.specs` |

`git -C php-src status --porcelain` is empty before and after.

## Next stage

Per `reviews/017`'s "Direction after the correction stage": investigate
`ext/spl/spl_directory.c`'s `DT_DIR`/`DT_REG` dependency as its own,
separate cause — first determining whether SPL's directory classes can be
excluded from registration and the build entirely (preferred, since this
functionality is unreachable without a filesystem, which does not exist
yet per PLAN.md Milestone 3) before considering an explicit
unsupported-behavior patch. Do not combine that work with this stage.
