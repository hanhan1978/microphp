# Stage 008 (tasks/005) — Sweep BSD sockets across the remaining files

Date: 2026-09-07

Status: ready for user/reviewer inspection. 9 of 13 files fully compile;
2 more have their sockets cause resolved but hit a separate blocker; 3 files
deliberately deferred. Full compilation, linking, and execution remain
unverified.

## Result

Added `patches/006-disable-network-sweep.patch`. With all six accepted
patches applied:

- **Fully compile (exit 0):** `ext/standard/dns.c`, `net.c`, `file.c`,
  `ftp_fopen_wrapper.c`, `http_fopen_wrapper.c`, `proc_open.c`,
  `main/fopen_wrappers.c`, `main/php_open_temporary_file.c` (8 files).
- **Sockets cause fixed, new independent cause found:**
  `ext/opcache/ZendAccelerator.c` (now fails on missing `sys/mman.h`),
  `ext/standard/basic_functions.c` (now fails on undeclared `syslog.h`
  constants for `openlog()`/`syslog()`).
- **Deliberately deferred, untouched:** `main/fastcgi.c` (1766 lines),
  `main/streams/xp_socket.c` (982 lines), `sapi/cgi/cgi_main.c` — a single,
  tightly-coupled FastCGI/socket-stream subsystem, each individually
  comparable in size to `main/network.c` (patches/004) or larger.

## Starting point

`reviews/007-full-make-survey.md` found 13 files (beyond `main/network.c`,
already fixed) independently referencing BSD sockets. `tasks/005-disable-network-sweep.md`
scoped this stage to sweep as many as reasonably possible using the
established disable-with-explicit-failure method.

## Method

Same as `patches/004`/`005`: for each file, apply the minimal include-guard
fix, recompile, read the actual resulting error list, fix exactly what's
flagged — never guess scope from reading the source alone. This continued
to pay off: e.g. `ext/standard/dns.c` looked like it would need the same
scale of work as `main/network.c` (it's 1146 lines implementing 8 userland
DNS functions), but the empirical method showed only 3 small, already-dead
code paths needed guarding — the file's ~800-line DNS-record-lookup section
needed no changes at all, because it's already gated by the existing,
correctly-unset `HAVE_DNS_SEARCH_FUNC` autoconf check.

## Chosen change, file by file

See the patch's own commit-message-style header
(`patches/006-disable-network-sweep.patch`) for the full per-file
explanation. Summary:

- **`ext/standard/dns.c`**: guarded the `netinet/in.h`/`netdb.h` include
  (previously gated only on `!HAVE_IPV6`, now also requires
  `HAVE_SYS_SOCKET_H`). `php_gethostbyaddr()`'s non-IPv6 body,
  `gethostbynamel()`'s address-formatting loop, and `php_gethostbyname()`'s
  address-formatting tail are now guarded — all three were already
  unreachable dead code on this target (they only run when
  `php_network_gethostbyname()` succeeds, and that function, disabled in
  patches/004, always returns `NULL` here), so this is a compile-only fix
  with zero behavior change.
- **`ext/standard/net.c`**: `php_inet_ntop()` omitted entirely (not stubbed)
  since its only caller, `net_get_interfaces()`, is already excluded on
  this target (`HAVE_GETIFADDRS` unset).
- **`file.c`, `ftp_fopen_wrapper.c`, `http_fopen_wrapper.c`,
  `fopen_wrappers.c`, `main/php_open_temporary_file.c`**: include-guard-only
  fixes; none had actual BSD sockets code, just unconditional includes.
- **`ext/standard/file_arginfo.h`** (generated file, edited directly like
  `configure.ac`/`Zend.m4` in prior patches): `STREAM_SOCK_STREAM`/
  `STREAM_SOCK_DGRAM` constant registration guarded with
  `#if defined(SOCK_STREAM)`/`#if defined(SOCK_DGRAM)`, matching every
  sibling constant in the same block (`STREAM_SOCK_RAW`, `STREAM_IPPROTO_*`)
  which already had this guard — these two were the only ones upstream left
  unconditional.
- **`ext/standard/ftp_fopen_wrapper.c`**: also needed two small, unrelated,
  standard-value fallback defines to fully compile: `DT_UNKNOWN` (0,
  matching `Zend/zend_virtual_cwd.h`'s own dirent fallback value — this
  file's `d_type` field belongs to PHP's own `php_stream_dirent` struct, not
  a real `struct dirent`, so the constant is purely informational) and
  `SOCK_STREAM` (1, passed only to the already-disabled
  `php_stream_sock_open_host()`, which ignores the value and always fails
  regardless).
- **`ext/standard/proc_open.c`**: `create_socketpair()` macro gets a third
  branch, `(errno = ENOSYS, -1)`, reusing the function's own existing
  errno-based error-reporting path rather than touching
  `set_proc_descriptor_to_socket()` itself.
- **`ext/opcache/ZendAccelerator.c`**: `netdb.h` include guarded; the file
  now fails later, on `sys/mman.h` (a separate, independent cause, not
  fixed here).
- **`ext/standard/basic_functions.c`**: `netdb.h` include guarded;
  `inet_ntop()`/`inet_pton()`/`ip2long()`/`long2ip()` (`PHP_FUNCTION` bodies)
  now `RETURN_FALSE` when BSD sockets are unavailable, matching each
  function's own documented failure return. The file now fails later, on
  undeclared `syslog.h` constants (a separate, independent cause, not fixed
  here).

## Disabled functionality / shim semantics

Every disabled function/branch fails using its own real, pre-existing
error-return contract — `RETURN_FALSE`, `NULL`, `(errno = ENOSYS, -1)` — no
fabricated success or invented data. `DT_UNKNOWN`/`SOCK_STREAM` fallback
values in `ftp_fopen_wrapper.c` are inert placeholders with zero behavioral
effect (confirmed: neither value is ever observably used, since the
functions consuming them already always fail regardless of the value).

## Patch dependencies

Depends on `patches/004-disable-network-core.patch` (reuses its
`HAVE_SYS_SOCKET_H` guard convention). Independent of `patches/001`, `002`,
`003`, `005`.

## Before / after commands and exit codes

| File | Before | After |
|---|---|---|
| `ext/standard/dns.c` | exit 2, `netinet/in.h`/`netdb.h` not found | exit 0 |
| `ext/standard/net.c` | exit 2 | exit 0 |
| `ext/standard/file.c` | exit 2 | exit 0 |
| `ext/standard/ftp_fopen_wrapper.c` | exit 2 | exit 0 |
| `ext/standard/http_fopen_wrapper.c` | exit 2 | exit 0 |
| `ext/standard/proc_open.c` | exit 2, `AF_UNIX` undeclared | exit 0 |
| `main/fopen_wrappers.c` | exit 2 | exit 0 |
| `main/php_open_temporary_file.c` | exit 2, `sys/socket.h` not found | exit 0 |
| `ext/opcache/ZendAccelerator.c` | exit 2, `netdb.h` not found | exit 2, `sys/mman.h` not found (new cause) |
| `ext/standard/basic_functions.c` | exit 2, `netdb.h` not found | exit 2, `LOG_NOTICE` undeclared (new cause) |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 5 patches applied | 6 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 (unaffected; compile-time fix) |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

Two new, independent, not-yet-resolved causes surfaced (both category 3/5
from `reviews/007`): missing `sys/mman.h` (`ext/opcache/ZendAccelerator.c`,
also affects `Zend/zend_alloc.c`, `Zend/zend_fibers.c`,
`sapi/phpdbg/phpdbg*.c` per the survey) and undeclared `syslog.h` constants
(`ext/standard/basic_functions.c`'s `openlog()`/`syslog()` support).

Three files were not attempted at all: `main/fastcgi.c`,
`main/streams/xp_socket.c`, `sapi/cgi/cgi_main.c`. These form one
interdependent FastCGI/socket-stream subsystem (`cgi_main.c`'s
`--bindpath` FastCGI-listen mode calls directly into `fastcgi.c`;
`xp_socket.c` implements the `tcp://`/`udp://`/`unix://` stream transports
and defines `php_stream_socket_ops`/`php_stream_generic_socket_ops`, already
referenced as `extern` from the now-disabled `main/network.c`). Each is
individually as large as `main/network.c` or larger; resolving them
properly is left for its own dedicated future stage rather than a rushed
fit into this one.

## Upgrade risk

Same class of risk as prior patches — 11 files touched in one patch means a
future PHP version restructuring any of them increases the chance the patch
needs partial re-derivation rather than a clean re-apply. The
`ext/standard/dns.c` fix specifically depends on `php_network_gethostbyname()`
(patches/004) always returning `NULL`; if a future patch ever makes that
function functional again, `gethostbynamel()`'s and `php_gethostbyname()`'s
guarded sections would need to be un-guarded to match, or the newly-reachable
code would need real BSD sockets support added at the same time.

## Next stage

Two small, independent causes are ready to pick up next:
`sys/mman.h` (affects Zend's memory manager/fibers plus phpdbg — likely
higher-leverage than it looks) and `syslog.h` constants (affects only
`basic_functions.c`'s `openlog()`/`syslog()`). Separately, the deferred
FastCGI/socket-stream subsystem (`main/fastcgi.c`, `main/streams/xp_socket.c`,
`sapi/cgi/cgi_main.c`) needs its own dedicated stage, sized similarly to the
original `main/network.c` effort. `reviews/007-full-make-survey.md`'s
category 2 (`ext/date/lib/timelib.h`'s `int32_t`/`uint32_t` conflict,
affecting the largest number of files) remains unstarted and is likely the
next highest-leverage target overall.
