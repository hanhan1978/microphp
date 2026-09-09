# Stage 038 (reviews/037 next stage) — Link reachability and size baseline

Date: 2026-09-09

Status: ready for user/reviewer inspection. This stage is build
configuration and measurement only — no POSIX shims were implemented and
no PHP functionality was disabled. The Pico firmware link is still
expected to fail and does fail, but on a substantially smaller, more
honest reachable surface than before. No firmware ELF/UF2 was produced.

## Result

Two direct edits to this repository (no `php-src` patch was needed for
this stage):

- `scripts/build.sh`: `prepare-php`'s exported `CFLAGS` now include `-Os
  -ffunction-sections -fdata-sections` in addition to the existing ISA
  flags.
- `platform/pico/CMakeLists.txt`: the `microphp` target's
  `target_link_options()` now explicitly adds `"LINKER:--gc-sections"`
  alongside the existing `-Map=microphp.map` option.

With all sixteen existing patches applied and the official pipeline rerun
from a clean `apply-patches.sh` through `scripts/build.sh php`:

- All sixteen patches still apply cleanly.
- `build/php-src/.libs/libphp.a` still builds, with no Fiber objects or
  Fiber symbols (`Zend/zend_fibers.lo` and the Fiber assembly objects
  remain absent from the generated Makefile; confirmed again via
  `arm-none-eabi-nm -u`).
- `libphp.a` is now **9,699,540 bytes** (`-Os` alone shrinks the archive;
  the previous, `-O0`-built archive was measured at 12,258,432 bytes in
  `reviews/037`'s independent verification).
- The firmware link (`microphp` CMake target) still fails, but the
  **FLASH overflow dropped from 4,590,168 bytes to 209,984 bytes** (a
  ~95.4% reduction) and the **RAM overflow dropped from 360,072 bytes to
  305,604 bytes** (~15% reduction) — see "Before / after evidence" below
  for the full linker output and analysis.
- No firmware ELF/UF2 was produced (the link still fails); the linker map
  (`build/platform/microphp.elf.map`) was preserved despite the failure.

## Starting point

`reviews/037-codex-review-fiber-exclusion.md` accepted the Stage 036
Fiber exclusion — a milestone stage where `libphp.a` first linked
successfully — and directed this stage: before adding any POSIX shims or
removing more PHP functionality, establish a link-reachability and size
baseline. The archive was compiled without per-function/per-data
sections, so `--gc-sections` (already applied by Pico SDK default, see
below) could not discard unreachable code at fine granularity; the
directive was to add `-Os -ffunction-sections -fdata-sections` to PHP's
own compile flags and an explicit `-Wl,--gc-sections` on the firmware
target, then measure — without touching POSIX functionality or PHP
feature scope in this same commit.

## Investigation before patching

Confirmed the exact state of the build before changing anything:

- `build/php-src/Makefile`'s `CFLAGS_CLEAN` had **no `-O` level flag at
  all** — every PHP object compiled so far in this entire project was
  built at the compiler's implicit `-O0`, not merely "unoptimized for
  size" but fully unoptimized. Confirmed by grepping the generated
  `Makefile` directly, not by inspecting `configure.ac` source (autoconf
  respects a user-set `CFLAGS` environment variable and does not silently
  inject its own `-O2` default on top of it, so whatever
  `scripts/build.sh` exported is exactly what ended up in
  `CFLAGS_CLEAN`).
- `-Wl,--gc-sections` was **already present** in the `microphp` link
  command before this stage's change — confirmed by grepping the Stage
  036 build log's own link invocation. This comes from the Pico SDK's own
  `pico_standard_link` CMake module, not from
  `platform/pico/CMakeLists.txt` (which had no explicit linker-option
  reference to it at all). Since it was already active but doing very
  little (no section splitting on the PHP side to exploit), this
  confirmed the review's diagnosis precisely: the linker already *tries*
  to garbage-collect, it simply had nothing fine-grained to collect from
  `libphp.a`.
- Confirmed neither `-ffunction-sections` nor `-fdata-sections` appeared
  anywhere in the full Stage 036 build log — not from PHP's own build,
  and not from the Pico SDK/CMake side either.

## Chosen change

Exactly the two edits `reviews/037` specified, nothing else:

1. **`scripts/build.sh`**: added `-Os -ffunction-sections
   -fdata-sections` to the `CFLAGS` exported before `build/php-src`'s own
   `./configure` and `make` run. Left `CC`/`CXX`/`LDFLAGS`/the ISA flags
   and `--specs=nosys.specs` untouched.
2. **`platform/pico/CMakeLists.txt`**: added an explicit
   `"LINKER:--gc-sections"` argument to the existing `target_link_options
   (microphp PRIVATE ...)` call, using the same `"LINKER:..."` form
   already used for `-Map=microphp.map` in the same line — matching the
   review's explicit instruction to use "the proper CMake linker-option
   form already used by the project" rather than a raw
   `-Wl,--gc-sections` string or a different CMake mechanism.

LTO was explicitly not touched, per the review's instruction to defer it.
`microphp_allocator_probe` and `microphp_platform_probe` (the two
PHP-independent probes) were not modified and were not rebuilt as part of
this stage's verification (they have no PHP dependency and this stage is
about the PHP-linked `microphp` target specifically).

## Disabled functionality / shim semantics

None. No PHP feature, extension, or function was disabled or removed. No
POSIX function was stubbed or shimmed. This stage changes only how
existing code is compiled and linked (optimization level, section
granularity, and dead-section elimination), not what code exists.

## Patch dependencies

None (`php-src` patches unchanged — this stage touches only
`scripts/build.sh` and `platform/pico/CMakeLists.txt`, both outside the
`php-src` submodule).

## Before / after evidence

### `libphp.a` size

| | Before (Stage 036 / `reviews/037`'s measurement) | After (this stage) |
|---|---|---|
| Size | 12,258,432 bytes | **9,699,540 bytes** |

### FLASH / RAM overflow at the firmware link

| | Before | After |
|---|---|---|
| `FLASH` overflow | 4,590,168 bytes | **209,984 bytes** (−95.4%) |
| `RAM` overflow | 360,072 bytes | **305,604 bytes** (−15.1%) |
| `.heap` placement | outside `RAM` region | still outside `RAM` region |
| `.stack_dummy`/`.data` overlap | present | still present |

Full linker diagnostic from this stage's run:

```
ld: microphp.elf section `.data' will not fit in region `RAM'
ld: microphp.elf section `.data' will not fit in region `FLASH'
ld: address 0x200ca9c4 of microphp.elf section `.heap' is not within region `RAM'
ld: section .stack_dummy VMA [20081000,200817ff] overlaps section .data VMA [20000110,200b33c7]
ld: region `FLASH' overflowed by 209984 bytes
ld: region `RAM' overflowed by 305604 bytes
```

(followed by the same class of undefined-symbol errors listed below).
Confirmed `-Wl,--gc-sections` is present in the actual link command line
issued by ninja, and `CFLAGS_CLEAN` in the freshly-regenerated
`build/php-src/Makefile` contains `-Os -ffunction-sections
-fdata-sections` immediately after the ISA flags.

### Current top-level section totals (this stage, from `microphp.elf.map`)

| Section | Size (bytes) | Notes |
|---|---|---|
| `.text` | 1,633,276 | code |
| `.rodata` | 2,036,556 | read-only data (largely lookup tables — see below) |
| `.data` | 733,368 | initialized RAM data (has a FLASH load copy too) |
| `.bss` | 93,692 | zero-initialized RAM data |
| `.heap` | 2,048 | minimum heap reservation |

`.text + .rodata + .data` together account for essentially all of the
reported `FLASH` overflow; `.data + .bss` (plus stack/heap reservation)
account for the `RAM` overflow.

### Largest retained objects (aggregated section sizes from
`microphp.elf.map`, top 15 of everything still linked in)

| Bytes | Object (inside `libphp.a` unless noted) |
|---|---|
| 754,208 | `unicode.o` (`ext/lexbor` — HTML/CSS/DOM Unicode tables) |
| 723,758 | `multi.o` (`ext/lexbor` — character-encoding conversion tables) |
| 367,322 | `parse_tz.o` (`ext/date` — timezone database parser) |
| 262,898 | `zend_execute.o` (core VM executor — expected, load-bearing) |
| 175,849 | `html.o` (`ext/standard` — HTML entity tables) |
| 162,192 | `single.o` (`ext/lexbor` — single-byte encoding tables) |
| 115,471 | `pcre2_ucd.o` (PCRE2 — Unicode character database) |
| 112,503 | `parse_date.o` (`ext/date` — date string parser) |
| 77,020 | `php_reflection.o` (`ext/reflection`) |
| 73,584 | `zend_language_parser.o` (core — expected, load-bearing) |
| 73,155 | `crypt_freesec.o` (`ext/standard` — password hashing) |
| 68,316 | `zend_compile.o` (core compiler — expected, load-bearing) |
| 60,441 | `php_date.o` (`ext/date`) |
| 58,496 | `basic_functions.o` (`ext/standard`) |
| 50,293 | `pcre2_match.o` (PCRE2 matching engine) |

`ext/lexbor` alone (an HTML5/CSS/DOM parsing engine) accounts for roughly
1.64 MB of the still-linked `.text`/`.rodata` across just its three
largest objects — by far the single largest concentration of retained,
possibly-unreachable code, and the most concrete lead for the next design
stage's feature-exclusion decisions. `ext/date`'s timezone/date parsing
(`parse_tz.o` + `parse_date.o` + `php_date.o` ≈ 540 KB) is the second
largest concentration. This is reported as evidence only — no exclusion
decision was made in this stage.

### Unique unresolved-symbol list after garbage collection

Before this stage (41 unique symbols, from `reviews/036`'s record):

```
_execve _fork _link _stat _unlink _wait chdir chmod chown creat dup dup2
execl execle execvp fsync ftruncate getcwd getdtablesize getgid getgrnam
getgroups gethostname getppid getpwnam getpwnam_r getpwuid getpwuid_r
getuid lstat mkdir pclose php_sys_readlink pipe popen rmdir select sleep
sysconf umask VCWD_UTIME waitpid
```

After this stage (40 unique symbols — **exactly one disappeared,
`creat`**; nothing new appeared):

```
_execve _fork _link _stat _unlink _wait chdir chmod chown dup dup2 execl
execle execvp fsync ftruncate getcwd getdtablesize getgid getgrnam
getgroups gethostname getppid getpwnam getpwnam_r getpwuid getpwuid_r
getuid lstat mkdir pclose php_sys_readlink pipe popen rmdir select sleep
sysconf umask VCWD_UTIME waitpid
```

`creat()`'s only caller in the reachable graph from `main_php.c` →
`php_embed_init()` → `zend_eval_string()` was apparently only reachable
through code that section-level garbage collection could now prove
unreachable and drop before the `creat` reference itself was ever
emitted. The other 40 symbols remain undefined because the functions that
reference them (`ext/standard/proc_open.c`'s process spawning,
`main/main.c`'s `getcwd`/`chdir`/`getpwuid`/`sysconf`, `ext/standard
/php_glob.c`'s `lstat`/`getpwnam*`/`getuid`, etc.) are still reachable
from the required execution route — they are genuinely needed by code
this target still compiles in, not dead code that `--gc-sections` failed
to catch.

### Required execution route reachability

Confirmed `main_php.c` → `php_embed_init()` → `zend_eval_string()` remains
present and linked: `main_php.c.o` compiles and is included in the exact
same link command as before (unchanged source), and none of the
region-overflow or undefined-symbol errors originate from that call
chain itself — every remaining undefined symbol traces to `ext/standard`,
`main/main.c`, or `main/network.c` support code pulled in by PHP's own
minit/startup path, not from the embed entry point.

## Remaining failure

Firmware link still fails, as expected and explicitly permitted by
`reviews/037`. Two independent causes, both already present before this
stage and both reduced but not eliminated by it:

1. **Size**: `FLASH` overflowed by 209,984 bytes, `RAM` by 305,604 bytes.
   Section garbage collection alone was not enough to fit the current
   feature set into Pico 2 W's budget; further reduction will need actual
   feature/extension exclusion decisions (informed by the "largest
   retained objects" evidence above) in a later, separate stage.
2. **Missing POSIX symbols**: the same 40-symbol class (minus `creat`)
   documented in `reviews/036`, confirmed still genuinely reachable from
   required code, not a `--gc-sections` failure.

No firmware ELF/UF2 was produced. `build/platform/microphp.elf.map` was
preserved and is available for further analysis.

## Scope limits observed

Per `reviews/037`'s explicit prohibitions: no POSIX shim (`fork`, `exec`,
`pipe`, users/groups, filesystem, or otherwise) was implemented; no PHP
extension or function was disabled; LTO was not enabled or evaluated;
`CMAKE_BUILD_TYPE=MinSizeRel` and all other existing build configuration
were left unchanged beyond the two additions specified.

## Upgrade risk

Very low. `-Os -ffunction-sections -fdata-sections` and
`-Wl,--gc-sections` are standard, widely-used embedded-toolchain flags
with no interaction with PHP's own feature set or portability layer —
they change code generation and linking granularity only, not semantics.
No new capability macro, patch, or php-src change was introduced.

## Next stage

Two independent tracks are now ready for a design decision, both
grounded in this stage's measurements rather than speculation:

1. **Feature/extension trimming for size**: `ext/lexbor` (~1.64 MB
   across its three largest objects) and `ext/date`'s timezone/parsing
   machinery (~540 KB) are the largest concentrations of retained code;
   excluding or trimming either would directly address the remaining
   ~210 KB `FLASH` overflow with room to spare.
2. **POSIX shim design for the remaining 40 undefined symbols**: now
   confirmed to be genuinely reachable (not `--gc-sections` artifacts),
   these need an explicit per-function decision (real implementation,
   honest-failure stub, or exclude the calling feature entirely) in a
   dedicated stage — not addressed here per this stage's scope limit.
