# Stage 020 (reviews/019 correction stage) — Match PHP's feature-test compile environment

Date: 2026-09-08

Status: ready for user/reviewer inspection. One focused CMake compile-
environment correction. Per `reviews/019`'s explicit scope limit,
`ext/spl/spl_directory.c` and every other php-src file remain untouched —
this stage does not attempt to make `libphp.a` link.

## Result

`platform/pico/main_php.c.o` now compiles with **zero implicit-function-
declaration warnings** (previously `memrchr()`/`mempcpy()`, reached through
`Zend/zend_operators.h`). `microphp_allocator_probe` was rebuilt and shows
no regression: identical size (`text 31704, data 0, bss 2692`) and
identical `_sbrk` symbol resolution
(`pico_clib_interface/newlib_interface.c.o`) as `reviews/018`.

## Starting point

`reviews/019-codex-review-execution-heap-evidence.md` accepted commit
`13583af` (the Stage 018 execution-status and heap-probe corrections) but
found one remaining integration defect: compiling `main_php.c` directly
(`ninja -C build/platform CMakeFiles/microphp.dir/main_php.c.o`) reported
implicit declarations for `memrchr()` and `mempcpy()`, reached through
PHP/Zend headers. The review identified this as a compile-*environment*
mismatch, not a pre-existing unrelated warning: PHP's own configure and
every object compile use `-D_GNU_SOURCE`, but the Pico CMake `microphp`
target did not define it, so newlib's `<string.h>` hid these GNU-extension
declarations from this one translation unit while the rest of `libphp.a`
(compiled with `_GNU_SOURCE`) sees them normally.

## First error / root cause

`Zend/zend_operators.h`'s `zend_memrchr()`/`zend_mempcpy()` inline helpers
call the real libc `memrchr()`/`mempcpy()`. newlib's `<string.h>` only
declares these non-standard (GNU/BSD) extensions when `_GNU_SOURCE` (or an
equivalent feature-test macro) is defined before the header is included.
`build/php-src`'s own build system passes `-D_GNU_SOURCE` to every single
compile unit (confirmed in every compile command captured across all prior
stages, including `sapi/embed/php_embed.c`'s own); the new Pico CMake
`microphp` target, added in Stage 016, did not carry this definition, since
it was assembled by pattern-matching include paths, not the full compile
definition set.

An implicit declaration means the compiler assumes an `int`-returning,
unprototyped function — a real type-safety hazard (matching this project's
own concern from `PORTING.md`: "no invented behavior"), not merely a
cosmetic warning.

## Chosen change

`platform/pico/CMakeLists.txt`: added a `target_compile_definitions(microphp
PRIVATE ...)` block with exactly two definitions, both identified by
directly comparing `main_php.c`'s compile command against
`sapi/embed/php_embed.c`'s real, captured compile command (not copied
wholesale — every other flag in that reference line is a warning or
optimization flag, e.g. `-Wall`, `-fno-common`, `-mcpu=...`, already
supplied correctly via CMake's own Pico SDK toolchain integration and
`MinSizeRel` build type):

- **`_GNU_SOURCE`**: resolves the `memrchr`/`mempcpy` implicit declarations
  directly (verified below).
- **`ZEND_ENABLE_STATIC_TSRMLS_CACHE=1`**: found by inspecting what this
  define actually controls before adding it (`Zend/zend.h:57`,
  `Zend/zend_API.h:260`) — it keys the `ZEND_TSRMG`/`ZEND_TSRMG_FAST`/
  `ZEND_TSRMLS_CACHE*` macro family, which expand differently in every
  translation unit depending on whether this is defined. Every object in
  `libphp.a` is compiled with it set; leaving `main_php.c` without it would
  make this one translation unit's inline expansions of those macros
  disagree with the rest of the library — the same class of hazard as the
  implicit declarations, just not one the compiler warns about.

`-DNDEBUG` (also present in the reference compile line) was deliberately
**not** added: it is already supplied automatically by CMake's
`MinSizeRel` build type (confirmed in the verbose compile command below:
`-DNDEBUG` appears before `-fno-math-errno`, sourced from
`CMAKE_C_FLAGS_MINSIZEREL`, not from anything this stage touched), and no
concrete implicit-declaration-style hazard was found tied to its absence —
adding it explicitly would have been copying a flag "without evidence",
which `reviews/019` explicitly prohibited.

No general warning suppression (`-Wno-implicit-function-declaration`) was
added, and `memrchr()`/`mempcpy()` were not manually declared — both
explicitly forbidden by the review.

## Verification

```sh
cmake -S platform/pico -B build/platform -G Ninja \
  -DPICO_BOARD=pico2_w -DPICO_PLATFORM=rp2350-arm-s -DCMAKE_BUILD_TYPE=MinSizeRel
rm -f build/platform/CMakeFiles/microphp.dir/main_php.c.o
ninja -C build/platform CMakeFiles/microphp.dir/main_php.c.o
```

Exit 0. The verbose compile command (`ninja -v`) confirms both new
definitions are present and target-scoped (they appear only in `microphp`'s
compile command, not `microphp_platform_probe`'s or
`microphp_allocator_probe`'s, since `target_compile_definitions` is
`PRIVATE` to `microphp`):

```
... -DZEND_ENABLE_STATIC_TSRMLS_CACHE=1 -D_GNU_SOURCE -I.../build/php-src ...
```

No implicit-declaration output of any kind appears — confirmed both via the
non-verbose build (silent success) and by inspecting the verbose compiler
invocation's output stream directly.

`microphp_allocator_probe` was rebuilt (`cmake --build build/platform
--target microphp_allocator_probe`) to confirm no regression from the
`microphp`-scoped change: identical size and `_sbrk` symbol resolution to
`reviews/018`.

## Disabled functionality / shim semantics

None. No php-src file was touched; no functionality was disabled. This is a
pure compile-environment correction for a Pico-side consumer of PHP's
public headers.

## Patch dependencies

None — no `patches/*.patch` file was added or needed; this is a CMake-side
change only.

## Before / after commands and exit codes

| Command | Before (Stage 018) | After (Stage 020) |
|---|---|---|
| `ninja -C build/platform CMakeFiles/microphp.dir/main_php.c.o` | exit 0, with implicit-declaration warnings for `memrchr`/`mempcpy` | exit 0, no warnings |
| `cmake --build build/platform --target microphp_allocator_probe` | exit 0, `text=31704 data=0 bss=2692`, `_sbrk` from `newlib_interface.c.o` | exit 0, identical — no regression |

`git -C php-src status --porcelain` is empty before and after.

## Scope limits observed

Per `reviews/019`'s explicit prohibitions: `ext/spl/spl_directory.c` and
every other php-src file were not modified; no `-Wno-implicit-function-
declaration` or similar blanket suppression was added; `memrchr()`/
`mempcpy()` were not manually declared; no filesystem/socket/mmap/fiber/
execution stub was added; no hardware was flashed. PHP library linking,
Pico firmware linking, and device execution remain unverified — this stage
did not attempt to link `libphp.a` or the `microphp` firmware target.

## Upgrade risk

Low. Both definitions were identified from `sapi/embed/php_embed.c`'s own
real compile command, the closest available reference translation unit; if
a future PHP version changes what `_GNU_SOURCE` or
`ZEND_ENABLE_STATIC_TSRMLS_CACHE` gate, that would surface the same way it
did here — as a new implicit-declaration warning or an observable macro-
expansion mismatch — rather than silently.

## Next stage

Per `reviews/019`'s "Direction after this correction": investigate
`ext/spl/spl_directory.c`'s `DT_DIR`/`DT_REG` dependency as its own,
separate cause. First determine whether SPL's directory classes can be
excluded from module registration and the build entirely — preferred,
since this functionality is unreachable without a filesystem (PLAN.md
Milestone 3) — before considering an explicit unsupported-behavior patch
for the exact `d_type`/`DT_DIR`/`DT_REG` code paths if the source proves
structurally required. Do not combine that work with this stage.
