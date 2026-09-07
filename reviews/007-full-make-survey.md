# Stage 007 — Full-tree make survey

Date: 2026-09-07

Status: investigation only, no code changes. Informs the next stages.

## Result

Ran a full `make -k` (keep going past errors) across the configured PHP
tree to get the overall shape of remaining work, instead of continuing to
isolate one file at a time. First attempt used `-j4` for speed; a second,
clean `-j1` (serial) run was needed for reliable per-file error attribution,
since `-j4`'s interleaved compiler output made it look like already-fixed
files (e.g. `main/network.c`) had regressed, which a serial rerun disproved.

## Method

```
docker compose run --rm builder sh -c "cd build/php-src && make -k -j1" \
  > logs/full-make-serial.log 2>&1
```

41 distinct `.lo` targets fail (`grep -cE '^make.*Error [0-9]+'`). None of
the files fixed in prior stages regressed (`Zend/zend.lo`,
`Zend/zend_virtual_cwd.lo`, `main/network.lo`, `main/streams/plain_wrapper.lo`,
`main/php_glob.lo`, `main/php_scandir.lo`, `ext/standard/dir.lo` all still
compile).

## Findings: five independent cause categories

1. **BSD sockets** (`sys/socket.h`/`netinet/in.h`/`netdb.h`/`arpa/inet.h`/
   `AF_UNIX`/`MSG_OOB`/`SOMAXCONN`/etc.) — the largest category. The same
   root cause `patches/004-disable-network-core.patch` already resolved for
   `main/network.c` alone; 13 more files reference these independently:
   `ext/standard/dns.c`, `net.c`, `file.c`, `ftp_fopen_wrapper.c`,
   `http_fopen_wrapper.c`, `proc_open.c`, `basic_functions.c`,
   `main/fastcgi.c`, `fopen_wrappers.c`, `php_open_temporary_file.c`,
   `main/streams/xp_socket.c`, `sapi/cgi/cgi_main.c`,
   `ext/opcache/ZendAccelerator.c`.
2. **`int32_t`/`uint32_t` type conflicts** — `ext/date/lib/timelib.h:44,52`
   defines its own `int32_t`/`uint32_t` typedefs guarded by
   `#ifndef HAVE_INT32_T`/`HAVE_UINT32_T`, which are apparently unset on this
   target even though the ARM cross-compiler's own freestanding
   `<stdint.h>`/`<inttypes.h>` (which timelib.h already includes) already
   provides both correctly. This affects every file in `ext/date/lib/`,
   `ext/date/php_date.c`, and several unrelated files that transitively
   include date headers (`main/main.c`, `sapi/cli/php_cli.c`,
   `ext/standard/mail.c`, `microtime.c`, `head.c`, `http_fopen_wrapper.c`,
   `ext/opcache/zend_accelerator_module.c`,
   `main/internal_functions_cli.c`, and more). Not yet investigated why
   timelib's own `HAVE_INT32_T` check disagrees with reality — likely the
   highest-leverage single fix given how many files it touches, but
   deliberately not attempted in this stage (investigation only).
3. **`sys/mman.h` absent** — `Zend/zend_alloc.c`, `Zend/zend_fibers.c`,
   `sapi/phpdbg/phpdbg.c`, `phpdbg_list.c`, `phpdbg_watch.c`. Zend's memory
   manager and fiber implementation want `mmap`; newlib has no `sys/mman.h`
   on this target.
4. **Remaining `DIR`/`struct dirent` occurrences** beyond what
   `patches/003`/`005` already fixed: `ext/spl/spl_directory.c` (`DT_DIR`),
   `main/streams/glob_wrapper.c` and `main/streams/userspace.c`
   (`DT_UNKNOWN`), `main/php_ini.c` (already known from reviews/006,
   `invalid use of undefined type 'struct dirent'`).
5. **Signal/pthread/syslog singletons**, one or two occurrences each,
   unrelated to each other: `sapi/phpdbg/phpdbg.c` (`struct sigaction` has
   no `sa_sigaction` member — likely needs `SA_SIGINFO`/extended signal
   handling this target's newlib signal.h doesn't fully support),
   `ext/pcre/pcre2lib/pcre2_jit_compile.c` (`PTHREAD_MUTEX_INITIALIZER`,
   from PCRE2's JIT compiler's internal locking).

## Not yet investigated

Exact scope of category 2 (which files need direct fixes vs. only fail
because they transitively include `ext/date/lib/timelib.h`) and whether
fixing timelib.h's `HAVE_INT32_T` detection alone clears most of that
category's 18+ file list. Categories 3 and 5 have not been read in any
depth beyond the compiler's own error text.

## Next stage

`tasks/005-disable-network-sweep.md`: sweep category 1 (BSD sockets) across
its 13 remaining files, reusing the exact disable-with-explicit-failure
method from `patches/004`. Categories 2-5 remain for later stages.
