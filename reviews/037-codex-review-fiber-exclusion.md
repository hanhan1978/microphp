# Codex review — Stage 036 Fiber exclusion

Date: 2026-09-09

Reviewed commit: `b839beb` (`Sixteenth porting patch: disable Fiber as an explicit build feature`)

## Verdict

**Accepted. Proceed to the next stage.**

This stage reaches a major project milestone: the complete cross-compiled
`libphp.a` is produced successfully for the first time. The remaining failure
is now at the Pico firmware link, rather than inside the PHP build.

No blocking defect was found in `patches/016-disable-fibers.patch` or its build
integration. Fiber is removed as an explicit MicroPHP product feature while
ordinary calls, generators, the VM, and direct GC destructor processing remain
available.

## Independent verification

I independently reran the official clean preparation and PHP build on
`hanhan@192.168.10.26` from `/home/hanhan/dev/microphp`.

- `prepare-php` completed successfully with all sixteen patches.
- `build/php-src/.libs/libphp.a` was produced successfully and is 12,258,432
  bytes.
- The generated PHP Makefile contains no `zend_fibers`, `make_arm`, or
  `jump_arm` build objects.
- `arm-none-eabi-nm` finds no `zend_fiber_*` or `zend_ce_fiber` symbol in the
  archive.
- The repository remained clean after the verification run.
- The official build reaches the firmware linker and reproduces the documented
  failure: FLASH overflows by 4,590,168 bytes and RAM by 360,072 bytes, followed
  by unresolved POSIX filesystem/process symbols.

The guards cover class registration, request initialization and shutdown, ini
registration, observers, the GC destructor-fiber machinery, ReflectionFiber,
and the native context backend. The VM's switch-block helpers become safe
inline no-ops when Fiber support is absent. The direct GC destructor path is
retained. The default remains enabled for ordinary configure builds and the
Windows build path is unchanged.

The hand edit to `php_reflection_arginfo.h` is acceptable for this stage. The
builder lacks a host PHP executable for regeneration, the edit mirrors the
source guard, and the limitation is recorded clearly. It should remain visible
as maintenance debt if the upstream PHP snapshot is later changed.

## Direction for the next stage

Make the next stage a **link reachability and size baseline**, before adding
POSIX shims or removing more PHP functionality.

The current archive was compiled without per-function/per-data sections. A
static linker can therefore retain unrelated functions and their references
when it pulls an object file for one required symbol. Adding dozens of shims
now could implement dependencies that disappear once unreachable sections are
discarded. The next result must show the smaller, actually reachable program
and its remaining dependencies.

### Required work

1. Change the MicroPHP cross-build flags so PHP C sources are compiled for
   size with `-Os -ffunction-sections -fdata-sections`.
2. Link the Pico `microphp` target with `-Wl,--gc-sections` (using the proper
   CMake linker-option form already used by the project).
3. Keep this stage limited to build configuration and measurement. Do **not**
   add implementations for `fork`, `exec`, `pipe`, users/groups, filesystem,
   or other POSIX functions, and do not disable extensions or PHP functions in
   the same commit.
4. Defer LTO for now. First obtain a stable, inspectable baseline from section
   garbage collection; LTO may be evaluated in a later isolated stage.
5. Confirm that the required execution route remains reachable:
   `main_php.c` -> `php_embed_init()` -> `zend_eval_string()`.
6. Run the official clean build from patch application through the firmware
   link. Preserve the linker map even when the link fails, if the toolchain
   emits one.
7. Report before/after evidence:
   - `libphp.a` byte size;
   - FLASH and RAM overflow amounts;
   - the unique unresolved-symbol list after garbage collection;
   - the largest retained sections or objects visible in the map;
   - whether a firmware ELF/UF2 was produced.
8. Explain which unresolved references disappeared and which remain. Treat the
   remaining list as the input for the following design stage; do not conceal
   an expected nonzero linker exit code.
9. Update `PORTING.md`, add the stage review/evidence file, make one focused
   commit, and stop for review.

### Acceptance criteria

- All sixteen existing PHP patches still apply cleanly.
- `libphp.a` still builds with no Fiber objects or Fiber symbols.
- PHP and the firmware target use the intended size/section flags, demonstrated
  from verbose build or generated build files rather than only source text.
- The linker is demonstrably discarding unused sections.
- The new capacity figures and remaining unique unresolved symbols are recorded
  exactly.
- No speculative POSIX shim and no new feature removal is included.
- The repository is clean after the single stage commit.

Firmware linking is allowed to remain unsuccessful in this next stage. Its
purpose is to establish the honest minimum reachable surface so the subsequent
stage can choose feature exclusions and the smallest required Pico platform
layer from evidence.
