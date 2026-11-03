# MicroPHP porting notes

## Current state

- Target: Raspberry Pi Pico 2 W, RP2350 Arm Cortex-M33, core 0.
- Budget: onboard 520 KB SRAM / 4 MB flash; external memory is forbidden.
- PHP: 8.5.10, commit `34308a6666b2d489c509541ea9befea9e2b42348`.
- Stage 0 validated the compiler, SDK, ELF/UF2 generation, and PHP buildconf only.
  See `reviews/000-bootstrap.md` for measured results and limitations.
- Stage 1 established a reproducible cross-configure command (`scripts/build.sh
  prepare-php`: `arm-none-eabi-gcc`/`g++`, the platform probe's ISA/ABI flags,
  `--specs=nosys.specs`, `--disable-all --without-libxml`) and resolved the first
  configure failure (missing newlib syscall stubs). See `reviews/001-php-configure.md`.
- Stage 2 accepted the first porting patch,
  `patches/001-configure-optional-inet-functions.patch`: `configure.ac` no longer
  hard-fails when `inet_ntop`/`inet_pton` are absent. This target has no BSD
  sockets at all (no `sys/socket.h`, `netinet/in.h`, `arpa/inet.h`), and
  `main/network.c` (PHP core, always built) unconditionally assumes the full
  BSD sockets API with no guards around the calls. Decision: disable the
  network-dependent core code via patches rather than build a BSD-sockets
  compat shim, since networking is out of scope until Milestone 5. This patch
  only removes the configure-time abort; `main/network.c` itself is not yet
  disabled and remains a known, separate, not-yet-reached failure. Configure
  now fails later on `sigsetjmp` (Zend fiber support, unrelated to
  networking), an independent, unresolved cause. See
  `reviews/002-disable-network-configure-requirement.md`.
- Stage 3 accepted a second patch, `patches/002-zend-optional-sigsetjmp.patch`:
  `Zend/Zend.m4` no longer hard-fails when `sigsetjmp` is absent; it defines
  `HAVE_SIGSETJMP` on success instead, and `Zend/zend_portability.h`'s
  `SETJMP`/`LONGJMP`/`JMP_BUF` selection now checks that define rather than
  assuming every non-Windows target has `sigsetjmp`. Safe because the call
  site uses `sigsetjmp(a, 0)` (no signal mask save/restore), making it already
  functionally identical to plain `setjmp`/`longjmp` — the same fallback Zend
  already uses on `ZEND_WIN32`, just generalized. **`docker compose run --rm
  builder ./scripts/build.sh prepare-php` now exits 0**: cross-configure is
  fully reproducible and green. See `reviews/003-zend-optional-sigsetjmp.md`.
- Stage 4 (tasks/002) attempted the first real compilation and accepted a third
  patch, `patches/003-zend-virtual-cwd-optional-dirent.patch`. The actual first
  compile failure was not `main/network.c` but `Zend/zend_virtual_cwd.h`
  declaring `DIR *virtual_opendir(...)` unguarded — `main/php.h` includes it,
  so every PHP core source file hit "unknown type name 'DIR'" before reaching
  any file-specific problem. This target's `HAVE_DIRENT_H` is unset (newlib has
  no `dirent.h`). Fix: guard that one declaration behind
  `defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`, matching how the rest of the
  header already guards `dirent.h` itself. **`Zend/zend.c` now compiles
  cleanly** — the first PHP core source file to do so on this target.
  `main/network.c` now fails only on the already-known reviews/002 cause
  (missing `netinet/in.h`), confirming the fix was precisely scoped.
  `Zend/zend_virtual_cwd.c` (virtual_opendir's own implementation),
  `main/streams/plain_wrapper.c`, `main/php_glob.c`, and `main/php_scandir.c`
  all still reference `DIR`/`opendir`/`readdir`/`closedir` unconditionally and
  remain separate, not-yet-reached compile failures. See
  `reviews/004-php-compile-first-pass.md`.
- Stage 5 (tasks/003) accepted a fourth patch, `patches/004-disable-network-core.patch`,
  carrying out the reviews/002 decision: `main/network.c`'s BSD-sockets-dependent
  code is now disabled. Method: applied only an include-guard fix first
  (`netinet/in.h`/`netdb.h`/`netinet/tcp.h` now require `HAVE_SYS_SOCKET_H`,
  matching sibling guards already in the same files) and recompiled to get the
  *actual*, complete error list empirically, rather than guessing scope from
  reading the file — this showed exactly 13 functions
  (`php_network_freeaddresses`, `php_network_getaddresses`,
  `php_network_connect_socket(_to_host)`, `php_network_bind_socket_to_local_addr`,
  `php_network_parse_network_address_with_port`,
  `php_network_populate_name_from_sockaddr`, `php_network_get_peer_name`,
  `php_network_get_sock_name`, `php_network_accept_incoming`, `php_any_addr`,
  `php_sockaddr_size`, `php_network_gethostbyname`) genuinely need
  `struct sockaddr`/`AF_INET`/`socket()`/etc.; each now fails explicitly with
  its own real error-return value when `HAVE_SYS_SOCKET_H` is unset, no
  fabricated success. Confirmed **not** needed for
  `_php_stream_sock_open_from_socket`, `_php_stream_sock_open_host`,
  `php_socket_strerror`, `php_socket_error_str`, `php_set_sock_blocking`,
  `_php_emit_fd_setsize_warning`, `php_poll2` — none reference a BSD-sockets
  type, so they were left untouched. **`main/network.c` now compiles with
  zero warnings or errors.** See `reviews/005-disable-network-core.md`.
- Stage 6 (tasks/004) accepted a fifth patch, `patches/005-disable-dir-family.patch`,
  disabling the `DIR`/`opendir`/`readdir`/`closedir` family found in
  reviews/004: `Zend/zend_virtual_cwd.c`'s `virtual_opendir()` implementation,
  `main/streams/plain_wrapper.c`'s plain-files directory stream wrapper,
  `main/php_glob.c`'s bundled `glob()` (also missing `SSIZE_MAX`, given a
  portable fallback), and `main/php_scandir.h`/`.c`'s `scandir()`/
  `alphasort()` (the header now forward-declares `struct dirent` so its
  declarations stay type-consistent with callers). Each disabled function
  fails using its own real error-return contract (`NULL`/`0`/`-1` as
  appropriate) — no fabricated directory entries. **All four target files
  now compile cleanly**, confirmed via the official `apply-patches.sh` →
  `build.sh prepare-php` pipeline. `ext/standard/dir.c` (the other caller of
  `php_scandir.h`) was checked and is unaffected. This surfaced one new,
  independent, not-yet-resolved cause: `main/php_ini.c`'s config-file-scan-
  directory feature dereferences `struct dirent` fields directly and does not
  compile with this patch alone — deliberately left unfixed, out of this
  patch's scope. See `reviews/006-disable-dir-family.md`.
- Stage 7 ran a full-tree `make -k` survey (no code changes) to find the
  overall remaining shape of work instead of continuing strictly one file at
  a time. 41 distinct compile targets failed, falling into five independent
  cause categories: BSD sockets (13 more files beyond `main/network.c`),
  `ext/date/lib/timelib.h`'s own `int32_t`/`uint32_t` redefinition
  conflicting with the cross-compiler's real `stdint.h` (the single largest
  category by file count — affects all of `ext/date` plus several files that
  transitively include date headers), missing `sys/mman.h` (Zend's memory
  manager and fibers, plus phpdbg), the remaining `DIR`/`dirent` occurrences
  beyond patches/003/005, and a handful of unrelated signal/pthread/syslog
  singletons. See `reviews/007-full-make-survey.md`.
- Stage 8 (tasks/005) accepted a sixth patch,
  `patches/006-disable-network-sweep.patch`, sweeping the BSD sockets
  category: 8 of 13 files now compile cleanly
  (`ext/standard/dns.c`/`net.c`/`file.c`/`ftp_fopen_wrapper.c`/
  `http_fopen_wrapper.c`/`proc_open.c`, `main/fopen_wrappers.c`,
  `main/php_open_temporary_file.c`); 2 more
  (`ext/opcache/ZendAccelerator.c`, `ext/standard/basic_functions.c`) have
  their sockets cause resolved but now hit `sys/mman.h` and undeclared
  `syslog.h` constants respectively (separate, independent, not fixed here).
  `main/fastcgi.c`, `main/streams/xp_socket.c`, and `sapi/cgi/cgi_main.c`
  were deliberately left untouched — one interdependent FastCGI/socket-stream
  subsystem, each file individually comparable in size/scope to
  `main/network.c`, deserving its own dedicated stage. See
  `reviews/008-disable-network-sweep.md`.
- Stage 9 accepted a seventh patch, `patches/007-fix-int32-conflict.patch`,
  resolving the `int32_t`/`uint32_t` category from `reviews/007` — the
  single largest by file count. Root cause: `ext/date/lib/timelib.h`'s own
  fallback `int32_t`/`uint32_t` typedefs are guarded by
  `HAVE_INT32_T`/`HAVE_UINT32_T`, but no configure check anywhere in this
  codebase ever defines either macro, so the fallback always fires. Harmless
  on platforms where `int32_t` already resolves to plain `int` (e.g. glibc —
  C allows redeclaring a typedef to an identical type), but this target's
  ARM cross-compiler's freestanding `<stdint.h>` (already pulled in via
  timelib.h's own `<inttypes.h>` include, which C99 guarantees provides
  these types everywhere) aliases `int32_t` to `long int` instead, making
  the redundant redeclaration a real conflict. Fix: define
  `HAVE_INT32_T`/`HAVE_UINT32_T` right after `<inttypes.h>` is included,
  telling timelib the types are already available. Not a disable — a
  correctness fix, no functionality lost. **18 of the 19 affected files now
  compile cleanly** (all of `ext/date/lib/*`, `ext/date/php_date.c`,
  `sapi/cli/php_cli.c`, `php_cli_process_title.c`, `ext/standard/mail.c`,
  `microtime.c`, `head.c`, `main/internal_functions_cli.c`,
  `ext/opcache/zend_accelerator_module.c`,
  `ext/pcre/pcre2lib/pcre2_auto_possess.c`). `main/main.c` (the 19th) is
  unaffected by this cause but still fails on the already-known,
  independent `syslog.h` constants gap (reviews/008). See
  `reviews/009-fix-int32-conflict.md`.
- Stage 10 accepted an eighth patch, `patches/008-fix-syslog-constants.patch`,
  resolving the `syslog.h` constants gap that independently blocked both
  `main/main.c` (reviews/009) and `ext/standard/basic_functions.c`
  (reviews/008). Root cause: this target has no `syslog.h`
  (`HAVE_SYSLOG_H` unset, confirmed absent from the toolchain entirely), and
  while `main/php_syslog.h` already guards the header include correctly, it
  provided no fallback for the `LOG_*` priority constants themselves.
  `ext/standard/basic_functions_arginfo.h` separately had an upstream
  inconsistency: the `syslog()`/`openlog()`/`closelog()` *function*
  registrations were already correctly gated by `HAVE_SYSLOG_H`, but the
  `LOG_*` *constant* registrations a few lines below were not. Fix: define
  the eight standard POSIX/RFC 3164 severity levels (`LOG_EMERG`=0 through
  `LOG_DEBUG`=7) as a fallback in `php_syslog.h` — used by PHP core's own
  generic error-severity classification regardless of real syslog
  availability — guard the arginfo constant block to match its sibling
  function-registration guard, and make
  `php_syslog_str()`/`php_openlog()`/`php_closelog()` (in `main/php_syslog.c`)
  no-ops instead of calling nonexistent libc functions (all three are
  `void`-returning in the real API too, so a silent no-op is faithful, not
  fabricated). **`main/main.c` and `ext/standard/basic_functions.c` now
  compile cleanly.** See `reviews/010-fix-syslog-constants.md`.
- Stage 11: `reviews/011-codex-direction-review.md` (an independent review of
  patches 1–8) found that `scripts/build.sh prepare-php` configured PHP with
  no SAPI selection, defaulting to building CLI/CGI/phpdbg standalone
  binaries — none of which will ever ship in Pico firmware. Continuing to
  chase `make -k` failures across that surface risked spending effort on
  code that will never be linked into the actual firmware. Verdict: patches
  1–8 are sound and not wasted (the sockets/DIR/int32/syslog gaps they fix
  are still present in a minimal build), but further CLI/CGI/phpdbg/FastCGI/
  OPcache-stubbing patches should stop until a minimal SAPI target is
  defined.
- Stage 12 (tasks/006) reconfigured `prepare-php` to add
  `--enable-embed=static --disable-cli --disable-cgi --disable-phpdbg`,
  producing a static `libphp.a` (`PHP_SAPI = embed`, `PHP_BINARIES` empty)
  instead of standalone executables. Confirmed: all 8 existing patches still
  apply and every previously-fixed file still compiles; `sapi/cli/*`,
  `sapi/cgi/cgi_main.c`, `main/fastcgi.c`, `sapi/phpdbg/*` all disappeared
  from the object list entirely (the FastCGI/socket-stream subsystem
  deferred in reviews/008 no longer needs a future stage at all — it's
  unreachable from this build target). A fresh full-tree survey now shows
  **9 failing targets, down from 41**: `sys/mman.h` (4 files —
  `ext/opcache/ZendAccelerator.c`, `Zend/zend_alloc.c`, `Zend/zend_fibers.c`,
  `ext/pcre/pcre2lib/pcre2_jit_compile.c`), the remaining `DIR`/`dirent`
  occurrences (4 files — `ext/spl/spl_directory.c`, `main/php_ini.c`,
  `main/streams/glob_wrapper.c`, `main/streams/userspace.c`), and
  `main/streams/xp_socket.c` (BSD sockets, still deferred — it's part of
  core `main/streams`, not SAPI-specific, so still needed). No new causes
  were fixed in this stage, per reviews/011's explicit instruction to
  reconfigure and re-baseline only. See `reviews/012-minimal-embed-sapi.md`.
- Stage 13: an independent review (`reviews/013-codex-review-embed-rework.md`)
  of the Stage 12 commit found a documentation/reality mismatch: Stage 12's
  own task file claimed `ext/opcache/*` had disappeared from the object list,
  but the generated Makefile still contained 15 OPcache objects and
  `main/internal_functions.c` still registered `phpext_opcache_ptr` —
  despite configure itself printing "No supported shared memory caching
  support was found... Opcache will be disabled." That message never
  actually excluded OPcache from the build; it only meant OPcache would
  detect the missing backend and disable itself at PHP *startup*, not at
  build time. The review also identified `--without-pcre-jit` as the
  correct way to stop `ext/pcre/pcre2lib/pcre2_jit_compile.c` from needing
  `sys/mman.h`, rather than patching its mmap usage directly. Verdict: keep
  the Stage 12 commit, but do not treat OPcache as excluded until its
  objects and module registration are actually gone; perform the
  correction as its own isolated stage before resuming any other
  compile-cause fixes.
- Stage 14 (tasks/007) fixed the mismatch. Root cause:
  `ext/opcache/config.m4` has no configure-time enable/disable flag of its
  own — `PHP_NEW_EXTENSION([opcache], ...)` ran unconditionally, and the
  shared-memory-backend detection a few lines later only ever gated a
  warning message, never the extension registration itself. Fix
  (`patches/009-exclude-opcache-no-shm.patch`): reuse that same,
  already-correct detection (`php_cv_shm_ipc` /`php_cv_shm_mmap_posix` /
  `php_cv_shm_mmap_anon`, all "no" on this target) to gate
  `PHP_NEW_EXTENSION` and its dependent calls behind an `else` branch, so
  OPcache is genuinely excluded when it could never work. Also added
  `--without-pcre-jit` to `prepare-php`'s configure invocation — PCRE2's
  `pcre2_jit_compile.c` remains structurally part of the bundled PCRE2
  source list either way (compiled as an inert stub when JIT is off), but
  no longer requires `sys/mman.h` or fails to compile. **Verified via the
  official pipeline: `ext/opcache/*.lo` is absent from the Makefile,
  `phpext_opcache_ptr` is absent from generated `main/internal_functions.c`,
  and `pcre2_jit_compile.lo` now compiles cleanly.** A fresh full-tree
  survey now shows **7 failing targets, down from 9**: `sys/mman.h`
  (2 files — `Zend/zend_alloc.c`, `Zend/zend_fibers.c`), the remaining
  `DIR`/`dirent` occurrences (4 files — `ext/spl/spl_directory.c`,
  `main/php_ini.c`, `main/streams/glob_wrapper.c`,
  `main/streams/userspace.c`), and `main/streams/xp_socket.c` (BSD sockets,
  still deferred). Corrected the inaccurate OPcache claims in
  `tasks/006-minimal-embed-sapi.md` and `reviews/012-minimal-embed-sapi.md`.
  No other new compile cause was fixed in this stage, per the review's
  explicit scope limit. See `reviews/014-exclude-opcache-and-pcre-jit.md`.
- Stage 15: an independent review (`reviews/015-codex-review-opcache-pcre-exclusion.md`)
  accepted the Stage 14 commit (noting the `tasks/007` acceptance criterion
  about `pcre2_jit_compile.lo` disappearing entirely was itself slightly
  inaccurate — PCRE2's bundled source list always includes this file; the
  correct, met criterion is that it compiles without `sys/mman.h` once JIT
  is off) and directed the next stage: establish the real Pico firmware
  integration boundary — an official `scripts/build.sh php`, a Pico SDK
  CMake target consuming the PHP build output, a minimal firmware entry
  point, and a documented heap strategy — explicitly forbidding a return to
  broad full-tree POSIX-gap stubbing.
- Stage 16 implemented that boundary. Decision: reuse `sapi/embed` unmodified
  rather than create a new `sapi/microphp` — its I/O
  (`write()`/`fwrite()`/`fprintf(stderr,...)`) is standard C library calls
  that the already-validated Stage 0 probe's `pico_stdlib` +
  `pico_enable_stdio_usb` linkage already retargets to USB serial at the C
  library layer, with no SAPI-level changes needed; `zend_signal_startup()`
  already compiles cleanly on this target and `signal(SIGPIPE, SIG_IGN)` is
  already conditionally compiled. Added `platform/pico/main_php.c` (explicit
  `php_embed_init()`/`zend_eval_string()`/`php_embed_shutdown()` sequence
  executing a fixed, compiled-in script — no filesystem exists yet), a new
  `microphp` CMake target in `platform/pico/CMakeLists.txt` (alongside the
  untouched Stage 0 probe target, linking `build/php-src/.libs/libphp.a`),
  and the official `platform/pico/build-php.sh` entry point for
  `scripts/build.sh php`. Documented (but did not yet verify) the
  internal-RAM heap decision: the final Pico executable link must *not* use
  `--specs=nosys.specs` (that was only ever needed for `build/php-src`'s own
  compile-time checks) so that Pico SDK's own `_sbrk`, already proven
  working by every ordinary `pico_stdlib` program's `malloc()`, backs the
  real heap instead. **Ran the real command**: `scripts/build.sh php` builds
  most of PHP, then stops explicitly at `ext/spl/spl_directory.c`'s
  `DT_DIR`/`DT_REG` (a `reviews/014`-tracked cause), proving it genuinely
  reachable from the real firmware path — deliberately left unfixed, per
  this stage's scope limit. The Pico/CMake link step, `php_embed_init()`,
  script execution, and device execution were never reached. See
  `reviews/016-pico-embed-integration.md`.
- Stage 17: an independent review
  (`reviews/017-codex-review-pico-integration-boundary.md`) kept the Stage
  16 commit but required two corrections before touching
  `ext/spl/spl_directory.c`: (1) `platform/pico/main_php.c` treated any
  outcome of `zend_eval_string()` — success, ordinary failure, or a Zend
  bailout — as the same "finished" message, which could report failure as
  success; (2) `reviews/016` overstated the heap strategy's verification
  status, implying the Stage 0 probe had validated a working malloc/`_sbrk`
  path when it never called `malloc()` at all.
- Stage 18 made both corrections and added new, real link-time evidence.
  `main_php.c` now captures `zend_eval_string()`'s actual return value,
  detects a bailout via `zend_catch`, and prints three distinct outcomes;
  `php_embed_shutdown()` still runs whenever initialization succeeded,
  documented as matching every real PHP SAPI's own unconditional
  post-`zend_catch` shutdown call. `reviews/016`'s heap section was
  corrected in place. A new, PHP-independent `microphp_allocator_probe`
  Pico SDK target (`platform/pico/allocator_probe.c`) was added: it calls
  `malloc()`/`free()`, **compiles and links successfully today** with no
  `--specs=nosys.specs`, and its generated linker map confirms `_sbrk`
  resolves to Pico SDK's own `pico_clib_interface/newlib_interface.c.o` —
  real link-time evidence for the heap strategy, not just source
  inspection. Nothing was run on real hardware; allocation success and
  usable headroom remain unverified on device. `ext/spl/spl_directory.c`
  and every other remaining compile cause were deliberately left untouched,
  per the review's scope limit. See
  `reviews/018-execution-status-and-heap-probe.md`.
- Stage 19: an independent review
  (`reviews/019-codex-review-execution-heap-evidence.md`) kept the Stage 18
  commit and accepted its corrections, but found one remaining integration
  defect: compiling `platform/pico/main_php.c` directly reported implicit
  declarations for `memrchr()`/`mempcpy()`, reached through PHP/Zend
  headers — because the Pico CMake `microphp` target didn't define
  `_GNU_SOURCE`, which `build/php-src`'s own compiles always use. Framed as
  a compile-*environment* mismatch (a genuine type-safety hazard, not a
  pre-existing unrelated warning) to fix before touching
  `ext/spl/spl_directory.c`.
- Stage 20 fixed it. Compared `main_php.c`'s compile command against
  `sapi/embed/php_embed.c`'s own real compile command and added exactly two
  target-scoped definitions to `microphp` (not a blanket copy of every
  flag): `_GNU_SOURCE` (resolves the implicit declarations directly) and
  `ZEND_ENABLE_STATIC_TSRMLS_CACHE=1` (found, by inspecting `Zend/zend.h`
  and `Zend/zend_API.h`, to key the `ZEND_TSRMG`/`ZEND_TSRMLS_CACHE*` macro
  family — every object in `libphp.a` is compiled with it set, so leaving
  it unset here would make this translation unit's header-inline macro
  expansions disagree with the rest of the library). `-DNDEBUG` (also in
  the reference line) was deliberately not added — it's already supplied by
  CMake's `MinSizeRel` build type, and no concrete hazard tied to its
  absence was found. **`main_php.c.o` now compiles with zero
  implicit-declaration warnings**, confirmed via a verbose rebuild showing
  both new definitions present and scoped only to `microphp`.
  `microphp_allocator_probe` was rebuilt and shows no regression (identical
  size and `_sbrk` resolution to Stage 18). No php-src file was touched. See
  `reviews/020-match-embed-compile-environment.md`.
- Stage 21: an independent review
  (`reviews/021-codex-review-compile-environment.md`) accepted the Stage 20
  compile-environment fix and directed the next stage: exclude
  `ext/spl/spl_directory.c`'s seven filesystem classes (`SplFileInfo`,
  `DirectoryIterator`, `FilesystemIterator`, `RecursiveDirectoryIterator`,
  `GlobIterator`, `SplFileObject`, `SplTempFileObject`) when
  `HAVE_DIRENT_H` is unavailable, based on initial inspection suggesting
  they could be excluded as one unit without leaving unresolved references
  elsewhere in `ext/spl`.
- Stage 22 accepted a tenth patch,
  `patches/010-exclude-spl-directory.patch`. Confirmed via grep that no
  other SPL source references the seven excluded classes' entries or
  `spl_filesystem_object` — safe to exclude as one unit. Found, only by
  attempting the compile (not by grep, since the identifiers are built via
  `spl_ce_ ## class_name` token-pasting), a *third* reference point beyond
  the expected `#include`/`PHP_MINIT` call: `spl_classes()`'s
  `SPL_LIST_CLASSES()` macro lists all seven by name too. `ext/spl/config.m4`
  now builds the extension's source list in a shell variable, appending
  `spl_directory.c` only when `$ac_cv_header_dirent_h = yes` (the same
  cache variable the main `configure.ac` already sets, confirmed via the
  generated configure script's line order to be available in time);
  `ext/spl/php_spl.c` guards the include and `PHP_MINIT` call with
  `#ifdef HAVE_DIRENT_H`, and a small `SPL_ADD_DIR_CLASS()` wrapper macro
  makes the `spl_classes()` listing accurate for exactly those seven
  entries. No `DT_DIR`/`DT_REG` fallback constants or fake `struct dirent`
  were introduced. **`ext/spl/spl_directory.lo` is absent from the
  generated Makefile; the other nine SPL objects remain.** Running the
  official `scripts/build.sh php` now advances well past SPL — compiling
  all of `ext/uri/uriparser` and more — before stopping at
  `main/php_ini.c`'s `struct dirent` usage, the same, already-known,
  out-of-scope cause from `reviews/006`. See
  `reviews/022-exclude-spl-directory.md`.
- Stage 23: an independent review
  (`reviews/023-codex-review-spl-filesystem-exclusion.md`) accepted the
  Stage 22 SPL filesystem exclusion and directed the next stage: guard
  `main/php_ini.c`'s config-scan-directory block (the part of
  `php_init_config()` that dereferences `struct dirent` fields) behind
  `HAVE_DIRENT_H`, leaving scan-directory state accurately empty/null on
  this target while preserving configuration hash init, the explicit SAPI
  ini path, the normal single `php.ini` lookup, `sapi_module.ini_entries`
  parsing, and shutdown cleanup untouched.
- Stage 24 accepted an eleventh patch,
  `patches/011-disable-ini-scandir.patch`. Wrapped exactly the
  `struct dirent`-dependent scan block in `#ifdef HAVE_DIRENT_H` /
  `#else` / `#endif`; the `#else` branch sets `php_ini_scanned_path =
  NULL` (matching the original empty-path case) and discards the
  now-unused `php_ini_scanned_path_len` with `(void)`. No fake
  `struct dirent` or `DT_*` fallback constants were introduced. This was
  already unreachable at runtime regardless of platform — the scan
  directory defaults to empty and this target has no environment to read
  `PHP_INI_SCAN_DIR` from — so the guard is a compile-time fix with zero
  behavioral change. **`main/php_ini.c` now compiles cleanly.** Running
  the official `scripts/build.sh php` now advances past it — compiling
  `main/php_ini_builder.c`, `main/php_glob.c`, `main/php_scandir.c`,
  `main/SAPI.c`, `main/main.c`, `main/network.c`, `main/streams/cast.c`,
  `main/streams/filter.c`, and more — before stopping at
  `main/streams/glob_wrapper.c`'s `DT_UNKNOWN` usage, a different,
  already-known, out-of-scope cause from `reviews/007`'s original survey.
  See `reviews/024-disable-ini-scandir.md`.
- Stage 25: an independent review
  (`reviews/025-codex-review-ini-scan-guard.md`) accepted the Stage 24 INI
  scan-directory guard and directed the next stage: exclude the `glob://`
  directory stream wrapper (`main/streams/glob_wrapper.c`) when
  `HAVE_DIRENT_H` is unavailable, preferring full exclusion over defining
  `DT_UNKNOWN` to an arbitrary value, and removing the no-dirent
  `plain_wrapper.c` delegation into it.
- Stage 26 accepted a twelfth patch,
  `patches/012-exclude-glob-wrapper.patch`. Read every reference to
  `php_glob_stream_wrapper`, `php_glob_stream_ops`, the three
  `php_glob_stream_get_*` helpers, and `STREAM_USE_GLOB_DIR_OPEN`: found
  four reference points — `ext/standard/basic_functions.c`'s unconditional
  `"glob"` registration; `main/streams/plain_wrapper.c`'s **two**
  `php_plain_files_dir_opener()` definitions (only the no-dirent,
  non-Windows `#else` arm needed changing — the has-dirent-or-Windows arm
  is untouched); `ext/spl/spl_directory.c`'s references, already moot
  since that file is excluded by `patches/010`; and
  `main/streams/php_stream_glob_wrapper.h`'s declarations. `configure.ac`
  now builds `main/streams`'s `PHP_ADD_SOURCES` list in a shell variable,
  appending `glob_wrapper.c` only when `$ac_cv_header_dirent_h = yes`
  (the same pattern `patches/010` established for `ext/spl/config.m4`).
  No `DT_*` fallback constants or fake `struct dirent`/directory API were
  introduced. **`main/streams/glob_wrapper.lo` is absent from the
  generated Makefile; the other nine `main/streams` objects remain.**
  Running the official `scripts/build.sh php` now advances past it —
  before stopping at `main/streams/userspace.c`'s `DT_UNKNOWN` usage, a
  different, already-known, out-of-scope cause from `reviews/007`'s
  original survey. See `reviews/026-exclude-glob-wrapper.md`.
- Stage 27: an independent review
  (`reviews/027-codex-review-glob-wrapper-exclusion.md`) requested changes
  before accepting Stage 26: the wrapper registration and header
  declaration guards used a bare `#ifdef HAVE_DIRENT_H`, which would also
  hide the wrapper on Windows — a supported upstream platform that
  compiles `main/streams/glob_wrapper.c` unconditionally via
  `win32/build/config.w32` and never sets `HAVE_DIRENT_H`. Also flagged:
  `git show --check` reported whitespace defects in the patch payload.
- Stage 28 corrected `patches/012-exclude-glob-wrapper.patch` in place (no
  new patch number — a fix to the not-yet-fully-accepted Stage 26 patch).
  Widened `ext/standard/basic_functions.c`'s guard to
  `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)` (matching that file's
  own established `PHP_WIN32` convention) and
  `main/streams/php_stream_glob_wrapper.h`'s guard to
  `#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)` (mirroring
  `main/streams/plain_wrapper.c`'s own pre-existing boundary for the
  directory opener that references these exact declarations), giving a
  three-way outcome: Windows and has-dirent Unix both keep declarations,
  registration, and (for Unix) the compiled object; the no-dirent,
  non-Windows bare-metal target keeps none of the three, unchanged from
  Stage 26. Also regenerated the patch's diff hunks with zero context
  lines, eliminating the "space before tab in indent" warnings that a
  tab-indented codebase's unified-diff context lines otherwise produce
  when the `.patch` file itself is committed as text (`git diff --check`
  now reports zero warnings). Re-verified via the official
  `prepare-php` and `build.sh php` paths that the bare-metal target still
  stops at the identical `main/streams/userspace.c:1354` failure. See
  `reviews/028-correct-glob-wrapper-windows-guard.md`.
- Stage 29: an independent review
  (`reviews/029-codex-review-glob-windows-correction.md`) accepted the
  Stage 28 Windows-guard correction and directed the next stage: exclude
  only the directory-facing portion of `main/streams/userspace.c`
  (`user_wrapper_opendir()`, the three `php_userstreamop_*dir()`
  callbacks, `php_stream_userspace_dir_ops`, and the `dir_opener` slot in
  `user_stream_wops`) when `dirent.h` is unavailable, using the same
  three-way capability boundary as the corrected glob patch, while fully
  preserving ordinary user-defined stream functionality and
  `stream_wrapper_register`/`unregister`/`restore`.
- Stage 30 accepted a thirteenth patch,
  `patches/013-exclude-userspace-dir-ops.patch`. Confirmed via grep that
  all six directory-callback symbols are self-contained to
  `main/streams/userspace.c` and `main/streams/php_stream_userspace.h` —
  no other file references them (unlike the glob wrapper, which
  `ext/spl/spl_directory.c` also referenced). Identified each file's own
  Windows-macro convention: `userspace.c` uses `PHP_WIN32` (its only
  Windows conditional); its header has no convention of its own and no
  consumer outside `userspace.c`, so it follows `userspace.c`'s own
  `PHP_WIN32` guard rather than reaching for `ZEND_WIN32` the way the
  glob-wrapper header did (that header's guard matched
  `plain_wrapper.c`'s `ZEND_WIN32`-based boundary because that was its
  actual referencing file). Guarded `user_wrapper_opendir()`, the three
  directory callbacks, and `php_stream_userspace_dir_ops` with
  `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)`; the `dir_opener`
  slot is `NULL` otherwise, routing directory-open attempts through
  `main/streams/streams.c`'s existing "not implemented" path — the same
  mechanism any other wrapper with no directory support already uses. No
  `DT_UNKNOWN` fallback or fake directory success was introduced.
  **`main/streams/userspace.lo` now compiles cleanly.** Running the
  official `scripts/build.sh php` now advances past it — before stopping
  at `main/streams/xp_socket.c`'s `MSG_OOB`/`SOCK_DGRAM`/`SOCK_STREAM`
  undeclared errors, a different, already-known, out-of-scope cause
  (sockets) from `reviews/007`'s original survey. See
  `reviews/030-exclude-userspace-dir-ops.md`.
- Stage 31: an independent review
  (`reviews/031-codex-review-userstream-dir-exclusion.md`) accepted the
  Stage 30 user-stream directory exclusion and directed the next stage:
  exclude `main/streams/xp_socket.c`'s built-in TCP/UDP/Unix-domain socket
  transport when no BSD sockets API exists, preserving
  `main/streams/transports.c`'s generic transport registry and ensuring
  `php_init_stream_wrappers()` still returns `SUCCESS` after a valid,
  empty transport initialization.
- Stage 32 accepted a fourteenth patch,
  `patches/014-exclude-xp-socket.patch`. Grepping every reference to the
  socket-ops/factory symbols surfaced more than the review's own symbol
  list: `main/php_network.h`'s `php_stream_socket_ops`/
  `php_stream_generic_socket_ops` extern declarations and
  `PHP_STREAM_IS_SOCKET` macro; and, critically,
  `main/network.c`'s `_php_stream_sock_open_from_socket()`, which
  `patches/004`'s own commit message had explicitly left untouched because
  it "referenced no BSD-sockets-only type directly" — true only while
  `xp_socket.c` was still compiled, since that function depends on
  `php_stream_generic_socket_ops`. Also found `ext/standard/php_fopen_wrapper.c`'s
  stdin/stdout/stderr-is-a-socket detection (`S_IFSOCK` is a plain
  newlib `stat.h` constant, so its existing guard did not already exclude
  this block). `ext/standard/streamsfuncs.c`'s `stream_socket_pair()`
  (guarded by the pre-existing `HAVE_SOCKETPAIR`, unset here) and
  `ext/standard/proc_open.c`'s socket-descriptor path (already handles a
  `NULL` stream gracefully) needed no changes. `configure.ac` now appends
  `xp_socket.c` to `main/streams`'s shell-variable source list only when
  `$ac_cv_header_sys_socket_h = yes` (confirmed Windows uses
  `win32/build/config.w32` instead, which lists `xp_socket.c`
  unconditionally); the four affected C/header files guard their
  socket-ops references with the same `PHP_WIN32`/`HAVE_SYS_SOCKET_H`
  boundary. `main/network.c`'s no-socket branch returns `NULL` (matching
  the function's own existing failure-return value); `main/streams/streams.c`'s
  no-socket branch still initializes all three transport hash tables and
  returns `SUCCESS` with none of `tcp`/`udp`/`unix`/`udg` registered. No
  fallback `MSG_*`/`SOCK_*` constants or fake connected stream were
  introduced. **`main/streams/xp_socket.lo` is absent from the generated
  Makefile; `main/streams/transports.lo` and the other seven
  `main/streams` objects remain.** Running the official `scripts/build.sh
  php` now advances substantially further — through the rest of
  `main/streams`, all of `ext/uri/uriparser`, and much of
  `Zend/Optimizer` — before stopping at `Zend/zend_alloc.c:91`'s
  `#include <sys/mman.h>` fatal error, the last remaining, already-known,
  out-of-scope cause from `reviews/007`'s original survey. See
  `reviews/032-exclude-xp-socket.md`.
- Stage 33: an independent review
  (`reviews/033-codex-review-socket-exclusion.md`) accepted the Stage 32
  socket-transport exclusion and directed the next stage: make
  `Zend/zend_alloc.c` compile and initialize safely without `mmap`, by
  compile-time-selecting Zend's existing "system allocator" mode
  (normally toggled at runtime via `USE_ZEND_ALLOC=0`) rather than
  resizing Zend's 2 MiB chunk/page geometry or emulating `mmap`. Recorded
  the project owner's explicit decision that Fiber
  (`Zend/zend_fibers.c`) is outside the minimum Pico build and will be
  excluded as a complete feature in its own later stage — not part of
  this allocator patch.
- Stage 34 accepted a fifteenth patch,
  `patches/015-zend-alloc-system-allocator.patch`. Read and documented
  every OS-allocation path in `Zend/zend_alloc.c`: the `sys/mman.h`
  include (guarded only by a bare `#ifndef _WIN32`, no `HAVE_SYS_MMAN_H`
  check, the same implicit-POSIX-headers gap already fixed for
  dirent/sockets/syslog); `zend_mm_mmap()`/`zend_mm_mmap_fixed()`/
  `zend_mm_munmap()` (each already `#ifdef _WIN32`/`#else`, needing a
  third no-mman arm); `zend_mm_chunk_alloc_int()`/`zend_mm_chunk_extend()`
  (self-correct once the three primitives above fail safely — confirmed
  by reading their bodies, no separate change needed);
  `zend_mm_chunk_truncate()` (extended to report failure the same way its
  existing Windows arm already does); `zend_mm_init()`/`zend_mm_shutdown()`
  (already correct, confirmed unreachable/safe respectively); and
  **`start_memory_manager()`'s `REAL_PAGE_SIZE = sysconf(_SC_PAGESIZE)`
  assignment** — found only by tracing the fallback-macro chain through,
  since newlib's `<unistd.h>` does define `_SC_PAGESIZE` (a plain POSIX
  constant), so this line was not already excluded and would otherwise
  try to assign into a macro-expanded compile-time constant once the
  `sys/mman.h` block is guarded. `alloc_globals_ctor()` now computes a
  `use_system_allocator` bool forced to `true` at compile time when
  `!defined(_WIN32) && !defined(HAVE_SYS_MMAN_H)` (confirmed this
  target's lack of environment would otherwise take the *wrong*,
  mmap-based branch via `getenv()` returning `NULL`), leaving Windows and
  mmap-capable Unix behavior byte-for-byte unchanged. No `ZEND_MM_CHUNK_SIZE`/
  `ZEND_MM_PAGE_SIZE`/allocator-geometry change, no static buffer, no
  fabricated successful mapping. **`Zend/zend_alloc.lo` now compiles with
  zero warnings, and `arm-none-eabi-nm -u` confirms no `mmap`/`munmap`/
  `mremap` undefined symbol remains.** Re-ran the pre-existing,
  PHP-independent `microphp_allocator_probe` link probe (`reviews/018`):
  `_sbrk` still resolves from the Pico SDK's own newlib retargeting, not
  a `nosys.specs` stub — build/link evidence only, not device execution.
  Running the official `scripts/build.sh php` now advances dramatically
  further — through the entire generated `Zend/zend_vm_execute.h`
  interpreter and `Zend/zend_extensions.c` — before stopping at
  `Zend/zend_fibers.c:47`'s own, separate `sys/mman.h` fatal error, the
  next, already-deferred cause. See
  `reviews/034-zend-alloc-system-allocator.md`.
- Stage 35: an independent review
  (`reviews/035-codex-review-system-allocator.md`) accepted the Stage 34
  no-mmap system-allocator selection and directed the next stage: disable
  Fiber as a complete, explicit MicroPHP build feature (an intentional
  product decision, not merely inferred from `HAVE_SYS_MMAN_H`), via a
  default-enabled `--disable-fibers` configure switch, while preserving
  ordinary calls, generators, non-Fiber VM execution, cycle collection,
  and Windows/upstream Fiber behavior by default.
- Stage 36 accepted a sixteenth patch,
  `patches/016-disable-fibers.patch` (`configure.ac` plus ten
  Zend/Reflection files), and updated `scripts/build.sh` to pass
  `--disable-fibers`. Read every real Fiber reference across Zend,
  Reflection, the observer subsystem, and the generated VM files. Key
  finding: declaring `zend_fiber_switch_block()`/`_unblock()`/`_blocked()`
  (called by `Zend/zend_vm_def.h`'s `ZEND_TICKS` handler to prevent a
  fiber switch mid-tick-callback) as always-present, real-or-no-op inline
  functions in `zend_fibers.h` meant **neither `zend_vm_def.h` nor the
  generated `zend_vm_execute.h` needed any change at all**. Guarded
  `zend_gc.c`'s destructor-fiber mechanism as one unit, restructuring
  `zend_gc_collect_cycles()` to always take the existing direct
  `gc_call_destructors(..., NULL)` path per the review's own instruction.
  Guarded `ext/reflection`'s `ReflectionFiber` implementation and
  hand-edited the generated `php_reflection_arginfo.h` to match (no host
  PHP binary is available in this cross-compilation environment to run
  `build/gen_stub.php`, recorded explicitly rather than silently
  deviating). Windows and `win32/build/config.w32` were confirmed
  untouched. **`Zend/zend_fibers.lo` and both Fiber assembly objects are
  absent from the generated Makefile; `arm-none-eabi-nm -u
  .libs/libphp.a` shows zero remaining `zend_fiber_*`/`zend_ce_fiber`
  symbols.** Running the official `scripts/build.sh php` now reaches a
  landmark: **`build/php-src/.libs/libphp.a` compiles and links
  successfully for the first time in this project's history.** The
  official build then reaches the Pico firmware build/link stage for the
  first time and stops there on two new, independent causes: the firmware
  image overflows Pico 2 W's flash by ~4.4 MB and RAM by ~350 KB as
  linked today, and ~40 POSIX process/filesystem/user-info symbols
  (`fork`/`exec*`/`wait*`/`pipe`/`popen`/`chdir`/`getcwd`/`lstat`/
  `getpwnam`/`select`/etc., from `ext/standard/proc_open.c`,
  `main/main.c`, `ext/standard/php_glob.c`, and more) are undefined at
  the firmware link. `Zend/zend_call_stack.c` — flagged by `reviews/035`
  as a possible next `sys/mman.h` boundary — is confirmed to already
  compile and link cleanly, not a blocker. See
  `reviews/036-disable-fibers.md`.
- Stage 37: an independent review
  (`reviews/037-codex-review-fiber-exclusion.md`) accepted the Stage 36
  Fiber exclusion milestone and directed the next stage: before adding
  POSIX shims or removing more PHP functionality, establish a link
  reachability and size baseline. Diagnosis: `libphp.a` had been compiled
  with no per-function/per-data sections (and, it turned out, no `-O`
  level at all), so the firmware link's `--gc-sections` (already active
  by Pico SDK default) had nothing fine-grained to discard. Directed
  adding `-Os -ffunction-sections -fdata-sections` to PHP's own compile
  flags and an explicit `-Wl,--gc-sections` on the firmware target,
  build-configuration and measurement only — no shims, no feature
  removal, no LTO yet.
- Stage 38 made two direct edits to this repository (no `php-src` patch
  needed): `scripts/build.sh`'s `prepare-php` CFLAGS gained `-Os
  -ffunction-sections -fdata-sections`; `platform/pico/CMakeLists.txt`'s
  `microphp` target gained an explicit `"LINKER:--gc-sections"` link
  option (matching the file's own existing `"LINKER:..."` form). Confirmed
  before changing anything that PHP's build had genuinely been compiling
  at implicit `-O0` this whole time (no `-O` flag anywhere in the
  generated `Makefile`'s `CFLAGS_CLEAN`), and that `--gc-sections` was
  already present in the link command via the Pico SDK's own default,
  just ineffective without section splitting. **Result: `libphp.a` shrank
  from 12,258,432 to 9,699,540 bytes; the firmware link's `FLASH` overflow
  dropped from 4,590,168 to 209,984 bytes (−95.4%) and `RAM` overflow from
  360,072 to 305,604 bytes (−15.1%).** The unique unresolved-symbol list
  dropped from 41 to 40 (`creat` disappeared; nothing new appeared).
  Confirmed `main_php.c` → `php_embed_init()` → `zend_eval_string()`
  remains reachable and linked. Parsed the preserved linker map to find
  the largest still-retained objects: `ext/lexbor`'s Unicode/encoding
  tables (~1.64 MB across its three largest objects) and `ext/date`'s
  timezone/date-parsing machinery (~540 KB) are now the largest
  concentrations of retained code — evidence for, not a decision on, the
  next feature-trimming stage. No PHP feature was disabled and no POSIX
  shim was added. Firmware link still fails (expected); no ELF/UF2 was
  produced; the linker map was preserved. See
  `reviews/038-link-reachability-baseline.md`.
- Stage 39: an independent review
  (`reviews/039-codex-review-link-reachability.md`) accepted the Stage 38
  link-reachability baseline and, from its own linker-map analysis
  (finding `ext/lexbor`'s writable multi-byte-encoding tables were the
  dominant contributor to both the flash image and the `.data`/RAM
  overflow), directed the next stage: an explicit MicroPHP URI/Lexbor
  feature exclusion via default-enabled configure controls, treating
  `ext/uri` and `ext/lexbor` as one dependency unit.
- Stage 40 accepted a seventeenth patch, `patches/017-exclude-lexbor.patch`
  (`ext/lexbor/config.m4`, `ext/uri/config.m4`,
  `ext/uri/uri_parser_whatwg.h`, `ext/uri/php_uri.c`,
  `ext/uri/php_uri_arginfo.h`), and updated `scripts/build.sh` to pass
  `--disable-lexbor`. An initial attempt following the review's literal
  suggestion (disabling `ext/uri` as a whole, with `ext/lexbor` following)
  broke the link: `main/streams/streams.c` and
  `ext/standard/ftp_fopen_wrapper.c`/`http_fopen_wrapper.c` call
  `ext/uri`'s internal `php_uri_get_parser()`/`php_uri_parse_to_struct()`/
  `php_uri_struct_free()` API unconditionally (PHP 8.5's generic URI
  parsing plumbing, used by core stream wrappers regardless of the public
  `Uri\*` classes) — found only by attempting the real link, not by
  inspection. Corrected design: `ext/lexbor`'s own `--disable-lexbor`
  (default-enabled) is the primary, independently-toggled switch;
  `ext/uri` stays enabled unconditionally and excludes only
  `uri_parser_whatwg.c` and the four `Uri\WhatWg\*`
  classes/exceptions/enums that need lexbor, guarding the
  `ZEND_MOD_REQUIRED("lexbor")` runtime dependency check along with them.
  **Result: `libphp.a` shrank from 9,699,540 to 6,585,700 bytes (−32.1%);
  the firmware link's FLASH and RAM overflow are both eliminated
  entirely — the image now fits within Pico 2 W's FLASH and RAM for the
  first time in this project.** The unique unresolved-symbol list is
  unchanged (41 symbols, byte-identical to the list after Stage 38) —
  confirming lexbor/whatwg had no POSIX dependency of their own, only
  code/data size. (Correction: Stage 38's review and this file's own
  Stage 38 bullet above recorded the pre/post-Stage-38 unresolved-symbol
  count as "41 to 40"; re-counting the actual saved build logs shows the
  true values are 42 to 41 — a prose transcription error in that review's
  text, not a discrepancy in the underlying data. The 41-symbol figure
  used here and going forward is the corrected, log-verified count.) No
  POSIX shim was added and no other extension was touched. Firmware link
  still fails on the already-known POSIX symbols (expected); no ELF/UF2
  was produced; the linker map was preserved. See
  `reviews/040-exclude-uri-lexbor.md`.
- Stage 41: an independent review
  (`reviews/041-codex-review-lexbor-exclusion.md`) accepted the Stage 40
  lexbor/WHATWG exclusion milestone and directed the next stage: remove
  the external process and command-execution feature family
  (exec/system/passthru/shell_exec/proc_nice, proc_open and friends,
  popen/pclose, and mail()'s sendmail invocation) as an explicit
  MicroPHP build choice, ahead of designing any platform layer — a
  bare-metal Pico has no operating-system process model, shell, child
  process, pipes, or sendmail process, and these APIs should be absent
  rather than linked to pretend-success stubs.
- Stage 42 accepted an eighteenth patch,
  `patches/018-exclude-external-process.patch` (six files: `ext/standard/
  config.m4`, `exec.c`, `mail.c`, `file.c`, `basic_functions_arginfo.h`,
  and `main/streams/plain_wrapper.c`), and updated `scripts/build.sh` to
  pass `--disable-external-process`. Key finding:
  `ext/standard/proc_open.c`'s entire content is already wrapped upstream
  in `#ifdef PHP_CAN_SUPPORT_PROC_OPEN` (with its own comment inviting
  exactly this kind of platform-specific gating), and
  `basic_functions.c`'s MINIT call and every `proc_*()` arginfo/FE entry
  are already guarded by the same macro — making
  `PHP_CAN_SUPPORT_PROC_OPEN` itself conditional on the new switch
  disabled the whole proc_open family with **no changes needed to
  proc_open.c, basic_functions.c, or exec.h at all**, and fixed a latent
  bug where this target's configure defined that macro unconditionally
  from a false-positive `fork`-link probe. `exec.c`'s
  `PHP_MINIT_FUNCTION(exec)` (`cmd_max_len`, computed via
  `sysconf(_SC_ARG_MAX)`) was deliberately left untouched, since
  `escapeshellcmd()`/`escapeshellarg()` (kept, non-process functions)
  read the same `cmd_max_len` value — removing it would have silently
  changed retained behavior outside this stage's scope. `mail()` was
  excluded entirely (no working implementation is possible on this
  target regardless of the switch), while `php_mail()` itself stays,
  since `error_log()`'s mail destination calls it directly; its body now
  returns false immediately after the existing `mail.log` audit instead
  of ever reaching `popen()`. **Result: `libphp.a` shrank from 6,585,700
  to 6,561,280 bytes; the firmware image continues to fit within FLASH
  and RAM (no overflow diagnostic at all, confirmed by an explicit
  search of the full build log).** The unique unresolved-symbol list
  fell from 41 to 30 — the 11 symbols removed
  (`_execve`/`_fork`/`_wait`/`waitpid`/`pipe`/`dup2`/`execl`/`execle`/
  `execvp`/`popen`/`pclose`) are exactly the process-spawning primitives
  this stage targeted, confirmed a strict subset with nothing new
  appearing. Every one of the 30 remaining symbols was traced to its
  calling object/function; `dup`/`getdtablesize` were confirmed to come
  from `ext/standard/php_fopen_wrapper.c`'s `php://fd` wrapper (a
  retained, non-process feature), not the process family, per the
  review's own instruction to verify rather than assume. No process
  syscall stub was added; no PHP function was left registered as an
  always-false stub. Firmware link still fails (expected, smaller set);
  no ELF/UF2 was produced; the linker map was preserved. See
  `reviews/042-exclude-external-process.md`.
- Stage 43: an independent review
  (`reviews/043-codex-review-external-process-exclusion.md`) accepted the
  Stage 42 external-process exclusion and directed implementing a small,
  explicit Pico platform compatibility layer for the 30 remaining
  undefined symbols, with the immediate goal of producing the first
  firmware ELF and UF2: every operation must either provide meaningful
  bare-metal behavior or fail with an accurate return value and `errno`,
  never a fabricated success.
- Stage 44 added `platform/pico/posix_shims.c` (new file, ~30 functions)
  to the `microphp` CMake target — **zero `php-src` patch was needed**;
  every remaining symbol was resolvable entirely from the platform
  layer, confirmed by checking `git -C php-src status --porcelain` (the
  real pinned submodule) stayed empty throughout. Investigated every
  symbol's exact prototype (from this toolchain's own newlib headers),
  every real caller in the retained build, and why each is genuinely
  undefined rather than a `--gc-sections` gap. Two symbols
  (`php_sys_readlink`, `VCWD_UTIME`) turned out not to be real POSIX
  names at all: they are `Zend/zend_virtual_cwd.h` macros
  (`#ifdef HAVE_SYMLINK`/`#ifdef HAVE_UTIME`) that are simply undefined
  on this target, so their call sites compile as implicit calls to
  literal functions of those names — resolved by implementing real
  functions with those exact names in the platform layer, with no
  `php-src` change. Implemented: a single fixed virtual process identity
  (UID/GID 0 — an accurate description of bare metal's real, unmediated
  privilege level, not a fabricated elevation — hostname "microphp";
  `getuid`/`getgid`/`getppid`/`getgroups`/`gethostname`/`getpwuid`/
  `getpwnam`/`getgrnam`/`getpwnam_r`/`getpwuid_r` all agree); a
  root-only virtual CWD (`chdir("/")`/`getcwd()` succeed, everything
  else fails `ENOENT`); every filesystem mutation/metadata operation
  (`chmod`/`chown`/`mkdir`/`rmdir`/`lstat`/`_stat`/`_link`/`_unlink`/
  `php_sys_readlink`/`VCWD_UTIME`) honestly fails `ENOENT` (no mounted
  filesystem exists, a known and documented gap versus the CWD group:
  `stat("/")` also fails); `dup`/`fsync`/`ftruncate` fail `EBADF`/
  `ENOSYS`; `getdtablesize` returns a fixed constant (never fails, by
  POSIX contract); `select` fails `ENOSYS` (no I/O multiplexer exists);
  `sleep` is a **real** implementation using the Pico SDK's hardware
  timer (`sleep_ms()`); `sysconf` implements only `_SC_ARG_MAX`
  (returning `4096`, the same constant `exec.c`'s own fallback already
  used, preserving `escapeshellcmd()`/`escapeshellarg()`'s shared length
  bound untouched since Stage 42); `umask` is a real, stateful
  implementation (POSIX `umask()` never fails). Allocation-free
  throughout. **Result: the Pico firmware link succeeds for the first
  time in this project's history.** `microphp.elf`, `.uf2`, `.bin`, and
  `.hex` are all produced; `arm-none-eabi-nm -u` on the final ELF reports
  zero unresolved symbols. FLASH usage: 2,693,324 of 4,194,304 bytes
  (64.2%, 1,500,980 bytes free). Main-bank RAM usage: 104,852 of 524,288
  bytes (20.0%, 419,436 bytes free); the RP2350's per-core stack lives in
  a separate scratch-RAM region outside the main bank, standard
  unmodified Pico SDK behavior. No PHP feature was changed; no process
  syscall stub was reintroduced; no filesystem, networking, or threading
  was added. PHP initialization, source execution, and device execution
  remain unverified — this stage's boundary is ELF/UF2 creation only. See
  `reviews/044-pico-posix-compat-layer.md`.
- Stage 45: an independent review
  (`reviews/045-codex-review-pico-compat-layer.md`) accepted the Stage 44
  firmware-link milestone and directed moving to startup hardening and
  real Pico 2 W runtime validation. **Real hardware was connected and
  tested for the first time in this project's history.** The Stage 44
  UF2 was flashed to a positively identified Pico 2 W (application USB
  `2e8a:0009 Raspberry Pi Pico`, BOOTSEL `2e8a:000f`, serial
  `74CBADE893B9FB1E`); the board accepted the firmware and enumerated USB
  CDC successfully. Serial captured continuously across a power cycle
  showed exactly one line — `MicroPHP: initializing PHP (embed SAPI)...`
  — with nothing further (no init-success/failure, evaluation, shutdown,
  or halted-loop line, and no reboot loop), localizing the first runtime
  blocker inside `php_embed_init()` without yet distinguishing a hang,
  silent fault, bailout, or allocator exhaustion. Directed: audit the
  retained startup path for filesystem/environment assumptions,
  explicitly disable php.ini discovery via the embed SAPI's supported
  configuration field, expand the test script to a deterministic
  multi-check program ending in a unique `MICROPHP_RUNTIME_OK` marker,
  and add flushed phase markers at the narrowest practical startup
  sub-stages.
- Stage 46 audited the retained path from `main()` through
  `php_embed_shutdown()` by reading `sapi/embed/php_embed.c` and
  `main/main.c`'s `php_module_startup()` directly. Confirmed
  `zend_signal_startup()` is a no-op macro on this target
  (`ZEND_SIGNALS` is undefined) and identified `php_init_config()`
  (`main/php_ini.c`) as the one step that would otherwise probe multiple
  php.ini search paths via `stat()`/`fopen()` — each already failing
  honestly via `platform/pico/posix_shims.c`, but unnecessary, misleading
  work on a target that will never have a real ini file. Set
  `php_embed_module.php_ini_ignore = 1` in `platform/pico/main_php.c`
  before `php_embed_init()` (the supported configuration field,
  confirmed read at three points in `php_ini.c`) rather than relying on
  that failure path. Added `patches/019-embed-startup-phase-markers.patch`
  (nineteenth patch, `php-src`): temporary, explicitly-labeled diagnostic
  phase markers (flushed `printf`s) around every internal step of
  `php_embed_init()`/`php_embed_shutdown()` and `php_module_startup()`
  (signal startup, `sapi_startup()`, `sapi_activate()`, `zend_startup()`,
  `php_init_config()`, `zend_startup_modules()`, `zend_post_startup()`,
  RINIT, and each of RSHUTDOWN/MSHUTDOWN/SSHUTDOWN). Expanded the
  embedded test script (arithmetic, string functions, arrays, a named
  function call, a closure with a loop) to print one
  `MICROPHP_CHECK_OK`/`MICROPHP_CHECK_FAILED` line per check and end with
  exactly one of `MICROPHP_RUNTIME_OK` or `MICROPHP_RUNTIME_FAILED`.
  Rebuilt from a clean pipeline: all nineteen patches apply, `libphp.a`
  builds, the firmware links, all four outputs regenerate, zero
  unresolved symbols remain, and FLASH/RAM headroom is essentially
  unchanged (64.3%/20.0% used). **No new firmware was flashed this
  stage**: the connected Pico 2 W is in application-USB mode running the
  prior (uninstrumented) firmware, not BOOTSEL mode, and entering BOOTSEL
  requires a physical button press this stage cannot perform remotely.
  A bounded, read-only `sudo` serial capture of the currently-running
  firmware observed zero bytes across 8 seconds, independently
  corroborating reviews/045's own transcript (a working firmware reaching
  its halted-loop fallback reprints every 5 seconds, so silence confirms
  it is still parked at the same point). The exact manual action needed
  to resume (BOOTSEL entry, UF2 copy, serial capture) and the host
  permission gap (the operating account lacks `dialout` group
  membership; `sudo` was used for the bounded capture instead, with no
  group/permission change applied) are recorded for whoever performs the
  next flash. See `reviews/046-pico-runtime-startup-audit.md`.
- Stage 47: an independent review
  (`reviews/047-codex-review-runtime-instrumentation.md`) accepted the
  Stage 46 markers and reported flashing the instrumented firmware to
  the same positively identified Pico 2 W. The captured serial
  transcript reached `MINIT: sapi_activate done.`, `MINIT: zend_startup
  (engine core) done.`, and `MINIT: php_init_config (ini) done.`, then
  stopped with no later marker and no reboot loop — proving signal/SAPI
  startup, the Zend engine core, and php.ini suppression all complete,
  and localizing the hang to somewhere inside `zend_startup_modules()`
  (which runs every registered extension's MINIT in turn), before it
  returns. Directed instrumenting the one common function every
  extension's MINIT passes through, rather than patching `ext/date`,
  `ext/pcre`, `ext/hash`, `ext/json`, `ext/random`, `ext/reflection`,
  `ext/spl`, `ext/standard`, and `ext/uri` separately.
- Stage 48 read `Zend/zend_API.c`'s `zend_startup_modules()`/
  `zend_startup_module_ex()` directly and confirmed this PHP 8.5 tree's
  dependency check does **not** recursively call
  `zend_startup_module_ex()` on a module's dependencies (unlike some
  historical PHP versions) — it only verifies
  `zend_sort_modules()`'s prior topological reordering already started
  them, so the one call site every module's real MINIT work passes
  through is exactly `module->module_startup_func(module->type,
  module->module_number)`. Added a twentieth patch,
  `patches/020-module-minit-phase-markers.patch`: a flushed marker
  naming the module immediately before that call, and the same module
  name plus `completed`/`FAILED` immediately after it returns, with
  control flow (the `FAILURE` check, the `zend_error_noreturn()` call,
  and the `EG(current_module)` reset) byte-for-byte unchanged — only the
  call's return value is now captured into a local first so it can be
  printed. Modules with no `module_startup_func` at all now also print a
  `has no MINIT, skipping` line, so the transcript accounts for every
  module in registration order. Rebuilt from a clean pipeline: all
  twenty patches apply, `libphp.a` builds with zero new warnings, the
  firmware links, all four outputs regenerate, zero unresolved symbols
  remain, and FLASH/RAM headroom is essentially unchanged (64.3%/20.0%
  used). Recorded the instrumented UF2's SHA-256
  (`b4298e5d01cb51a5f3f860c93e58104075ea59464bfed4d929a440bb4c201e18`)
  for the next flash-and-capture cycle, following this project's
  established two-role pattern for hardware stages (this session
  prepares and verifies the build; the reviewer, who has physical
  access, flashes and reports the transcript in the next review — as
  happened between Stage 46 and reviews/047). A fresh, independent
  `sudo` serial capture confirmed the currently-connected board is still
  running the prior (Stage 46) firmware, parked exactly where
  reviews/047's own transcript left it. See
  `reviews/048-module-minit-localization.md`.
- Stage 49: an independent review
  (`reviews/049-codex-review-module-minit-localization.md`) accepted the
  Stage 48 per-module MINIT markers and reported flashing the
  instrumented firmware to the Pico 2 W. The captured transcript reached
  `MINIT: module 'Core' starting...`, then the Pico SDK's own
  `pico_malloc/malloc.c` panicked with `Out of memory` — replacing the
  "startup hang" hypothesis with a concrete allocator exhaustion during
  the `Core` extension's MINIT. Traced Core's MINIT to
  `zend_register_default_classes()` (nine sub-registrations:
  interfaces, default exception, iterator wrapper, closure, generator,
  weakref, attribute, and enum classes, plus Fiber only when enabled)
  followed by `register_class_stdClass()`, none of which the existing
  per-module marker distinguished. Directed adding finer-grained
  before/after markers around each of those ten calls plus
  allocation-safe heap telemetry (current heap position and remaining
  distance to the Pico SDK's stack-limit boundary at each substep) to
  identify the exact responsible registration call and whether
  exhaustion is cumulative or a single oversized request.
- Stage 50 read `pico_malloc/malloc.c` and confirmed
  `malloc`/`calloc`/`realloc`/`free` are already wrapped (via
  `--wrap=malloc` etc., declared by the Pico SDK's own `pico_malloc`
  CMake target) to add its `check_alloc()` "would return NULL, or would
  cross `__StackLimit`" panic check, so those symbols cannot be
  intercepted a second time; `_sbrk()` (`pico_clib_interface/
  newlib_interface.c`), the one lower-level primitive every allocator
  path funnels through when replenishing its free list, is wrapped
  instead — nothing in the Pico SDK or this project already claims it.
  Added a twenty-first patch,
  `patches/021-core-minit-heap-markers.patch`: before/after markers
  around each of Core's ten registration calls
  (`Zend/zend_default_classes.c`/`Zend/zend_builtin_functions.c`),
  each paired with a call into new, allocation-free heap telemetry
  (`platform/pico/heap_probe.c`, wrapping `_sbrk()` via a new
  `--wrap=_sbrk` link option) that reports the current heap high-water
  mark and remaining distance to `__StackLimit` via a non-allocating
  `_sbrk(0)` query — documented as recursion-safe because the wrap
  function itself only updates fixed-size static counters (no `printf`,
  no allocation), and the only function that prints is called
  exclusively from ordinary code between registration substeps, never
  from inside an allocator. Rebuilt from a clean pipeline: all
  twenty-one patches apply, `libphp.a` builds with zero new warnings,
  the firmware links, all four outputs regenerate, zero unresolved
  symbols remain, and FLASH/RAM headroom is essentially unchanged
  (64.3%/20.0% used). Recorded the instrumented UF2's SHA-256
  (`2bbf88655fe570b013aa7db88c7f7d106dacf6f2a4497e7001d4ee0f632a9c59`)
  and the exact flash-and-capture steps for the next hardware
  verification cycle, following this project's established two-role
  pattern for hardware stages. See
  `reviews/050-core-minit-heap-localization.md`.
- Stage 51: an independent review
  (`reviews/051-codex-review-core-minit-heap-telemetry.md`) accepted
  Stage 50's Core-substep markers and `_sbrk` telemetry as correctly
  designed and linked, but found a blocking observability gap before
  hardware acceptance: `__wrap__sbrk()` records a failing call's data
  into static variables, but `pico_malloc/malloc.c`'s `check_alloc()`
  panics immediately once the underlying allocator returns `NULL` —
  execution never returns to print those variables from a later
  checkpoint. Directed enabling the Pico SDK's own `PICO_DEBUG_MALLOC`
  path instead of a second malloc wrapper, so the failing allocation's
  kind and requested byte count print *before* the panic, and directed
  correcting Stage 50's own review file, which had incorrectly claimed
  this data would be visible via a later checkpoint.
- Stage 52 read `pico_malloc/malloc.c`'s debug-print branches (gated
  only on `PICO_DEBUG_MALLOC` for the failure case, unconditional on any
  low-water threshold) and `pico_malloc/CMakeLists.txt` (confirming
  `pico_malloc` is an `INTERFACE` library, so `malloc.c` compiles as
  part of the `microphp` target itself with `microphp`'s own compile
  definitions — no SDK vendor file needed changing). Enabled
  `PICO_DEBUG_MALLOC=1` and `PICO_DEBUG_MALLOC_LOW_WATER=0x20078000`
  (32 KB below this board's known `__StackLimit` of `0x20080000`) via
  `platform/pico/CMakeLists.txt` alone — **no `php-src` patch was
  needed this stage**; Stage 50's `patches/021` markers and
  `platform/pico/heap_probe.c`'s `_sbrk` telemetry were kept unchanged.
  Documented why the newly enabled `printf` calls inside
  `malloc`/`calloc`/`realloc`'s wrappers cannot recurse in this specific
  boot phase (stdout's buffer is already established by dozens of
  earlier, successful phase-marker prints; `microphp` does not link
  `pico_multicore`, so pico_malloc's mutex compiles to a no-op here,
  removing any deadlock concern). Corrected
  `reviews/050-core-minit-heap-localization.md`'s incorrect claim about
  post-failure counter visibility. Rebuilt from a clean pipeline: all
  twenty-one patches apply, the firmware links, all four outputs
  regenerate, zero unresolved symbols remain (confirmed
  `__wrap__sbrk`/`microphp_heap_report` still present in the final ELF
  alongside `__wrap_malloc`), and FLASH/RAM headroom is essentially
  unchanged (64.3%/20.0% used). Recorded the new UF2's SHA-256
  (`c852dfc7d01d275a10f476eea2e943d6cad673fe37c2eb8265694f5b9fcab7ad`)
  and the exact flash-and-capture steps for the next hardware
  verification cycle. See
  `reviews/052-core-minit-malloc-debug-telemetry.md`.
- Stage 53/54: two independent reviews
  (`reviews/053-codex-review-malloc-debug-telemetry.md`,
  `reviews/054-codex-review-hardware-core-oom.md`) accepted Stage 52's
  malloc-debug telemetry for hardware flashing, then reported the
  captured transcript: cumulative heap exhaustion during
  `zend_register_default_exception()`, ending with an ordinary 88-byte
  `malloc` failing after hundreds of small successful allocations — not
  a single oversized request. Critically, the same transcript showed
  **392,796 bytes were already consumed by the time
  `zend_register_default_classes()` began**, leaving only 28,672 bytes
  for all nine of Core's registration calls. Narrowing further within
  exception registration alone would not make startup fit; directed
  quantifying the pre-Core consumption instead, via coarse checkpoints
  throughout `php_module_startup()` and per-extension registration
  (not MINIT) telemetry.
- Stage 55 found the internal-extension registration path is
  `php_register_internal_extensions_func` (a function pointer) →
  `main/internal_functions.c`'s generated `php_register_internal_extensions()`
  → `php_register_extensions(php_builtin_extensions, EXTCOUNT)` →
  `zend_register_internal_module()` once per entry — and, rather than
  patch the auto-generated `internal_functions.c` (or its tracked
  `.in` template), instrumented `php_register_extensions()` itself
  (`main/main.c`, already home to prior phase markers), the one common
  function every internal extension's *registration* (metadata/
  function-table setup, distinct from and prior to that module's own
  MINIT) passes through regardless of caller. Added a twenty-second
  patch, `patches/022-pre-core-heap-markers.patch`: a before/after heap
  report naming each of `date`/`pcre`/`hash`/`json`/`random`/
  `reflection`/`standard`/`spl`/`uri` individually, plus seven coarse
  `php_module_startup()` checkpoints (before/after `zend_startup()`,
  after main-symbol/binary init, after ini-entry registration, after
  stream-wrapper/auto-global/content-type init, before/after
  `php_register_internal_extensions_func()`, before
  `zend_startup_modules()`). Raised
  `platform/pico/CMakeLists.txt`'s `PICO_DEBUG_MALLOC_LOW_WATER` from
  32 KB below `__StackLimit` to `__StackLimit` itself, since the heap
  was already shown operating within a few tens of KB of that boundary
  from early in startup — the previous threshold printed almost every
  successful allocation throughout Core's registration, which would
  have buried these new coarse checkpoints in noise; the unconditional
  failure-path print is unaffected by this change. Rebuilt from a clean
  pipeline: all twenty-two patches apply, `main/main.c` compiles with
  zero new warnings, the firmware links, all four outputs regenerate,
  zero unresolved symbols remain, and FLASH/RAM headroom is essentially
  unchanged (64.3%/20.0% used). Recorded the instrumented UF2's SHA-256
  (`e2adf5f317f69f8cddf8125a9f86cb2bcd0f465ee2e0bdc2bd8aa89493a3e210`)
  and the exact flash-and-capture steps for the next hardware
  verification cycle. See
  `reviews/055-pre-core-heap-accounting.md`.
- Stage 56/57: two independent reviews
  (`reviews/056-codex-review-pre-core-heap-accounting.md`,
  `reviews/057-codex-review-pre-core-hardware-accounting.md`) accepted
  Stage 55's instrumentation for hardware flashing, then reported the
  captured measurement table: the 392,796-byte pre-Core high-water mark
  reconciled exactly across checkpoints, with three dominant growth
  intervals — `zend_startup()` (151,552 bytes), a bundled "config and
  ini-entry registration" interval (147,456 bytes, including one single
  69,632-byte `_sbrk` request whose origin among its three sub-calls
  could not be attributed), and internal extension registration
  culminating in `standard` (86,016 bytes; every other extension showed
  a zero `_sbrk` delta, which the review cautioned does not prove zero
  cost). Directed splitting the ini interval into independently measured
  checkpoints and building an explicit A/B experiment to measure
  `ext/standard`'s recoverable heap, without implementing any exclusion
  yet.
- Stage 58 split the bundled ini interval into three checkpoints
  (`main/main.c`, after `php_init_config()`, after
  `zend_register_ini_entries_ex()`, after
  `zend_register_standard_ini_entries()`) and added a reversible,
  off-by-default diagnostic (`MICROPHP_DIAG_SKIP_STANDARD_FUNCTIONS`,
  enabled via a new empty-by-default `MICROPHP_DIAG_CFLAGS` hook in
  `scripts/build.sh`) that skips `ext/standard`'s ~700-entry
  function-table registration entirely via
  `Zend/zend_API.c`'s existing `if (module->functions && ...)` guard —
  confirmed a real, complete skip, not partial. Confirmed via direct
  source inspection that both `strtoupper()` and `count()` (the current
  test script's two non-trivial checks) are implemented in
  `ext/standard`, and that eighteen core files (`Zend/zend_system_id.c`;
  `main/main.c`, `main/fopen_wrappers.c`, `main/network.c`,
  `main/output.c`, `main/php_ini.c`, `main/php_variables.c`,
  `main/snprintf.c`, `main/spprintf.c`; every file in `main/streams/`)
  depend on `ext/standard`'s internal C APIs directly by symbol name —
  unaffected by this diagnostic, since C calls never go through the PHP
  function table the diagnostic skips. Added a twenty-third patch,
  `patches/023-ini-split-and-standard-diag.patch`. Rebuilt both the
  normal (diagnostic-off) baseline and the diagnostic-enabled candidate
  from a clean pipeline: all twenty-three patches apply, both variants
  compile with zero new warnings, link with zero unresolved symbols, and
  show no FLASH/RAM overflow. Recorded the diagnostic candidate UF2's
  SHA-256
  (`b89e67521568a8d761d2d17b82c5fc48a4d6c1b0d3be1db3a42056e2cbbf7fef`)
  and the exact flash-and-capture steps for the next hardware
  verification cycle — per reviews/057's own guidance, only this one
  candidate is prepared for flashing, no exclusion is implemented yet.
  See `reviews/058-ini-and-standard-ab-experiments.md`.
- Stage 59/60: two independent reviews
  (`reviews/059-codex-review-ini-standard-ab.md`,
  `reviews/060-codex-review-standard-ab-hardware.md`) accepted Stage 58's
  ini split and standard A/B diagnostic for hardware flashing, then
  reported the captured transcript: the ini interval attributes as PHP
  core ini entries (77,824 bytes, including a 69,632-byte `_sbrk`
  request) plus Zend ini entries (another 69,632-byte `_sbrk` request);
  `php_init_config()` itself is not responsible. With `ext/standard`'s
  function table skipped, the diagnostic recovered exactly 86,016 bytes
  and 21 fewer `_sbrk` calls, leaving 114,688 bytes at Core MINIT entry —
  enough for **every** Core registration to complete (ending with 45,056
  bytes free) — before the transcript reached `MINIT: module 'date'
  starting...` with no completion marker, the next runtime boundary.
  Directed heap reports around every module's MINIT (not only Core's),
  a reversible, dependency-verified date-omission diagnostic, and
  replacing the all-or-nothing standard skip with a curated function
  table.
- Stage 61 verified `date`'s omission is safe by grepping every retained
  extension for a declared dependency on it (only `ext/soap`, not built
  here, declares one) and by reading `ext/date/php_date.c` directly:
  its `PHP_GINIT_FUNCTION(date)` only sets three globals to values they
  already hold by static zero-initialization, and `guess_timezone()`
  (reached by `php_format_date()`, which `main/main.c`,
  `ext/standard/mail.c`, and `ext/standard/head.c` all call directly by
  symbol regardless of module registration) falls back to the literal
  `"UTC"` when those globals are `NULL` — exactly the state if `date`'s
  MINIT never runs. Added a twenty-fourth patch,
  `patches/024-date-and-curated-standard-diag.patch`: heap reports
  around the one call site every module's MINIT passes through
  (`Zend/zend_API.c`); a new `MICROPHP_DIAG_SKIP_DATE_MODULE` diagnostic
  replacing the retired all-or-nothing standard skip in
  `main/main.c`'s `php_register_extensions()`; and a curated,
  two-function diagnostic table (`count()`, `strtoupper()`) swapped into
  `ext/standard/basic_functions.c`'s own `basic_functions_module`
  literal at compile time — necessarily located there, not in
  `main/main.c`, since `zif_count`/`zif_strtoupper`'s matching arginfo
  tables have `static` (internal) linkage in the generated
  `basic_functions_arginfo.h`. Unexpectedly, curating the table at
  compile time (rather than nulling it at runtime, as Stage 58's
  experiment did) let `--gc-sections` discard `ext/standard`'s ~700
  now-unreferenced function bodies, recovering 318,368 bytes of
  **FLASH** as a side benefit beyond the intended heap measurement.
  Rebuilt both the diagnostics-off baseline and the combined candidate
  (date omitted + curated standard) from a clean pipeline: all
  twenty-four patches apply, both variants compile with zero new
  warnings, link with zero unresolved symbols, and show no FLASH/RAM
  overflow; the candidate's FLASH usage fell to 56.7% (1,814,908 bytes
  free). Recorded the candidate UF2's SHA-256
  (`f99c750abff6603bc41beebefc6acc7fba01446f63be54b92c0c8ae8620caa1e`)
  and the exact flash-and-capture steps for the next hardware
  verification cycle. See
  `reviews/061-date-omission-and-curated-standard.md`.
- Stage 62/63/64: independent reviews
  (`reviews/062-codex-review-date-curated-standard.md`,
  `reviews/064-codex-review-stage-061-hardware.md`) accepted Stage 61
  for hardware validation, corrected a documentation error in its own
  review file (the embedded script's closure/loop check needs no
  `ext/standard` function at all; only `strtoupper()`/`count()` are
  used, both retained, so the candidate could reach `MICROPHP_RUNTIME_OK`
  if startup completed), and reported the real hardware transcript
  (`reviews/063-stage-061-raw-serial.log`): with `date` omitted and
  `standard`'s function table curated, `Core`, `pcre`, `hash`, `json`,
  and `random`'s MINITs all completed in turn (61,440 / 4,096 / 4,096 /
  20,480 / 12,288 bytes respectively), then `Reflection` started with
  only 12,288 bytes remaining and failed a 2,048-byte allocation —
  `MICROPHP_RUNTIME_OK` was not reached. Directed omitting Reflection's
  entire module as one isolated next diagnostic (explicitly not combined
  with removing `json`, `random`, `spl`, or `uri` in the same step),
  since the current script needs no Reflection API and trimming
  individual Reflection classes would be poor value with so little
  margin remaining.
- Stage 65 confirmed via `ext/reflection/php_reflection.c`'s own
  `reflection_module_entry` literal that the module's registered name is
  `"Reflection"` (capital R) and that it declares no dependencies
  (`STANDARD_MODULE_HEADER`, not the `_EX` variant used by modules with
  `deps`), and via `grep` that no retained extension declares a
  dependency on it. Added a twenty-fifth patch,
  `patches/025-reflection-omission-diag.patch`: a new
  `MICROPHP_DIAG_SKIP_REFLECTION_MODULE` diagnostic in `main/main.c`,
  structurally identical to the existing `MICROPHP_DIAG_SKIP_DATE_MODULE`
  block. Corrected the documentation error identified in
  `reviews/062-codex-review-date-curated-standard.md` directly in
  `reviews/061-date-omission-and-curated-standard.md`. Rebuilt both the
  diagnostics-off baseline and the combined three-flag candidate (date
  omitted + standard curated + Reflection omitted) from a clean
  pipeline: all twenty-five patches apply, both variants compile with
  zero new warnings, link with zero unresolved symbols, and show no
  FLASH/RAM overflow; the compile log confirms all three diagnostic
  macros are present in the candidate's actual compile commands.
  Recorded the candidate UF2's SHA-256
  (`2314ce0820dfa7ad2ed0d0987b32f8a5afa536e1a1cd53e06aed374371dd9354`)
  and the exact flash-and-capture steps for the next hardware
  verification cycle. See `reviews/065-reflection-omission.md`.
- Configure success is not compilation, linking, or execution success,
  but **PHP now compiles, links as a library, AND links into a complete
  Pico firmware image** — the first time in this project's history that
  every stage of the official pipeline (`scripts/build.sh php`) succeeds
  end to end. `build/php-src/.libs/libphp.a` (6,561,280 bytes, unchanged
  since Stage 42 — this milestone needed no `php-src` change at all) links
  against `platform/pico/posix_shims.c`'s ~30 platform-layer POSIX
  compatibility functions (Stage 44) to produce `microphp.elf`/`.uf2`/
  `.bin`/`.hex`, with **zero unresolved symbols** in the final image
  (confirmed via `arm-none-eabi-nm -u`). 65+ individual object files (all
  of Zend including the full VM interpreter, `ext/standard`,
  `ext/reflection`, `ext/spl`'s remaining classes, `ext/date`, `ext/pcre`,
  `ext/uri` (RFC3986 and legacy parsers only; `ext/uri/uriparser`),
  `ext/hash`, `ext/json`, `ext/random`, TSRM, and `sapi/embed`) link into
  `libphp.a` — `ext/lexbor` and `ext/uri`'s WHATWG parser (Stage 40), and
  `exec`/`system`/`passthru`/`shell_exec`/`proc_open`-family/`popen`/
  `pclose`/`mail` (Stage 42) are excluded — which then links into the
  firmware alongside `platform/pico/main_php.c` and the Pico SDK. Every
  previously-tracked cause across this project's history (see Stages 4-42
  above) has been excluded, fixed, or (for the 30 POSIX symbols) given an
  honest platform-layer implementation. **No known blocking cause
  remains for building and linking a MicroPHP firmware image.** FLASH
  usage is 64.2% (1,500,980 bytes free); main-bank RAM usage is 20.0%
  (419,436 bytes free).
- PHP compilation, library linking, and firmware linking are now all
  verified, and firmware has been flashed to and booted on a real Pico 2
  W twenty-three times (Stages 45, 47, 49, the Stage 52 build verified
  in Stage 53/54, the Stage 55 build verified in Stage 56/57, the Stage
  58 build verified in Stage 59/60, the Stage 61 build verified in
  Stage 62-64, the Stage 65 build verified in Stage 66-68, the Stage 69
  build verified in Stage 70-72, the Stage 73 build verified in Stage
  74-76, the Stage 77 build verified in Stage 78-80, the Stage 81
  build verified in Stage 82-84, the Stage 85 build verified in Stage
  86-88, the Stage 89 build verified in Stage 90-92, the Stage 93
  build verified in Stage 94-96, the Stage 97 build verified in Stage
  98-100, the Stage 101 build flashed in Stage 102-104 (inconclusive —
  see below), the Stage 105 build flashed in Stage 106-108 (also
  inconclusive), the Stage 109 build verified in Stage 110-112, which
  finally produced a decisive result, the Stage 113 build verified in
  Stage 114-116, the Stage 117 telemetry-only build verified in Stage
  118-120, and the Stage 121 build verified in Stage 122-124). The
  original `Core`
  MINIT allocator panic is resolved on real hardware, and **module
  startup now completes end to end for the first time on real
  hardware**: with `date` omitted, `ext/standard`'s function table
  curated, `Reflection` omitted, `uri`'s lifecycle reduced to a
  dependency-preserving no-op, `SPL` omitted, `ext/standard`'s bulk
  userland-symbol registration skipped, and the `file` and `dir`
  submodules' lifecycles skipped (Stage 89, confirmed on hardware to
  recover exactly the predicted 4 KiB and resolve the prior
  `user_streams` boundary — `user_streams` itself and all five URL
  stream-wrapper registrations then completed), `standard`'s MINIT
  completes, followed by `zend_startup_modules`,
  `zend_finalize_system_id`/`module_initialized`, `zend_post_startup`,
  and embed MINIT (reviews/092). Stage 93's telemetry-only
  instrumentation of `php_request_startup()` was then confirmed on
  hardware (reviews/094/096, using a newly installed USB-capable
  picotool to load the UF2): `zend_interned_strings_activate()` and
  `php_output_activate()` both completed with zero heap-page growth,
  narrowing the boundary to `zend_activate()` itself — a compound phase
  running `gc_reset()`, `init_compiler()`, `init_executor()`,
  `startup_scanner()`, an optional map-pointer clearing block,
  `zend_reset_internal_run_time_cache()`, and `zend_observer_activate()`,
  none of which can be skipped since compiler/executor request state is
  required to evaluate the embedded script. Stage 97's telemetry was
  then confirmed on hardware (reviews/098/100, using USB-capable
  picotool to load the UF2 in BOOTSEL mode): `gc_reset()` completed with
  no heap-page growth, and the boundary narrowed from all of
  `zend_activate()` to one exact allocation — `init_compiler()`'s first
  statement, `CG(arena) = zend_arena_create(64 * 1024)`, fails with zero
  bytes remaining (421,800 bytes used, 44 successful `_sbrk` calls, 0
  failed before this one). `zend_arena_create()` passes its argument
  straight to `emalloc()` and can grow with a further arena block later
  when the current one fills, so 64 KiB is an initial growth quantum,
  not a hard requirement — reviews/100 directed measuring whether a
  smaller initial quantum lets `init_compiler()` proceed, explicitly
  without touching `zend_arena_create()` itself, generic arena growth,
  or the separate 32 KiB AST arena in `Zend/zend_language_scanner.c`.
  Stage 101 added `MICROPHP_DIAG_SMALL_COMPILER_ARENA`, changing only
  this one initial-arena-size argument from 64 KiB to 4 KiB when
  active, with the diagnostics-off path confirmed byte-for-byte
  unchanged (identical baseline FLASH size). Two hardware attempts
  (Stage 101 itself, reviews/102/104, and a "quiet" rebuild omitting
  the now-redundant `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
  telemetry in Stage 105, reviews/106/108) were both **inconclusive**,
  not failures: a 180-second capture ruled out a timeout, and both runs
  truncated mid-line during `microphp_heap_report()`'s own long,
  formatted `printf()`/`fflush()` call immediately before
  `init_compiler()` — proving that specific long diagnostic write is
  what fails to complete reliably at the zero-headroom boundary, not
  necessarily the 4 KiB arena allocation that follows it. Stage 109
  added `MICROPHP_DIAG_COMPACT_INIT_COMPILER_MARKERS`: a new
  `microphp_compact_marker()` helper in `platform/pico/heap_probe.c`
  that prints one short fixed-prefix line with no heap counters, no
  `_sbrk` query, and no call into `microphp_heap_report()`, used to
  replace the one unreliable "before `init_compiler()`" report and add
  short breadcrumbs after each of `init_compiler()`'s five internal
  operations (`MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`) plus a companion marker before the existing "after"
  report — confirmed by diff to contain zero removed lines in either
  edited file. This finally produced a **decisive** hardware result
  (reviews/110/112): the final complete marker was `MP:ZA:IC:B`,
  immediately followed by `malloc 4096 fai[led]`, with no `MP:IC:ARENA`
  — conclusive proof the Stage 101 4 KiB compiler arena itself cannot
  be allocated with the current persistent startup footprint, not
  merely a diagnostic-write failure. reviews/112's initial hypothesis
  — that standard's `user_streams` MINIT alone consumed the final 4 KiB
  page — was tested by Stage 113's
  `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE` and **disproved**
  on hardware (reviews/114/116): skipping `user_streams` left the final
  page free at that exact point, but standard MINIT went on to consume
  it before returning, and the compiler arena failed exactly as before.
  Stage 117 re-enabled the existing (unmodified since Stage 77)
  `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` telemetry as a
  fourteenth, purely observational flag (reviews/116/118, no source
  change) to bracket the six `php_register_url_stream_wrapper()` calls
  remaining between `user_streams` and `PHP_MINIT_FUNCTION(basic)`'s
  return. The resulting hardware transcript (reviews/120) conclusively
  identified the `"http"` URL-wrapper registration as the exact
  operation that acquires the final page (`php`/`file`/`data` left
  `sbrk_calls=43` unchanged; `http` moved it to 44 with 0 bytes
  remaining; the later `ftp` registration made no further change).
  Stage 121 added `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`,
  skipping only the `http` URL-wrapper's register/unregister pair
  (lifecycle-symmetric, guarded by one shared macro name) while leaving
  the HTTP stream implementation itself fully compiled — this tests
  only the cost of persistent registration, not source removal. Its
  hardware run (reviews/122/124) showed the HTTP skip executed
  correctly and left the final page free at that exact point, but
  standard MINIT went on to consume it anyway: with HTTP skipped, the
  only remaining operation before `PHP_MINIT_FUNCTION(basic)` returns
  is the `ftp` URL-wrapper registration, which now crosses the
  allocator's page boundary instead (cumulative registry cost and page
  granularity, not evidence either wrapper allocates its own private
  block). Stage 125 adds `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`,
  the same lifecycle-symmetric pattern applied to `ftp`, keeping the
  HTTP skip active so the candidate now omits both network URL
  wrappers while retaining `php`, `file`, and `data`; the FTP stream
  implementation itself remains fully compiled, and the candidate
  continues to omit `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`. This
  is the next, not-yet-observed-on-hardware target — per reviews/124's
  own instruction, Stage 125 is a build-only implementation stage with
  no hardware flash. Stage 125's hardware run (reviews/126/128) showed
  both the HTTP and FTP URL-wrapper skips executing correctly, with the
  final page still free through completion of standard MINIT — but
  standard MINIT's caller went on to consume that page before
  `php_request_startup()`, an unmeasured boundary the existing markers
  could not localize. Stage 129 added `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`,
  bracketing five points between `zend_startup_modules()` and the
  existing request-entry report with allocation-free heap reports; its
  hardware run (reviews/130/132) narrowed the boundary to somewhere
  between `zend_startup_modules()`'s return and `zend_finalize_system_id()`.
  Stage 133 extended the same flag with fourteen more reports bracketing
  each of the seven intervening operations
  (`zend_startup_extensions()`, `zend_collect_module_handlers()`, the
  optional `additional_functions` registration, `zend_disable_functions()`,
  the Core module lookup, `zend_observer_post_startup()`, and
  `zend_init_internal_run_time_cache()`), also reporting whether the two
  conditional blocks' branches were taken or skipped without changing
  either condition. Its hardware run (reviews/134/136) was decisive: the
  optional `additional_functions` registration is the operation that
  acquires the page. Source inspection found the embed SAPI's
  `additional_functions` table contains exactly one entry, `dl()` — dynamic
  extension loading, unavailable and out of scope for this bare-metal
  target. Stage 137 added `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`,
  setting `php_embed_module.additional_functions` to `NULL` instead of
  the table (leaving the table and `dl()`'s own implementation fully
  compiled) and swapping out the now-purpose-complete
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` telemetry. Its hardware run
  (reviews/138/140) confirmed the omission works and recovers one page,
  but the unchanged Stage 101 4 KiB compiler arena still failed to
  allocate (`malloc 4096 failed`, `MP:IC:ARENA` absent) — a 4,096-byte
  request against exactly 4,096 reported bytes remaining cannot succeed
  once allocator bookkeeping/alignment and the strict heap/stack
  boundary are accounted for, so one *additional* 4 KiB page is still
  needed. Two independent earlier hardware transcripts
  (reviews/099, reviews/103) reproducibly identify standard's
  `user_filters` MINIT as the operation that obtains this project's
  fourth-from-last 4 KiB page; none of its PHP-visible bucket/user-filter
  functions are present in the active curated function table. Stage 141
  adds `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE`, skipping
  only `PHP_MINIT_FUNCTION(user_filters)` (replaced by one heap report)
  and guarding the matching `RSHUTDOWN` call with the same flag so it is
  never invoked without its MINIT — unlike `user_streams` (Stage 113),
  `user_filters` has a real `RSHUTDOWN` submodule call requiring this
  symmetry. Stage 141's hardware run (reviews/142/144) confirmed the
  `user_filters` skip works, recovering one page (break `0x2007e000`,
  8,192 bytes remaining, 42 `sbrk` calls) that held through the
  existing `dir` reports — but a later standard-MINIT operation
  between `dir` and the existing `user_streams` skip marker consumed
  that page before the compiler arena ran, leaving `MP:IC:ARENA`
  absent once again. reviews/144 directed a telemetry-only
  localization run rather than a new omission: Stage 145 re-enabled
  the existing `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` flag
  (`patches/028`, no new patch) for one high-volume build. Its
  hardware run (reviews/146/148) was decisive: before/after `dir`,
  `array`, and `assert` all left the break unchanged, but before
  `url_scanner_ex` was `0x2007e000`/8,192/42 and after
  `url_scanner_ex` was `0x2007f000`/4,096/43 — uniquely identifying
  `BASIC_MINIT_SUBMODULE(url_scanner_ex)` as the operation that
  obtains the page. `PHP_MINIT_FUNCTION(url_scanner_ex)` registers the
  `url_rewriter.tags`/`url_rewriter.hosts` INI entries for automatic
  URL/form rewriting (session-ID propagation); neither public function
  is in the active curated table, and the disabled session extension
  has no internal caller into it. Unlike `user_filters`,
  `url_scanner_ex` has all four lifecycle calls — MINIT, MSHUTDOWN,
  RINIT, and RSHUTDOWN — so Stage 149 adds
  `MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE`, skipping MINIT
  (replaced by one heap report) and guarding the other three call
  sites with the same flag, none invoked without the MINIT that
  registers the subsystem. Stage 149's hardware run (reviews/150/152)
  was a milestone: the omission retained the page (break `0x2007e000`,
  8,192 bytes remaining, 42 `sbrk` calls), which held all the way
  through standard MINIT, module startup, request-startup entry,
  interned-string activation, output activation, `zend_activate()`
  entry, and `gc_reset()` completion — and for the first time, every
  `init_compiler()` marker appeared in order (`MP:ZA:IC:B`,
  `MP:IC:ARENA`, `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`,
  `MP:IC:EXIT`, `MP:ZA:IC:A`), conclusively proving `init_compiler()`
  completed on real RP2350 hardware. Immediately afterward, with break
  `0x20080000` and zero bytes remaining, `init_executor()` failed:
  `malloc 262144 failed`. The review identified this as Zend's stock
  default VM-stack page (`ZEND_VM_STACK_PAGE_SLOTS` 16×1,024 32-bit
  zvals × 16 bytes = 262,144 bytes) — the first proven executor
  blocker. Stage 153 adds `MICROPHP_DIAG_SMALL_VM_STACK`, replacing
  `zend_vm_stack_init()` in `Zend/zend_execute_API.c`'s
  `init_executor()` with Zend's own existing
  `zend_vm_stack_init_ex(4 * 1024)` (a 4 KiB initial page, still a
  valid power of two, preserving the normal paged-growth mechanism),
  followed by one compact marker, `MP:IE:VMSTACK`, so hardware can
  distinguish failure of the VM-stack page itself from a later
  executor allocation. Stage 153's hardware run (reviews/154/156)
  confirmed the 4 KiB VM-stack page succeeds — `MP:IE:VMSTACK`
  appeared immediately after `zend_vm_stack_init_ex(4 * 1024)` — but
  the next event was `malloc 4096 failed`. Source inspection
  identified `zend_objects_store_init(&EG(objects_store), 1024)` as
  the exact match (`zend_object*` is 4 bytes on this 32-bit target,
  `1024 * 4 = 4,096` bytes). Stage 157 adds
  `MICROPHP_DIAG_SMALL_OBJECT_STORE`, reducing only the initial
  capacity to 64 (256 bytes) while preserving the object store's
  existing doubling-on-growth path (`zend_objects_store_put_cold()`),
  followed by one compact marker, `MP:IE:OBJSTORE`. Stage 157's
  hardware run (reviews/158/160) was another milestone: both executor
  markers appeared in order, and the transcript continued through
  `zend_activate: after init_executor` and `zend_activate: success
  exit` — proving `init_executor()` and `zend_activate()` completed in
  full. Request startup then advanced through SAPI activation, timeout
  setup, response header initialization, and output-buffer
  initialization, reaching `request RINIT: before
  php_hash_environment` before `malloc 2048 failed`. Source
  localization traced this to `zend_activate_auto_globals()`'s first
  eager auto-global (`$_GET`/`$_POST`/`$_COOKIE`) calling
  `zend_hash_update()` against the lazily-initialized
  `EG(symbol_table)` (`zend_hash_init(&EG(symbol_table), 64, ...)` in
  `init_executor()`); on this 32-bit target `HT_SIZE_EX(64,
  HT_SIZE_TO_MASK(64)) = 64 × (24 + 8) = 2,048` bytes, exactly matching
  the failure. Stage 161 adds `MICROPHP_DIAG_SMALL_SYMBOL_TABLE`,
  reducing the initial symbol-table capacity to 8 while preserving
  HashTable's existing resize-by-doubling path, plus one compact
  marker, `MP:HE:AUTOGLOBALS`, emitted right after
  `zend_activate_auto_globals()` returns in `php_hash_environment()`
  (`main/php_variables.c`) so hardware can confirm the reduced table
  survived that first auto-global registration. Stage 161's hardware
  run (reviews/162/164) reproduced the established path through
  `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, and `zend_activate: success
  exit`, and request startup again reached `request RINIT: before
  php_hash_environment` — but this time printed neither the former
  `malloc 2048 failed` panic nor the new `MP:HE:AUTOGLOBALS` marker;
  the board stopped silently inside `php_hash_environment()` for the
  rest of the 190-second capture, with the USB CDC device still
  enumerated. This proved the symbol-table reduction changed the
  former exact failure path without proving
  `zend_activate_auto_globals()` returned. Stage 165 adds
  `MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES`, a marker-only diagnostic (no
  memory reduction) bracketing `php_build_argv()`, every armed
  non-JIT auto-global callback (with the callback's own interned name
  as a marker), and `php_auto_globals_create_get()`'s array-creation
  and `EG(symbol_table)` update steps, so a future silent stop can be
  localized to one exact operation. Stage 165's hardware run
  (reviews/166/168) was decisive: the established path completed
  through `zend_activate: success exit`, and the new markers localized
  request initialization exactly — `MP:AG:G:UP:A` proved the
  initial-capacity-8 `EG(symbol_table)` completed its first real
  allocation and `$_GET`'s insertion, and `$_POST`'s callback also
  returned, but the failure occurred inside `$_COOKIE`: `malloc 48
  failed`, then a panic. Source localization traced this to
  `php_auto_globals_create_cookie()`'s `array_init()` allocating the
  empty `$_COOKIE` `HashTable` object itself (`sizeof(HashTable)` =
  48) — unnecessary on this target since there is no cookie data, and
  only happening because `$_GET`/`$_POST`/`$_COOKIE`/`$_FILES` are
  registered with hard-coded `jit = 0`, eager, even though Zend
  already supports callback-backed JIT auto globals (as
  `$_SERVER`/`$_ENV`/`$_REQUEST` already use via
  `PG(auto_globals_jit)`). Stage 169 adds
  `MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS`, changing only the `jit`
  argument of those four registrations from 0 to 1 — deferring their
  creation to first PHP-visible access via Zend's existing auto-global
  lookup rather than removing them, so a script that uses one still
  receives the normal array. Stage 169's hardware run (reviews/170/172)
  was a major milestone: the eager auto-global loop was skipped as
  intended, and **both PHP module initialization and the complete
  request-startup path now succeed on the Pico 2 W** — the transcript
  reached `PHP initialized; executing embedded script.` for the first
  time. The failure moved from PHP initialization to the first step of
  source evaluation itself: `zend_eval_string()`'s internal
  `zend_string_init()` copy of the 700-byte validation script (header
  16 bytes + 700 source bytes + NUL, rounded to 720) failed to
  allocate. Stage 173 adds `MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT`, a
  diagnostic living entirely in `platform/pico/main_php.c` (no new
  php-src patch) that substitutes a short script
  (`echo (2 + 2 === 4) ? "MICROPHP_RUNTIME_OK\n" :
  "MICROPHP_RUNTIME_FAILED\n";`, no `<?php` tag) for the full
  700-byte validation script (kept byte-for-byte in `#else`), as a
  smaller reversible staged validation step; the linked
  `MICROPHP_SCRIPT` symbol shrinks from 701 to 77 bytes. Since this
  diagnostic lives outside `php-src`, `platform/pico/CMakeLists.txt`
  now also forwards the same `MICROPHP_DIAG_CFLAGS` environment
  variable `scripts/build.sh`'s `prepare-php` stage already uses,
  via `target_compile_options`, so a single build invocation's flag
  set stays consistent across both halves of the build. Stage 173's
  hardware run (reviews/174/176) confirmed the former 720-byte
  source-copy failure was gone — the 77-byte script was selected and
  copied, proving PHP now enters its own compilation path — but a new
  failure occurred immediately after: `malloc 32768 failed`. Source
  localization traced this to `zend_compile()`'s own unconditional
  `CG(ast_arena) = zend_arena_create(1024 * 32)` in
  `Zend/zend_language_scanner.l` (a second, separate arena from the
  already-reduced 4 KiB `CG(arena)`, Stage 101), with the identical
  32 KiB call also in `zend_compile_string_to_ast()`. Stage 177 adds
  `MICROPHP_DIAG_SMALL_AST_ARENA`, reducing only the initial size of
  both to 1 KiB (Zend's normal arena-growth path is unaffected) and
  emitting one compact marker, `MP:ZC:AST`, right after
  `zend_compile()`'s AST arena succeeds. `Zend/zend_language_scanner.c`
  is not part of this — confirmed via `git -C php-src ls-files`, it is
  not tracked by php-src's own Git tree, and is instead regenerated
  fresh from the patched `.l` source by `buildconf` on every
  `prepare-php` run, so patching the `.l` file alone is sufficient.
  Stage 177's hardware run (reviews/178/180) again reproduced PHP and
  request initialization, but `malloc 1024 failed` with `MP:ZC:AST`
  absent — the new 1 KiB AST arena's own creation failed, before
  parsing. Heap evidence showed the break was `0x2007e000` (8,192
  bytes to the stack limit) before `init_compiler()`, but the existing
  4 KiB compiler-arena diagnostic's request, including allocator
  metadata, does not fit in one 4 KiB lower-level growth unit — the
  Pico heap instead grows by 8,192 bytes, consuming the final block
  before the AST arena ever runs. Stage 181 adds
  `MICROPHP_DIAG_TINY_COMPILER_ARENA`, given explicit precedence over
  `MICROPHP_DIAG_SMALL_COMPILER_ARENA` via an `#if`/`#elif`/`#else`
  chain so both flags stay active with precedence tested explicitly:
  `CG(arena)` becomes `zend_arena_create(1024)`, leaving roughly 4 KiB
  free for the AST arena and op-array work rather than shrinking the
  AST arena itself further. The existing `MP:IC:ARENA` marker is
  reused; no new marker was added. Stage 181's hardware run
  (reviews/182/184) confirmed the improvement: the 1 KiB compiler
  arena caused one 4 KiB heap growth instead of the former 8 KiB,
  leaving one 4 KiB page free after `init_compiler()` — but
  `init_executor()` then failed `malloc 4096` before `MP:IE:VMSTACK`,
  matching `MICROPHP_DIAG_SMALL_VM_STACK`'s own 4 KiB
  `zend_vm_stack_init_ex()` request exactly, since the remaining 4 KiB
  page cannot also satisfy a 4 KiB request once allocator bookkeeping
  is accounted for. Stage 185 adds `MICROPHP_DIAG_TINY_VM_STACK`,
  given the same explicit-precedence `#if`/`#elif`/`#else` treatment
  over `MICROPHP_DIAG_SMALL_VM_STACK`: `zend_vm_stack_init_ex(1 *
  1024)`, reusing the existing `MP:IE:VMSTACK` marker. Stage 185's
  hardware run (reviews/186/188) was another milestone: the 1 KiB VM
  stack worked, and execution advanced through RINIT into compilation
  of the embedded PHP script — `MP:ZC:AST` appeared, proving the 1 KiB
  AST arena succeeded. The next captured event was `malloc 32768
  failed`, but the review explicitly declined to attribute this to the
  AST arena itself (its success marker was present) and instead
  identified three remaining broad steps inside `zend_compile()`
  (`Zend/zend_language_scanner.l`) the existing markers could not
  distinguish: `zendparse()`, op-array initialization, and
  `zend_compile_top_stmt(CG(ast))`. Stage 189 adds
  `MICROPHP_DIAG_COMPILE_BOUNDARY_MARKERS`, a marker-only diagnostic
  (no memory-size change) bracketing all three with six allocation-free
  compact markers (`MP:ZC:PARSE:B`/`:A`, `MP:ZC:OPARR:B`/`:A`,
  `MP:ZC:STMT:B`/`:A`), so the next hardware capture can localize
  exactly which interval requests 32 KiB before any further size
  reduction is proposed. Stage 189's hardware run (reviews/190/192)
  localized it further: the marker sequence reached `MP:ZC:PARSE:B`/`:A`,
  `MP:ZC:OPARR:B`/`:A`, and `MP:ZC:STMT:B`, but `malloc 32768 failed`
  before `MP:ZC:STMT:A` — parsing and op-array initialization
  completed, and the failing allocation is inside
  `zend_compile_top_stmt()`'s own `zend_compile_stmt(ast)` call. Source
  inspection found the 77-byte script's single echo statement
  dispatches to `zend_compile_echo()`, whose `zend_compile_expr()` and
  `zend_emit_op()` calls the existing markers still couldn't
  distinguish. Stage 193 adds `MICROPHP_DIAG_STMT_COMPILE_MARKERS`,
  five more allocation-free markers (`MP:CTS:STMT:B`/`:A` bracketing
  the ordinary-statement dispatch itself, `MP:CE:EXPR:B`/`:A` around
  `zend_compile_expr()`, and `MP:CE:EMIT:A` after `zend_emit_op()`) to
  narrow the 32 KiB request to one of those steps before proposing
  another reduction. Stage 193's hardware run (reviews/194/197,
  needing a repeat capture after an incomplete first attempt) narrowed
  it further: `MP:ZC:STMT:B`, `MP:CTS:STMT:B`, and `MP:CE:EXPR:B` all
  appeared, but `malloc 32768 failed` occurred inside
  `zend_compile_echo()`'s own `zend_compile_expr()` call, before
  `MP:CE:EXPR:A`. The 77-byte script's echo operand is a ternary
  expression, so `zend_compile_expr_inner()` dispatches to
  `zend_compile_conditional()`, whose four broad steps (condition,
  conditional jump, true arm, false arm) the existing markers still
  couldn't distinguish. Stage 198 adds
  `MICROPHP_DIAG_EXPR_COMPILE_MARKERS`: a depth-guarded marker pair
  (`MP:CEX:B`/`:A`) around `zend_compile_expr()`'s own
  `zend_compile_expr_inner()` call (limited to the outermost
  invocation, since the function recurses for every sub-expression),
  plus five markers in `zend_compile_conditional()`
  (`MP:CC:B` on entry, then `MP:CC:COND:A`, `MP:CC:JMPZ:A`,
  `MP:CC:TRUE:A`, and `MP:CC:FALSE:A`). `ZEND_CHECK_STACK_LIMIT` was
  confirmed `#undef`'d for this target, so no stack-limit marker was
  needed. Stage 198's hardware run (reviews/199/202, again needing a
  repeat capture) narrowed it further: `MP:CC:B`, `MP:CC:COND:A`,
  `MP:CC:JMPZ:A`, and `MP:CC:TRUE:A` all appeared — condition, initial
  jump, and true arm all compiled — but `malloc 32768 failed` before
  `MP:CC:FALSE:A`. Source inspection found four operations in that
  interval (the true-arm `zend_emit_op_tmp()`, `zend_emit_jump()`,
  `zend_update_jump_target_to_next()`, and the false-arm
  `zend_compile_expr()`) the existing markers couldn't distinguish.
  Stage 203 adds `MICROPHP_DIAG_CONDITIONAL_STEP_MARKERS`, four more
  markers (`MP:CC:TRUEOP:A`, `MP:CC:JMP:A`, `MP:CC:TARGET:A`, and
  `MP:CC:FALSE:B` immediately before the existing `MP:CC:FALSE:A`) to
  isolate exactly which of the four requests 32 KiB before any size
  change is proposed. Stage 203's hardware run (reviews/204/206, again
  needing a repeat capture) narrowed it further: `MP:CC:TRUE:A`
  appeared, but `MP:CC:TRUEOP:A` did not — the true-arm
  `zend_emit_op_tmp(result, ZEND_QM_ASSIGN, &true_node, NULL)` call
  itself did not return before `malloc 32768 failed`. Source
  inspection found that function begins with `get_next_op()`, which
  can grow the opcode array through `erealloc()` when the array has
  filled its current allocation — but the trace did not yet prove that
  growth is the failing allocation. Stage 207 adds
  `MICROPHP_DIAG_OPARRAY_GROWTH_MARKERS`: in `get_next_op()`, markers
  bracketing the `erealloc()` call only when its growth branch is
  taken (`MP:GNO:GROW:B`/`:A`); in `zend_emit_op_tmp()`, four markers
  scoped to `opcode == ZEND_QM_ASSIGN` only (`MP:EOT:B` before
  `get_next_op()`, `MP:EOT:GETOP:A` after it, `MP:EOT:OPERANDS:A`
  after operand assignment, and `MP:EOT:A` before return) so the next
  hardware capture can confirm or rule out the opcode-array growth
  specifically, and otherwise localize the failure within this
  function's remaining steps. Stage 207's own hardware run
  (reviews/208/212) hit a transport problem rather than a decisive
  result: three DTR-enabled captures all stopped around 22.2 KiB,
  before any allocation-failure message or the later `MP:EOT:*`
  markers — one capture's 108 verbose `HEAP[...]` lines alone occupied
  20,186 of 22,188 bytes, a plausible cause of losing the final serial
  bytes. Stage 213 (no new patch) responded with a quiet
  thirty-flag hardware candidate, removing only the two output-only
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` flags (reported
  incidental loss of the `MP:ZA:IC:B`/`MP:ZA:IC:A` compact markers,
  nested inside the latter flag's own `#ifdef`) while keeping every
  allocation size and all six Stage 207 markers. Its hardware run
  (reviews/214/217, again needing a repeat capture) succeeded in
  reaching further: `MP:EOT:GETOP:A` appeared — `get_next_op()`
  returned — and `MP:GNO:GROW:B` did not, ruling out opcode-array
  growth, but `malloc 32768 failed` before `MP:EOT:OPERANDS:A`. Source
  inspection found the true-arm `SET_NODE(opline->op1, op1)` call
  (operand 1 being the string literal `&true_node`) is the remaining
  candidate: `SET_NODE` calls `zend_add_literal()` for a constant
  operand, which can grow the literal array via `erealloc()` and then
  calls `zend_insert_literal()`, which calls
  `zval_make_interned_string()` for a string zval — plausible but not
  proven. Stage 218 adds `MICROPHP_DIAG_LITERAL_MARKERS`: markers
  around that `SET_NODE` call recording whether `op1->op_type ==
  IS_CONST`, around `zend_add_literal()`'s conditional `erealloc()`
  and its `zend_insert_literal()` call, and around
  `zend_insert_literal()`'s `zval_make_interned_string()` call, only
  when its string branch is taken. This is the next,
  not-yet-observed-on-hardware target — per reviews/217's own
  instruction, Stage 218 is a build-only implementation stage with no
  hardware flash (the hardware candidate this stage's report
  documents keeps Stage 213's quiet thirty-flag profile, plus this one
  new flag, for thirty-one total). The pre-Core heap picture remains
  fully reconciled (`zend_startup()` 151,552 bytes; PHP-core plus Zend
  ini-entry registration 147,456 bytes; internal extension
  registration culminating in `standard` 86,016 bytes, now curated).
  Source execution and a validated device interaction model remain
  unverified. Stage 218's own hardware run
  (reviews/220/221, a complete 15,847-byte capture) was accepted:
  `MP:EOT:GETOP:A`, `MP:EOT:OP1:B`, `MP:EOT:OP1:CONST`, `MP:AL:INS:B`,
  and `MP:IL:STR:B` all appeared, then the same `malloc 32768 failed`
  panic, with no earlier `MP:AL:GROW:B` in the failing insertion —
  ruling literal-array growth out for this run and narrowing the
  failure to somewhere inside `zval_make_interned_string()`, entered
  but not returned. Source inspection found that function's request
  path, `zend_new_interned_string_request()` in `Zend/zend_string.c`,
  checks the permanent and request intern tables, may copy a
  multiply-referenced string, then calls `zend_add_interned_string()`,
  which calls `zend_hash_add_new()`; the request intern table's
  lazily-allocated, 1024-entry initial capacity is a plausible but
  unproven explanation. Stage 222 adds
  `MICROPHP_DIAG_STRING_INTERNING_MARKERS`: an entry marker and
  hit/miss markers for both intern-table lookups in
  `zend_new_interned_string_request()` (preserving both lookups'
  existing order and early-return behavior), markers around its
  conditional string-copy branch and around its
  `zend_add_interned_string()` call, and markers bracketing
  `zend_add_interned_string()`'s own `zend_hash_add_new()` call. This
  is the next, not-yet-observed-on-hardware target — per reviews/221's
  own instruction, Stage 222 is a build-only implementation stage with
  no hardware flash (the hardware candidate this stage's report
  documents keeps Stage 218's quiet thirty-one-flag profile, plus this
  one new flag, for thirty-two total). The pre-Core heap picture
  remains fully reconciled (`zend_startup()` 151,552 bytes; PHP-core
  plus Zend ini-entry registration 147,456 bytes; internal extension
  registration culminating in `standard` 86,016 bytes, now curated).
  Source execution and a validated device interaction model remain
  unverified. reviews/223 requested a correction before hardware
  testing: `zend_add_interned_string()` is shared with the permanent
  intern table (callers pass `flags == IS_STR_PERMANENT`), so Stage
  222's original unconditional `MP:AIS:HASH:B`/`:A` markers also fired
  500+ times during permanent-table startup, before any request
  begins — risking the same USB truncation reviews/212/213 had
  already hit once. The fix guarded only the two marker calls on
  `flags == 0` (confirmed against every caller in the pinned source),
  leaving `zend_hash_add_new()` itself unconditional and unmoved. That
  corrected candidate's hardware run (reviews/225/226, a complete
  16,017-byte capture) was accepted: `MP:AIS:HASH:B` now appeared only
  once, confirming the correction worked, then `MP:NSR:ADD:B`,
  `MP:AIS:HASH:B`, and the same `malloc 32768 failed` panic — with
  both intern-table lookups missing and the optional string copy
  completing, narrowing the failure specifically to
  `zend_hash_add_new()`'s request-table insertion. Source inspection
  traced this to `zend_init_interned_strings_ht()`: the request table
  (`CG(interned_strings)`) is initialized with a 1024-entry initial
  capacity, allocated lazily on first insertion — plausible but not
  precisely accounted for, since the `malloc 32768` message may
  reflect a lower-level allocator chunk. Stage 227 adds
  `MICROPHP_DIAG_SMALL_REQUEST_INTERN_TABLE`: this project's first
  reduction (not just a marker) for this allocation, lowering only the
  request table's *initial* capacity from 1024 to 16 entries (the
  permanent table stays at 1024; the HashTable can still grow later
  via Zend's normal growth policy). This is the next,
  not-yet-observed-on-hardware target — per reviews/226's own
  instruction, Stage 227 is a build-only implementation stage with no
  hardware flash (the hardware candidate this stage's report documents
  keeps the quiet thirty-two-flag profile, plus this one new flag, for
  thirty-three total). The pre-Core heap picture remains fully
  reconciled (`zend_startup()` 151,552 bytes; PHP-core plus Zend
  ini-entry registration 147,456 bytes; internal extension
  registration culminating in `standard` 86,016 bytes, now curated).
  Source execution and a validated device interaction model remain
  unverified.
- Stage 233 inventoried all 59 patches and the known-good 33-flag
  profile (`reviews/233-patch-inventory.md`), confirming
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` (patches/032) and
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` (patches/039,
  patches/040) were both off-by-default and absent from that profile.
  Reviews/234/236 directed retiring patches/032 only, which exposed a
  more serious finding: removing just that one patch and reapplying
  the rest with `patch --fuzz=0` did not fail loudly. Patches/040
  failed outright, but patches/039 silently reapplied its
  "before/after `zend_finalize_system_id`" markers roughly 90 lines
  away from the real call, onto an unrelated
  `zend_interned_strings_switch_storage(1)` / `#if ZEND_RC_DEBUG`
  block — a clean exit code alone did not prove correct placement.
  Reviews/237 directed retiring all three together instead of
  patch-by-patch. Stage 238 moved
  `patches/032-request-startup-heap-reports.patch`,
  `patches/039-post-minit-heap-reports.patch`, and
  `patches/040-extend-post-minit-heap-reports.patch` to
  `patches/retired/` (kept, not deleted, per user preference) and
  removed their three lines from `patches/series`, leaving 56 active
  patches with the surviving numbering unchanged. `patches/041`
  originally widened patches/039's extern declaration of
  `microphp_heap_report()` in `sapi/embed/php_embed.c`; Stage 238
  rebased it to supply its own standalone declaration guarded solely
  by `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`, with no other behavior
  change. The 56-patch stack reapplies cleanly with `--fuzz=0` from
  the pinned, clean submodule, and the preprocessed `main/main.c` and
  `sapi/embed/php_embed.c` (built with the identical saved 33-flag
  profile, `gcc -E`, line directives and blank lines stripped) are
  identical between the original 59-patch and the retired 56-patch
  stack except for one inert `__LINE__`-derived literal in a
  `zend_bailout()` call site in `main.c` (the file is physically
  shorter; `sapi/embed/php_embed.c` is byte-for-byte identical). See
  `reviews/238-retire-inactive-post-minit-diagnostics.md` for the
  full build record. Do not equate this
  retirement with a general license to remove `-diag`-named patches
  without the same per-patch flag-guard and placement verification;
  see `patches/retired/README.md`.
- 59 porting patches accepted: `patches/001-configure-optional-inet-functions.patch`,
  `patches/002-zend-optional-sigsetjmp.patch`,
  `patches/003-zend-virtual-cwd-optional-dirent.patch`,
  `patches/004-disable-network-core.patch`,
  `patches/005-disable-dir-family.patch`,
  `patches/006-disable-network-sweep.patch`,
  `patches/007-fix-int32-conflict.patch`,
  `patches/008-fix-syslog-constants.patch`,
  `patches/009-exclude-opcache-no-shm.patch`,
  `patches/010-exclude-spl-directory.patch`,
  `patches/011-disable-ini-scandir.patch`,
  `patches/012-exclude-glob-wrapper.patch`,
  `patches/013-exclude-userspace-dir-ops.patch`,
  `patches/014-exclude-xp-socket.patch`,
  `patches/015-zend-alloc-system-allocator.patch`,
  `patches/016-disable-fibers.patch`,
  `patches/017-exclude-lexbor.patch`,
  `patches/018-exclude-external-process.patch`,
  `patches/019-embed-startup-phase-markers.patch`,
  `patches/020-module-minit-phase-markers.patch`,
  `patches/021-core-minit-heap-markers.patch`,
  `patches/022-pre-core-heap-markers.patch`,
  `patches/023-ini-split-and-standard-diag.patch`,
  `patches/024-date-and-curated-standard-diag.patch`,
  `patches/025-reflection-omission-diag.patch`,
  `patches/026-uri-minimal-module-diag.patch`,
  `patches/027-spl-omission-diag.patch`,
  `patches/028-standard-minit-heap-reports.patch`,
  `patches/029-skip-standard-symbols-diag.patch`,
  `patches/030-skip-standard-file-submodule-diag.patch`,
  `patches/031-skip-standard-dir-submodule-diag.patch`,
  `patches/032-request-startup-heap-reports.patch`,
  `patches/033-zend-activate-heap-reports.patch`,
  `patches/034-small-compiler-arena-diag.patch`,
  `patches/035-compact-init-compiler-markers.patch`,
  `patches/036-skip-standard-user-streams-submodule-diag.patch`,
  `patches/037-skip-standard-http-url-wrapper-diag.patch`,
  `patches/038-skip-standard-ftp-url-wrapper-diag.patch`,
  `patches/039-post-minit-heap-reports.patch`,
  `patches/040-extend-post-minit-heap-reports.patch`,
  `patches/041-skip-embed-dl-function.patch`,
  `patches/042-skip-standard-user-filters-submodule-diag.patch`,
  `patches/043-skip-standard-url-scanner-submodule-diag.patch`,
  `patches/044-small-vm-stack-diag.patch`,
  `patches/045-small-object-store-diag.patch`,
  `patches/046-small-symbol-table-diag.patch`,
  `patches/047-autoglobal-boundary-markers.patch`,
  `patches/048-lazy-gpcf-auto-globals-diag.patch`,
  `patches/049-small-ast-arena-diag.patch`,
  `patches/050-tiny-compiler-arena-diag.patch`,
  `patches/051-tiny-vm-stack-diag.patch`,
  `patches/052-compile-boundary-markers.patch`,
  `patches/053-stmt-compile-markers.patch`,
  `patches/054-expr-compile-markers.patch`,
  `patches/055-conditional-step-markers.patch`,
  `patches/056-oparray-growth-markers.patch`,
  `patches/057-literal-markers.patch`,
  `patches/058-string-interning-markers.patch`,
  `patches/059-small-request-intern-table.patch` (all
  forty-one temporary runtime diagnostic instrumentation, intended for
  removal once startup is validated), plus a permanent-but-diagnostic-only
  helper addition, `microphp_compact_marker()`, in
  `platform/pico/heap_probe.c` (not a php-src patch; a direct edit to
  this project's own platform file). No optional PHP features are
  promised yet.
- Wireless and filesystem integration are deferred.
- Agent execution uses OpenCode with the local Ollama model. Its configuration lives in
  `opencode.json`; `scripts/local-agent.sh` runs one bounded stage for review.
  End-to-end local stage completion is not validated yet: three integration probes
  stopped incomplete. See `reviews/000-opencode-runner.md` before starting PHP stage 001.

## Records for every porting decision

Record: stage / upstream file and symbol / first error / root cause / chosen change /
disabled functionality or shim semantics / patch dependencies / before and after commands
and exit codes / remaining failure / upgrade risk.

Unsupported operations must return a documented failure when reached. They must not
pretend to succeed. Any required PHP semantic change needs an explicit review record.

## Build reproducibility

The Docker base digest, ARM GCC, newlib, CMake, Ninja, Autoconf, Bison, re2c,
Pico SDK and picotool are pinned. Supporting Debian packages and transitive dependencies
are resolved from Debian repositories; `/opt/build-packages.lock` captures all installed
versions. This is not yet a complete historical package mirror. Preserve the validated
image with `docker image save` if exact later reconstruction is required.

## Sources

- https://github.com/php/php-src/tree/php-8.5.10
- https://github.com/raspberrypi/pico-sdk/releases/tag/2.3.1
- https://github.com/raspberrypi/picotool/releases/tag/2.3.1
- https://datasheets.raspberrypi.com/picow/pico-2-w-datasheet.pdf
