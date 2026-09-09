# Stage 044 (reviews/043 next stage) — Pico platform POSIX compatibility layer

Date: 2026-09-09

Status: **the firmware links successfully for the first time in this
project's history.** `platform/pico/posix_shims.c` (new file, ~30
functions) resolves every one of the 30 undefined symbols left after
Stage 42, added explicitly to the `microphp` CMake target. Zero PHP
feature was touched and **zero `php-src` patch was needed** — every
remaining symbol was resolvable entirely from the platform layer.
`microphp.elf`, `microphp.uf2`, `microphp.bin`, and `microphp.hex` are
all produced by the official pipeline; `arm-none-eabi-nm -u` on the final
ELF reports no unresolved symbols at all. PHP initialization, source
execution, and device execution remain unverified — this stage's
boundary is ELF/UF2 creation only, per the review's explicit scope limit.

## Result

With all eighteen `php-src` patches applied (unchanged from Stage 42)
and `platform/pico/posix_shims.c` added to the `microphp` target:

- `scripts/build.sh php` exits 0 end-to-end for the first time, through
  both the `libphp.a` build and the Pico firmware link.
- `posix_shims.c` compiles with **zero warnings**.
- The firmware link succeeds with **no FLASH/RAM overflow diagnostic**
  (confirmed by an explicit grep of the full build log for
  "overflowed"/"does not fit"/"will not fit" — zero matches — matching
  the same method used in Stages 040/042).
- `arm-none-eabi-size build/platform/microphp.elf`: `text` 2,697,436,
  `data` 0 (folded into the flash-resident load image by this target's
  split VMA/LMA linker script — see below), `bss` 93,772.
- From the preserved linker map's exact section addresses: FLASH usage
  (through `.data`'s load address, i.e. every byte actually stored in
  flash) is **2,693,324 of 4,194,304 bytes (64.2% used, 1,500,980 bytes
  free)**. Main-bank RAM usage (through `.heap`'s end; the RP2350's
  per-core stack lives in a separate, dedicated scratch region outside
  the main 520 KB bank, standard Pico SDK behavior, not something this
  stage introduced or needed to change) is **104,852 of 524,288 bytes
  (20.0% used, 419,436 bytes free)**.
- `microphp.elf`, `microphp.uf2`, `microphp.bin`, and `microphp.hex` are
  all present in `build/platform/`.
- `arm-none-eabi-nm -u build/platform/microphp.elf` produces **no
  output** — zero unresolved symbols in the final image.
- `git -C php-src status --porcelain` (the real pinned submodule, not
  the disposable `build/php-src` extracted-and-patched tree) is empty —
  confirmed no `php-src` patch of any kind was needed this stage.
- No firmware was flashed to real hardware; no PHP execution was
  observed. That is explicitly the next stage's job.

## Starting point

`reviews/043-codex-review-external-process-exclusion.md` accepted the
Stage 42 external-process exclusion and directed implementing a small,
explicit Pico platform compatibility layer for the 30 remaining
undefined symbols, with the immediate goal of producing the first
firmware ELF and UF2 — while requiring that every operation either
provide meaningful bare-metal behavior or fail with an accurate return
value and `errno`, never a fabricated success.

## Investigation (per the review's required table)

For every one of the 30 symbols, the exact prototype (from this
toolchain's newlib headers, confirmed via direct inspection inside the
Docker builder image — not assumed), every real caller in the retained
build (confirmed via `grep` across `php-src`, not inferred from the
linker's truncated diagnostic), and the newlib/Pico-SDK interaction that
explains why each symbol is genuinely unresolved rather than a
`--gc-sections` artifact:

| Symbol | Prototype (newlib header) | Caller(s) in the retained build | Why undefined |
|---|---|---|---|
| `getuid`/`getgid` | `uid_t getuid(void)`/`gid_t getgid(void)` (`sys/unistd.h`) | `filestat.c: php_stat`; `pageinfo.c: php_statpage`; `php_glob.c: glob0` | No process-identity syscall exists on bare metal at all — not weakly stubbed anywhere. |
| `getppid` | `pid_t getppid(void)` (`sys/unistd.h`) | `ext/random/random.c: php_random_generate_fallback_seed_ex` (entropy input only) | Same — no process model. |
| `getgroups` | `int getgroups(int, gid_t[])` (`sys/unistd.h`) | `filestat.c: php_stat` | Same. |
| `gethostname` | `int gethostname(char *, size_t)` (`sys/unistd.h`) | `ext/random/random.c: php_random_generate_fallback_seed_ex` (entropy input, failure already tolerated by the caller) | No hostname source exists (no networking, no config). |
| `getpwuid`/`getpwnam` | `struct passwd *getpwuid(uid_t)`/`getpwnam(const char *)` (`pwd.h`) | `main/main.c: php_get_current_user` (`getpwuid`, non-ZTS path); `filestat.c: php_get_uid_by_name` (`getpwnam`, non-ZTS path) | No user database exists; ZTS is off on this target, so only the non-reentrant forms are reached from these two call sites. |
| `getgrnam` | `struct group *getgrnam(const char *)` (`grp.h`) | `filestat.c: php_get_gid_by_name` (non-ZTS path) | Same, no group database. |
| `getpwnam_r`/`getpwuid_r` | `int getpwnam_r(const char *, struct passwd *, char *, size_t, struct passwd **)` / `getpwuid_r(uid_t, ...)` (`pwd.h`) | `main/php_glob.c: glob0` — called **unconditionally**, not ZTS-gated (its own comment: "Should be sysconf(_SC_GETPW_R_SIZE_MAX), but then VLA", using a fixed `_PW_BUF_LEN 4096` buffer instead) | Same; the reentrant forms are needed regardless of ZTS because `php_glob.c` uses them directly. |
| `chdir` | `int chdir(const char *)` (`sys/unistd.h`) | `ext/standard/dir.c: zif_chdir` | No filesystem/CWD concept exists at the OS level. |
| `getcwd` | `char *getcwd(char *, size_t)` (`sys/unistd.h`) | `Zend/zend_virtual_cwd.c: virtual_cwd_main_cwd_init` (via the `VCWD_GETCWD`→`getcwd` macro) | Same. |
| `chmod` | `int chmod(const char *, mode_t)` (`sys/stat.h`) | `ext/standard/filestat.c: zif_chmod`; `ext/standard/basic_functions.c: zif_move_uploaded_file` | No filesystem exists to change permissions on. |
| `chown` | `int chown(const char *, uid_t, gid_t)` (`sys/unistd.h`) | `ext/standard/filestat.c: zif_chown`, `zif_chgrp` | Same. |
| `mkdir`/`rmdir` | `int mkdir(const char *, mode_t)`/`rmdir(const char *)` (`sys/stat.h`/`sys/unistd.h`) | `main/streams/plain_wrapper.c: php_plain_files_mkdir`, `php_plain_files_rmdir` | Same. |
| `lstat` | `int lstat(const char *, struct stat *)` (`sys/stat.h`) | `main/php_glob.c: glob0` | Same, no filesystem entries to stat. |
| `_stat` | not declared for external use — newlib's `sys/unistd.h` only prototypes it under `#ifdef _COMPILING_NEWLIB` | `Zend/zend_virtual_cwd.c: tsrm_realpath`, `tsrm_realpath_r` (via `stat()`→`_stat_r()`→`_stat()`, newlib's own 3-level reentrant chain; `lib_a-statr.o`'s `_stat_r` is defined in this toolchain's `libg.a`, confirmed via `arm-none-eabi-nm`, but the raw syscall-level `_stat` it calls is not — confirmed absent from every object in `libg.a` via a precise `nm`+`awk` sweep, not merely "not found by casual grep") | The lowest-level raw syscall hook newlib expects the platform to supply; genuinely absent from this toolchain, not a link-order issue. |
| `_link`/`_unlink` | Same `_COMPILING_NEWLIB`-only declarations | `Zend/zend_virtual_cwd.c` (via `link()`/`unlink()`'s reentrant chain, reached from the same realpath-resolution code path) | Same as `_stat`. |
| `php_sys_readlink` | Not a POSIX name — a `Zend/zend_virtual_cwd.h` macro: `#ifdef HAVE_SYMLINK / #define php_sys_readlink(l,t,n) readlink(l,t,n)`, else undefined entirely | `Zend/zend_virtual_cwd.c`'s realpath resolution, called **unconditionally** on the `S_ISLNK(st.st_mode)` runtime branch — the file's two OTHER call sites (`ext/standard/link.c`, guarded by `#if HAVE_SYMLINK \|\| PHP_WIN32` and excluded entirely from this build's `readlink()`/`symlink()`/`link()` PHP functions; `main/fopen_wrappers.c`, guarded by the same `#if`) are correctly compiled out | `HAVE_SYMLINK` is unset on this target, so the macro is never defined; the call site compiles as an implicit call to a literal function named `php_sys_readlink`, which the linker then genuinely cannot find anywhere — confirmed by reading every one of the three call sites, not assumed from the review's own hint. |
| `VCWD_UTIME` | Not a POSIX name — a `Zend/zend_virtual_cwd.h` macro: `#ifdef HAVE_UTIME / #define VCWD_UTIME(p,t) utime(p,t)`, else undefined entirely | `main/streams/plain_wrapper.c: php_plain_files_metadata` (the `PHP_STREAM_META_TOUCH` case) | Same mechanism as `php_sys_readlink`: `HAVE_UTIME` is unset (this target's newlib has no `utime()` at all — confirmed via its dummy `sys/utime.h`, which supplies only `struct utimbuf`, no prototype), so the call site compiles as a literal call to a function named `VCWD_UTIME`. |
| `dup` | `int dup(int)` (`sys/unistd.h`) | `ext/standard/php_fopen_wrapper.c: php_stream_url_wrap_php` (the `php://fd`/`php://stdin`/`php://stdout`/`php://stderr` wrapper) | No fd-duplication syscall exists. |
| `fsync` | `int fsync(int)` (`sys/unistd.h`) | `main/streams/plain_wrapper.c: php_stdiop_sync` | No writable backing store to flush. |
| `ftruncate` | `int ftruncate(int, off_t)` (`sys/unistd.h`) | `main/streams/plain_wrapper.c: php_plain_files_rename`'s caller path / metadata operations | Same. |
| `getdtablesize` | `int getdtablesize(void)` (`sys/unistd.h`) | `ext/standard/php_fopen_wrapper.c: php_stream_url_wrap_php` (bounds-check before `dup()`) | Not a syscall at all on this target — no descriptor table exists to size. |
| `select` | `int select(int, fd_set *, fd_set *, fd_set *, struct timeval *)` (`sys/select.h`) | `ext/standard/streamsfuncs.c: zif_stream_select` | No I/O multiplexer exists (no networking, no real async I/O model). |
| `sleep` | `unsigned sleep(unsigned int)` (`sys/unistd.h`) | `ext/standard/basic_functions.c: zif_sleep` | No OS scheduler to block a "process" in; **this is the one symbol with a real, meaningful bare-metal implementation available** — the Pico SDK's hardware timer. |
| `sysconf` | `long sysconf(int)` (`sys/unistd.h`) | `ext/standard/exec.c: zm_startup_exec` (`PHP_MINIT_FUNCTION(exec)`'s `cmd_max_len` computation) only — confirmed via `grep -rn sysconf` across the whole tree that every other call site (`Zend/zend_alloc.c`, `Zend/zend_call_stack.c`, `Zend/zend.c`'s `_SC_PAGESIZE` queries; `main/main.c`, `main/fopen_wrappers.c`, `ext/standard/filestat.c`'s `_SC_GETPW_R_SIZE_MAX`/`_SC_GETGR_R_SIZE_MAX` queries) is compiled out on this non-ZTS target (the `Zend/*` sites are behind this target's no-mmap system-allocator selection from `patches/015`; the `main/`/`ext/standard/` sites are behind `#if defined(ZTS) && ...`) | No `sysconf()` implementation of any kind exists. |
| `umask` | `mode_t umask(mode_t)` (`sys/stat.h`) | `ext/standard/file.c: zif_umask`; `ext/standard/basic_functions.c: zif_move_uploaded_file` | No process-wide permission mask exists at the OS level. |

## Root cause (shared across all 30)

A bare-metal RP2350 has no filesystem, no multi-user/multi-process
identity, no I/O multiplexer, and no OS-scheduled sleep — none of these
symbols name a real operating-system service here. Two of them
(`php_sys_readlink`, `VCWD_UTIME`) are not even real POSIX names: they
are PHP's own `zend_virtual_cwd.h` macros, whose real-function
expansions are gated behind `HAVE_SYMLINK`/`HAVE_UTIME`, both unset on
this target — so the unexpanded macro names themselves became the
undefined symbols the linker reports, a distinct and non-obvious failure
mode from the other 28 (found only by reading the header's `#ifdef`
structure directly, per the review's own explicit hint to do so). The
Pico SDK's own `pico_clib_interface/newlib_interface.c` was checked
(`grep`) and confirmed to weakly provide only `_read`/`_write`/`_open`/
`_close`/`_fstat`/`_isatty`/`_getentropy` — none of these 30 — so there
was no risk of a duplicate-definition conflict.

## Chosen change

One new file, `platform/pico/posix_shims.c` (added explicitly to the
`microphp` CMake target in `platform/pico/CMakeLists.txt`, per the
review's explicit instruction not to scatter Pico behavior through PHP
source), implementing all 30 functions:

- **Virtual single-user process identity** (`getuid`/`getgid`/`getppid`/
  `getgroups`/`gethostname`/`getpwuid`/`getpwnam`/`getgrnam`/
  `getpwnam_r`/`getpwuid_r`): a single fixed identity, UID/GID 0
  ("root"), hostname `"microphp"`. UID/GID 0 is not a fabricated
  elevation — a bare-metal execution context genuinely has unmediated
  access to the whole machine, so "root" is the accurate description of
  its real privilege level, not an invented one. All eight functions
  agree with each other (same UID, same GID, same username/group name),
  per the review's explicit consistency requirement. The two reentrant
  forms copy every string into the caller-supplied buffer (never a
  pointer into static storage) and return `ERANGE` if the buffer is too
  small, matching POSIX's reentrant-lookup contract exactly.
- **Root-only virtual current working directory** (`chdir`/`getcwd`):
  `getcwd()` always reports `"/"`; `chdir()` accepts only `"/"` and
  rejects every other path with `ENOENT` — exactly what reviews/043 item
  5 explicitly pre-approved.
- **Filesystem operations** (`chmod`/`chown`/`mkdir`/`rmdir`/`lstat`/
  `_stat`/`_link`/`_unlink`/`php_sys_readlink`/`VCWD_UTIME`): every one
  fails with `ENOENT` — there is no mounted filesystem of any kind on
  this target (a separate, future milestone), so no path (other than the
  virtual `"/"` above) has ever existed. This is a deliberate, documented
  inconsistency between this group and the CWD group above:
  `chdir("/")`/`getcwd()` succeed but `stat("/")`/`lstat("/")` still fail
  — recorded explicitly rather than papered over, since building a real
  (even virtual) inode for `"/"` was judged out of this stage's scope
  (item 13: "do not... introduce a filesystem").
- **File-descriptor operations with no real target** (`dup`/`fsync`/
  `ftruncate`): a negative fd fails with `EBADF` (an actually-invalid
  descriptor); any other fd fails with `ENOSYS` ("not implemented on
  this target") — this target's only real descriptors are USB CDC stdio
  (0/1/2), and there is no filesystem-backed descriptor to duplicate,
  flush, or resize.
- **`getdtablesize`**: returns a fixed, documented constant (20) — this
  call can never fail on a real POSIX system, and its only caller uses
  it purely as a validation bound before a `dup()` call that will fail
  anyway.
- **`select`**: always fails with `ENOSYS` — no I/O multiplexer exists
  (no networking, no async I/O model on this target at all).
- **`sleep`**: the one function with a real, meaningful bare-metal
  implementation — calls the Pico SDK's `sleep_ms()` (a real hardware
  timer wait, not a syscall stub), looped in 1000-second chunks to keep
  every individual call within `uint32_t` range. Always returns 0 (the
  full duration always elapses; there is no signal-delivery mechanism to
  interrupt it early, so the "interrupted, N seconds remaining" case
  specified by POSIX can never arise here).
- **`sysconf`**: implements only `_SC_ARG_MAX` (the one query actually
  reached, per the investigation table above), returning `4096` — the
  same conservative constant `ext/standard/exec.c`'s own existing
  fallback path already uses when `sysconf()` itself is unavailable or
  fails, so `escapeshellcmd()`/`escapeshellarg()`'s shared length bound
  (`cmd_max_len`, preserved untouched since Stage 42) is honored exactly
  as before. Every other query fails with `EINVAL` rather than guessing
  a value nothing in this build actually needs.
- **`umask`**: a real, stateful (but allocation-free, single static
  variable) implementation — POSIX `umask()` can never fail, so this is
  the second function (after `sleep()`) with genuinely correct behavior
  rather than an honest failure; initialized to the traditional Unix
  default `0022`.

No process syscall stub (`fork`/`exec*`/`waitpid`/`pipe`) was
reintroduced — those remain absent per Stage 42. No external memory, no
on-flash filesystem, no networking, and no threading were introduced.
The implementation is entirely allocation-free (no `malloc`/`emalloc`
anywhere in `posix_shims.c`; the two reentrant lookup functions write
only into the caller's own stack/heap-independent buffer).

## Patch dependencies

None — this stage required **zero `php-src` patches**. It is purely
additive at the platform layer (`platform/pico/posix_shims.c`,
`platform/pico/CMakeLists.txt`), independent of every prior patch.

## Before / after evidence

### Build/link outcome

| | Before (Stage 42) | After (this stage) |
|---|---|---|
| `libphp.a` | builds successfully | builds successfully (byte-identical, no `php-src` change) |
| Pico firmware link | fails (30 undefined symbols) | **succeeds** |
| `microphp.elf`/`.uf2`/`.bin`/`.hex` | not produced | **all four produced** |
| `arm-none-eabi-nm -u` on final ELF | N/A (no ELF) | **empty — zero unresolved symbols** |

### FLASH / RAM headroom (from `microphp.elf.map`)

| Region | Capacity | Used | Free | % used |
|---|---|---|---|---|
| FLASH | 4,194,304 bytes | 2,693,324 bytes (through `.data`'s load address — every byte actually stored in flash) | 1,500,980 bytes | 64.2% |
| RAM (main 520 KB bank) | 524,288 bytes | 104,852 bytes (through `.heap`'s end) | 419,436 bytes | 20.0% |

The RP2350's per-core stack (`.stack_dummy`, 2,048 bytes) is placed by
the Pico SDK's own default linker script in a separate, dedicated
scratch-RAM region outside the main 520 KB bank (address `0x20081000`,
just past the main bank's `0x20080000` end) — standard, unmodified Pico
SDK behavior, not something this stage introduced, changed, or needed to
account against the main-bank budget above.

## Disabled / limited functionality

Every function in `posix_shims.c` that returns a failure does so
honestly and permanently on this target: no filesystem mutation or
metadata query (`chmod`/`chown`/`mkdir`/`rmdir`/`stat`/`lstat`/
`readlink`/`utime`/`link`/`unlink`) ever succeeds; `dup()`/`fsync()`/
`ftruncate()` on any non-negative fd always fail with `ENOSYS`;
`select()` always fails with `ENOSYS`. `chdir()` succeeds only for
`"/"`; `getcwd()` always returns `"/"`. `getuid()`/`getgid()`/
`getppid()`/`getgroups()`/`gethostname()`/`getpwuid()`/`getpwnam()`/
`getgrnam()`/`getpwnam_r()`/`getpwuid_r()` describe one fixed virtual
identity (UID/GID 0, "root", hostname "microphp") that cannot be
changed. `sleep()` and `umask()` behave exactly as a real POSIX system's
would.

## Scope limits observed

Per `reviews/043`'s explicit prohibitions: no PHP feature set change, no
LTO, no filesystem (real or virtual-beyond-`"/"`), no networking, no
threading, no process support, and no fabricated success anywhere. No
host-buildable or target probe was added beyond the real firmware link
itself — the review's item 12 permits one only if it would "meaningfully
verify buffer/error semantics," and the reentrant `getpwnam_r`/
`getpwuid_r` bounded-buffer logic was judged simple and directly
reviewable in source instead (a small, pure string-copy routine with an
explicit length check), not warranting a separate probe binary. This
stage does not claim PHP initialization, source execution, or device
execution succeed — only that the firmware links and its final image
resolves every symbol, exactly the review's stated acceptance boundary.

## Upgrade risk

Low. Every function is a small, self-contained, allocation-free
definition with an ABI matching the exact prototype this toolchain's own
newlib headers declare (confirmed by inspecting `sys/unistd.h`,
`sys/stat.h`, `sys/select.h`, `pwd.h`, and `grp.h` directly inside the
Docker builder image before writing any code, not assumed from memory).
`_link`/`_stat`/`_unlink`/`php_sys_readlink`/`VCWD_UTIME` have no header
declaring them for external use, so `posix_shims.c` declares its own
prototypes at the top of the file immediately before their definitions —
a future newlib upgrade changing the internal syscall-hook convention
for `_link`/`_stat`/`_unlink` (unlikely; this convention is decades-old
and stable across newlib versions) would surface immediately as a
redeclaration/type-mismatch compile error, not a silent ABI break. A
future PHP version changing `HAVE_SYMLINK`/`HAVE_UTIME` handling in
`Zend/zend_virtual_cwd.h`, or removing/renaming the `php_sys_readlink`/
`VCWD_UTIME` macros entirely, would surface as an unused-function warning
(harmless, `--gc-sections` discards it) or, if the macro's real
expansion becomes reachable another way, a duplicate-definition link
error against this file's same-named function — visible immediately, not
silent.

## Next stage

Per `reviews/043`'s own closing note: "the following stage will move
from build feasibility to runtime validation: inspect startup hazards,
flash the Pico 2 W, and prove a minimal `zend_eval_string()` program
through USB serial output." This stage's known, deliberately deferred
gap — `stat("/")`/`lstat("/")` failing despite `chdir("/")`/`getcwd()`
succeeding — is exactly the kind of startup hazard that stage should
inspect first, since PHP's own startup path may call `stat()` on paths
this shim cannot yet honor.
