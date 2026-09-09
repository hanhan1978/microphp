# Stage 042 (reviews/041 next stage) — Exclude the external process/command-execution feature family

Date: 2026-09-09

Status: exec()/system()/passthru()/shell_exec()/proc_nice(), proc_open()
and its three companions, popen()/pclose(), and mail() are excluded from
the build behind a new default-enabled `--disable-external-process`
configure switch. The firmware image continues to fit within Pico 2 W's
FLASH and RAM (no overflow diagnostic, and `libphp.a` shrank slightly).
The unique unresolved-symbol list fell from 41 to 30 — all 11 removed
symbols are process-spawning primitives (`_execve`, `_fork`, `_wait`,
`waitpid`, `pipe`, `dup2`, `execl`, `execle`, `execvp`, `popen`,
`pclose`); nothing new appeared. The firmware link still fails on the
remaining 30 filesystem/user-info/misc POSIX symbols (expected, this
stage's explicit scope limit); no ELF/UF2 was produced.

## Result

Added `patches/018-exclude-external-process.patch` (six files) and
updated `scripts/build.sh` to pass `--disable-external-process`. With all
eighteen patches applied and the official pipeline rerun from a clean
`apply-patches.sh` through `scripts/build.sh php`:

- All eighteen patches apply cleanly.
- `HAVE_LEXBOR`/`ZEND_FIBER_SUPPORT` (prior stages' switches) are
  unaffected; `PHP_EXTERNAL_PROCESS_SUPPORT` and `PHP_CAN_SUPPORT_PROC_OPEN`
  are both confirmed absent from `main/php_config.h`.
- `ext/standard/exec.c`, `mail.c`, `file.c`, and
  `main/streams/plain_wrapper.c` all compile with zero *new* warnings.
  (Three pre-existing, unrelated warnings remain, confirmed present in
  the saved Stage 040 build log before this patch: a `%d`/`uint32_t`
  format mismatch on `mail.c`'s `mail.log` line, `flock_compat.h`'s
  `LOCK_SH`/`LOCK_EX`/`LOCK_NB`/`LOCK_UN` macro redefinitions against
  newlib's own `fcntl.h`, and `plain_wrapper.c`'s implicit declaration of
  `VCWD_UTIME`. None are touched by or related to this stage.)
- `build/php-src/.libs/libphp.a` is now **6,561,280 bytes** (down from
  6,585,700 bytes after Stage 40's lexbor exclusion — a further 24,420
  byte reduction).
- The firmware link reports **no FLASH or RAM overflow diagnostic at
  all** (searched explicitly for "overflowed"/"does not fit"/"will not
  fit" in the full build log — zero matches), confirming the image
  continues to fit.
- The firmware link still fails, expected, on a **smaller** set of
  already-known POSIX symbols (30, down from 41 — see below).
- No firmware ELF/UF2 was produced. The linker map was preserved.
- `git -C build/php-src status --porcelain` was empty (submodule clean)
  at every checkpoint.

## Starting point

`reviews/041-codex-review-lexbor-exclusion.md` accepted the Stage 040
lexbor/WHATWG exclusion (the first time the image fit in FLASH/RAM) and
directed removing the external process and command-execution feature
family as an explicit MicroPHP build choice, ahead of any platform-layer
design: a bare-metal Pico has no operating-system process model, shell,
child process, pipes, or sendmail process, and these APIs should be
absent rather than linked to pretend-success stubs.

## Investigation before patching

Per the review's explicit instruction to trace every build, registration,
startup/shutdown, header, generated-arginfo, and cross-file reference
before editing:

- **`exec()`, `system()`, `passthru()`, `shell_exec()`, `proc_nice()`
  (`ext/standard/exec.c`)** — a mixed file. It also implements
  `escapeshellcmd()`/`escapeshellarg()`
  (`php_escape_shell_cmd()`/`php_escape_shell_arg()`), which only escape
  strings for later use and never spawn anything, and
  `PHP_MINIT_FUNCTION(exec)`, which computes a shared `cmd_max_len`
  safety bound (`sysconf(_SC_ARG_MAX)`, with a portable `4096` fallback)
  that BOTH the process functions and the two kept escape functions read
  (confirmed via `grep -n cmd_max_len`: it appears in
  `php_escape_shell_cmd()`/`php_escape_shell_arg()`'s length checks, not
  only in the process functions). Confirmed via the Docker toolchain's
  `arm-none-eabi-nm -u exec.o` that this target's newlib headers DO
  define `_SC_ARG_MAX` (the `sysconf()` branch genuinely compiles here,
  not just the portable fallback). Since removing `PHP_MINIT_FUNCTION(exec)`'s
  `sysconf()` call would also affect the retained escape functions'
  length checking, and the review's own item 5 asks the identical
  question about `dup`/`getdtablesize` ("do not remove... unless proven
  to be part of the process-only surface; record it... if it remains"),
  the same principle is applied here: `sysconf`/`cmd_max_len` is left
  completely untouched and recorded, not silently removed. Only the
  process-spawning functions themselves, and their two only-used-there
  static helpers (`strip_trailing_whitespace()`, `handle_line()`), are
  guarded.
- **`proc_open()`, `proc_close()`, `proc_get_status()`,
  `proc_terminate()` (`ext/standard/proc_open.c`)** — reading the whole
  file (1573 lines) found its own upstream guard structure already does
  almost all of the work: everything past the file's top-of-file
  includes/typedefs (from line 54 onward, essentially the entire file)
  is wrapped in `#ifdef PHP_CAN_SUPPORT_PROC_OPEN`, with an inline
  comment inviting exactly this kind of change: "This symbol is defined
  in ext/standard/config.m4... Other platforms may modify that configure
  check and add suitable #ifdefs around the alternate code." Grepping
  `ext/standard/basic_functions.c` and the generated
  `ext/standard/basic_functions_arginfo.h` confirmed the MINIT call
  (`BASIC_MINIT_SUBMODULE(proc_open)`) and all four `proc_*()`
  arginfo/FE-table entries are ALSO already guarded by the same macro
  upstream. This means making `PHP_CAN_SUPPORT_PROC_OPEN` itself
  conditional on the new switch — rather than solely on the pre-existing
  `AC_CHECK_FUNCS([fork CreateProcess])` probe — disables the whole
  feature with **no changes needed to `proc_open.c`, `basic_functions.c`,
  or `exec.h` at all**. This also fixes a latent bug found during this
  investigation: this target's configure currently defines
  `PHP_CAN_SUPPORT_PROC_OPEN` unconditionally, a false-positive "yes"
  from `AC_CHECK_FUNCS`'s trivial link-test succeeding even though the
  real firmware link's `fork`/`execve`/`wait`/`waitpid` never resolve
  (confirmed: `main/php_config.h` had `#define PHP_CAN_SUPPORT_PROC_OPEN 1`
  and `#define HAVE_FORK 1` before this patch) — exactly the
  "linked to pretend-success" situation this stage is meant to remove.
- **`popen()`, `pclose()` (`ext/standard/file.c`)** — two standalone
  `PHP_FUNCTION`s, guarded entirely. Their `FG(pclose_wait)`/
  `FG(pclose_ret)` globals-struct fields are declared unconditionally in
  `ext/standard/file.h` and also read/written by
  `main/streams/streams.c`'s generic stream resource destructor — no
  guard needed there (struct field declarations and int reads/writes
  never trigger unused-symbol diagnostics, and the destructor's use is
  unconditional/harmless regardless of this switch).
- **`mail()`, `php_mail()` (`ext/standard/mail.c`)** — `mail()`'s only
  implementation on this platform family is `php_mail()`, which delivers
  by spawning a sendmail child process via `popen()`. With no alternative
  (no networking either), `mail()` could never succeed on this target
  regardless of the switch, so `PHP_FUNCTION(mail)` is excluded entirely
  rather than kept as an always-false stub. `php_mail()` itself (the
  shared C helper) remains available and compiled, since
  `ext/standard/basic_functions.c`'s `error_log()` message type 1 calls
  it directly, independent of the `mail()` PHP function (confirmed via
  `grep -rn php_mail\(` finding exactly two callers: `PHP_FUNCTION(mail)`
  itself, guarded away, and `_php_error_log_ex()`'s `case 1`, kept).
  `php_mail()`'s body still performs the existing `mail.log` audit and
  the `EG(exception)` check unconditionally, then, when disabled, returns
  `false` immediately afterward instead of building headers/body for a
  send that can never happen — the same "no `sendmail_path` configured"
  honest-false outcome the file already used for that case upstream on
  non-Windows, just reached unconditionally here. `ext/mbstring`'s
  `mb_send_mail()` (mbstring.c's own caller of `php_mail()`) is moot:
  this target's build does not enable `--enable-mbstring` at all
  (confirmed via `grep` on `scripts/build.sh`'s configure invocation),
  so that file is never compiled here regardless.
- **Process-pipe branches in the plain stream wrapper
  (`main/streams/plain_wrapper.c`)** — `_php_stream_fopen_from_pipe()`'s
  only three callers (`exec.c`'s `php_exec()` and `shell_exec()`,
  `file.c`'s `popen()`) are all excluded above, via
  `grep -rn php_stream_fopen_from_pipe` across the whole tree. The
  function itself calls no process-only primitive internally (just
  `fileno()`/`emalloc`/`php_stream_alloc_rel`), so it needed no guard —
  with no remaining caller it is simply unreferenced, and left for
  `--gc-sections` to discard for free, matching this project's practice
  (established since Stage 038) of not guarding code the linker already
  removes. `php_stdiop_close()`'s `if (data->is_process_pipe) { ...
  pclose(data->file) ... }` branch is different: `is_process_pipe` will
  always be `0` once nothing calls `_php_stream_fopen_from_pipe()`, but
  the `pclose()` call is a static compile-time reference regardless of
  runtime reachability, so it must be guarded explicitly; the branch
  always falls to the pre-existing `fclose()` path when disabled.

## Root cause

Every one of these functions ultimately calls `fork`/`vfork`/`execve`/
`wait`/`waitpid`/`pipe`/`popen`/`pclose` (directly, or via the C library's
own `popen`/`pclose`, which this target's newlib implements in terms of
the same primitives) — a bare-metal target with no operating system has
none of them. Before this stage, `PHP_CAN_SUPPORT_PROC_OPEN` was defined
purely from a configure-time link probe that happened to succeed (see
above), which is exactly the kind of misleading "looks supported"
auto-detection this project's discipline (empirical verification via the
real firmware link, not configure-time assumptions) exists to catch.

## Chosen change

`patches/018-exclude-external-process.patch`, six files:

- **`ext/standard/config.m4`**: adds `PHP_ARG_ENABLE([external-process],
  ..., [yes], [no])` — default-enabled, following this tree's
  `PHP_LEXBOR`/`PHP_FIBERS` convention — defining
  `PHP_EXTERNAL_PROCESS_SUPPORT` only when enabled (every call site below
  uses `#ifdef`/`#ifndef`, not a value check, matching this tree's
  `HAVE_LEXBOR`/`ZEND_FIBER_SUPPORT` convention). Also makes the existing
  `php_can_support_proc_open` detection short-circuit to `no` when the
  new switch is off, skipping the `AC_CHECK_FUNCS([fork CreateProcess])`
  probe entirely rather than merely ignoring its result — so
  `PHP_CAN_SUPPORT_PROC_OPEN` is never defined at all in this
  configuration.
- **`ext/standard/exec.c`**: guards `strip_trailing_whitespace()`,
  `handle_line()`, `php_exec()`, `php_exec_ex()`, `PHP_FUNCTION(exec)`,
  `PHP_FUNCTION(system)`, `PHP_FUNCTION(passthru)`, and
  `PHP_FUNCTION(shell_exec)` with `#ifdef PHP_EXTERNAL_PROCESS_SUPPORT`.
  Combines `proc_nice()`'s existing `#ifdef HAVE_NICE` guard into
  `#if defined(HAVE_NICE) && defined(PHP_EXTERNAL_PROCESS_SUPPORT)`
  (this target has neither defined already, so this is a no-op here, but
  keeps the switch meaningful on platforms that do have `HAVE_NICE`).
  `php_escape_shell_cmd()`, `php_escape_shell_arg()`,
  `PHP_FUNCTION(escapeshellcmd)`, `PHP_FUNCTION(escapeshellarg)`, and
  `PHP_MINIT_FUNCTION(exec)` (the `cmd_max_len` computation) are left
  completely unconditional.
- **`ext/standard/mail.c`**: guards `PHP_FUNCTION(mail)` and its
  only-used-there static helper `php_mail_detect_multiple_crlf()`
  entirely. Restructures `php_mail()` so its `sendmail`/`sendmail_path`/
  `sendmail_cmd`/`sig_handler` declarations and everything from
  right after the (kept, unconditional) `mail.log` audit and
  `EG(exception)` check through the end of the function are wrapped in
  `#ifdef PHP_EXTERNAL_PROCESS_SUPPORT ... #else MAIL_RET(false); #endif`.
- **`ext/standard/file.c`**: guards `PHP_FUNCTION(popen)` and
  `PHP_FUNCTION(pclose)` entirely.
- **`main/streams/plain_wrapper.c`**: guards `php_stdiop_close()`'s
  `is_process_pipe`/`pclose()` branch, restructured so the code always
  falls to the existing `fclose()` path when disabled.
- **`ext/standard/basic_functions_arginfo.h`**: hand-edited, not
  regenerated by `build/gen_stub.php` (no host PHP binary in this
  cross-compilation environment, the same constraint documented since
  Stage 036). Guards the `arginfo_exec`/`arginfo_system`/
  `arginfo_passthru` block, the standalone `arginfo_shell_exec` block,
  the standalone `arginfo_pclose`/`arginfo_popen` block, and the
  standalone `arginfo_mail` block, plus their `ZEND_FE(...)` entries in
  the function table (`exec`/`system`/`passthru` contiguous;
  `escapeshellcmd`/`escapeshellarg` interleaved and left unguarded;
  `shell_exec` its own guard; `pclose`/`popen` contiguous; `mail`
  standalone) — and combines `proc_nice`'s existing
  `#if defined(HAVE_NICE)` arginfo/FE guards (three occurrences) into
  `#if defined(HAVE_NICE) && defined(PHP_EXTERNAL_PROCESS_SUPPORT)`, to
  match `exec.c`. `proc_open`/`proc_close`/`proc_terminate`/
  `proc_get_status`'s arginfo and FE entries needed **no changes** — they
  were already guarded upstream by `#if defined(PHP_CAN_SUPPORT_PROC_OPEN)`
  (three occurrences, confirmed via `grep` before editing), which this
  stage's `config.m4` change already controls indirectly.

No process syscall stub was added anywhere. Every removed PHP function is
fully unregistered — none are left as an always-false stub.
`ext/standard/proc_open.c`, `ext/standard/exec.h`, and
`ext/standard/basic_functions.c` needed **no changes at all**, since
their existing `PHP_CAN_SUPPORT_PROC_OPEN` guards already do the work
once that macro is controlled by the new switch. `ext/date`, PCRE, JSON,
hash, random, Reflection, SPL, the URI RFC3986/generic-parsing plumbing
(`patches/017`), and ordinary string/array/file-neutral standard
functions (including `escapeshellcmd()`/`escapeshellarg()`) are
unchanged.

## Disabled functionality

`exec()`, `system()`, `passthru()`, `shell_exec()`, `proc_nice()`,
`proc_open()`, `proc_close()`, `proc_get_status()`, `proc_terminate()`,
`popen()`, `pclose()`, and `mail()` do not exist as PHP functions on this
target — `function_exists('exec')` (and the other eleven) returns
`false`. `escapeshellcmd()` and `escapeshellarg()` remain fully
functional. `error_log($msg, 1, ...)` (the "send via mail" destination)
remains a registered, callable code path but always returns `false`
(via `php_mail()`'s new unconditional early exit) since there is no
sendmail process to invoke and no networking to send by SMTP directly;
`error_log()`'s other three destinations (system log, file, SAPI logger)
are unaffected.

## Patch dependencies

Independent in content from `patches/010`/`012`/`014`/`016`/`017` (uses
the same `PHP_ARG_ENABLE` + `#ifdef <MACRO>` convention those establish),
and from `patches/015` (`Zend/zend_alloc.c`'s allocator selection, an
unrelated subsystem). Independent of all other patches.

## Before / after evidence

### `libphp.a` size

| | Before (Stage 40) | After (this stage) |
|---|---|---|
| Size | 6,585,700 bytes | **6,561,280 bytes** (−24,420 bytes, −0.37%) |

### Section totals (from `microphp.elf.map`)

| Section | Stage 40 (bytes) | This stage (bytes) |
|---|---|---|
| `.text` | 1,585,052 | 1,576,844 |
| `.rodata` | 1,109,220 | 1,106,588 |
| `.data` | 8,984 | 8,984 |
| `.bss` | 93,500 | 93,496 |

### FLASH / RAM fit

No `overflowed`/`does not fit`/`will not fit` diagnostic appears anywhere
in the full build log (grepped explicitly) — the image continues to fit
within Pico 2 W's FLASH and RAM, unchanged from Stage 40's milestone.

### Unique unresolved-symbol list

**Before this stage (41, unchanged since Stage 038 — see Stage 040's own
correction of a prose transcription error in the Stage 038 review):**

```
_execve _fork _link _stat _unlink _wait chdir chmod chown dup dup2 execl
execle execvp fsync ftruncate getcwd getdtablesize getgid getgrnam
getgroups gethostname getppid getpwnam getpwnam_r getpwuid getpwuid_r
getuid lstat mkdir pclose php_sys_readlink pipe popen rmdir select sleep
sysconf umask VCWD_UTIME waitpid
```

**After this stage (30):**

```
VCWD_UTIME _link _stat _unlink chdir chmod chown dup fsync ftruncate
getcwd getdtablesize getgid getgrnam getgroups gethostname getppid
getpwnam getpwnam_r getpwuid getpwuid_r getuid lstat mkdir
php_sys_readlink rmdir select sleep sysconf umask
```

**Removed (11, all process-spawning primitives, confirmed a strict
subset — nothing new appeared):** `_execve`, `_fork`, `_wait`, `waitpid`,
`pipe`, `dup2`, `execl`, `execle`, `execvp`, `popen`, `pclose`.

**Every remaining symbol's calling object/function** (per the review's
acceptance criteria), from the preserved build log:

| Symbol(s) | Calling object → function |
|---|---|
| `sleep` | `basic_functions.o` → `zif_sleep` |
| `umask`, `chmod` | `basic_functions.o` → `zif_move_uploaded_file`; `file.o` → `zif_umask`; `filestat.o` → `zif_chmod` |
| `chdir` | `dir.o` → `zif_chdir` |
| `sysconf` | `exec.o` → `zm_startup_exec` (kept deliberately — see Investigation, `cmd_max_len`/`escapeshellcmd`/`escapeshellarg`) |
| `getgrnam` | `filestat.o` → `php_get_gid_by_name` |
| `getpwnam` | `filestat.o` → `php_get_uid_by_name` |
| `chown` | `filestat.o` → `zif_chown`, `zif_chgrp` |
| `getuid`, `getgid`, `getgroups` | `filestat.o` → `php_stat`; `pageinfo.o` → `php_statpage`; `php_glob.o` → `glob0` |
| `dup`, `getdtablesize` | `php_fopen_wrapper.o` → `php_stream_url_wrap_php` (the `php://fd` wrapper — see reviews/041 item 5 below) |
| `select` | `streamsfuncs.o` → `zif_stream_select` (PHP's `stream_select()`, unrelated to process spawning) |
| `getcwd` | `fopen_wrappers.o` → `expand_filepath_with_mode`, `php_check_specific_open_basedir`; `php_open_temporary_file.o` → `php_do_open_temporary_file`; `zend_virtual_cwd.o` → `virtual_cwd_main_cwd_init` |
| `getpwuid_r`, `getpwnam_r`, `lstat` | `php_glob.o` → `glob0` |
| `getppid` | `main.o` → `php_get_current_user` |
| `fsync` | `plain_wrapper.o` → `php_stdiop_sync` |
| (VCWD_UTIME already known) | `plain_wrapper.o` → `php_plain_files_metadata`, `php_stdiop_set_option` |
| `rmdir`, `mkdir` | `plain_wrapper.o` → `php_plain_files_rmdir`, `php_plain_files_mkdir` |
| (rename uses no new symbol) | `plain_wrapper.o` → `php_plain_files_rename` |
| `_link`, `_stat`, `_unlink` | newlib's `_link_r`/`_stat_r`/`_unlink_r` reentrant wrappers (via `zend_virtual_cwd.o` → `tsrm_realpath`/`tsrm_realpath_r`) |
| `gethostname` | `random.o` → `php_random_generate_fallback_seed_ex` |
| `php_sys_readlink`, (basic teardown) | `basic_functions.o` → `zm_deactivate_basic` |

**Review item 5 (verify whether `dup`/`getdtablesize` are process-only):**
confirmed **not** process-only — both come from
`ext/standard/php_fopen_wrapper.c`'s `php_stream_url_wrap_php()`, which
implements the `php://fd` stream (a retained, non-process feature per the
review's own preservation list). Recorded here for the next
platform/filesystem stage, per the review's explicit instruction, rather
than removed to inflate this stage's symbol-count reduction.

## Remaining failure

The firmware link still fails on the 30 undefined symbols listed above —
filesystem (`getcwd`, `lstat`, `mkdir`, `rmdir`, `chmod`, `chown`,
`umask`, `fsync`, `ftruncate`, `_link`, `_stat`, `_unlink`, `VCWD_UTIME`,
`php_sys_readlink`), user/group-info (`getuid`, `getgid`, `getgroups`,
`getpwnam`, `getpwnam_r`, `getpwuid`, `getpwuid_r`, `getgrnam`,
`getppid`), and miscellaneous (`select`, `sleep`, `sysconf`, `dup`,
`getdtablesize`, `gethostname`) — none of which this stage's scope
covers. No firmware ELF/UF2 was produced. The linker map
(`build/platform/microphp.elf.map`) was preserved.

## Scope limits observed

Per `reviews/041`'s explicit prohibitions: no process syscall stub
(`fork`/`exec*`/`waitpid`/`pipe`/`dup*`/`popen`/`pclose`) was added
anywhere; no POSIX compatibility function was added; LTO was not enabled;
no unrelated filesystem/user/time decision was made (`sysconf`/
`cmd_max_len` and `dup`/`getdtablesize` were investigated and explicitly
left alone, per the review's own item 5 principle, rather than folded
into this stage's reduction). The PHP language engine, embed/eval path,
URI RFC3986/generic plumbing, date, PCRE, JSON, hash, random, Reflection,
SPL, and ordinary string/array/file-neutral standard functions
(`escapeshellcmd()`/`escapeshellarg()` included) are all preserved and
still build.

## Upgrade risk

Low. `PHP_EXTERNAL_PROCESS_SUPPORT` is a plain, self-contained capability
macro following this tree's existing `HAVE_LEXBOR`/`ZEND_FIBER_SUPPORT`
convention, with no ordering dependency on any other config.m4 file (unlike
`patches/017`'s `ext/lexbor`-before-`ext/uri` ordering assumption) — it is
read only at C compile time from `main/php_config.h`, generated once
after all config.m4 processing completes. Reusing
`PHP_CAN_SUPPORT_PROC_OPEN` (rather than inventing a parallel guard for
`proc_open.c`) means a future upstream change to that macro's semantics
would surface as an upstream PHP behavior change, not a patch-specific
regression. The hand-edited `basic_functions_arginfo.h` carries the same
kind of risk already accepted for `php_reflection_arginfo.h`/
`php_uri_arginfo.h`: a future PHP version's `gen_stub.php` output could
restructure this file's exec/mail/popen entries in a way this patch's
hunks would fail to apply against (visible immediately as a patch-apply
failure, not a silent miscompilation).

## Next stage

The remaining 30 unresolved symbols split into filesystem operations,
user/group-info lookups, and a few miscellaneous calls (`select`,
`sleep`, `sysconf`, `dup`/`getdtablesize` for `php://fd`,
`gethostname`). Per `reviews/041`'s own closing direction, the next
review can divide this smaller remaining set into the minimal real Pico
platform services needed for PHP startup (e.g. `getcwd`, `getuid`-family
identity stubs) versus honest-failure behavior for deliberately retained
filesystem APIs (e.g. `mkdir`/`rmdir`/`chmod`/`chown` if no real
filesystem is mounted yet).
