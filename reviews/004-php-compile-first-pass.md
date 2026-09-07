# Stage 004 (tasks/002) — First PHP compile pass

Date: 2026-09-07

Status: ready for user/reviewer inspection. First core PHP source files compile.
Full compilation, linking, and execution remain unverified.

## Result

Added `patches/003-zend-virtual-cwd-optional-dirent.patch`. With all three
accepted patches applied, `Zend/zend.c` (Zend Engine core) now compiles
cleanly for this target — the first PHP core source file to do so.
`main/network.c` still fails, but now only on the already-documented,
independent cause from `reviews/002` (missing `netinet/in.h`), not on the new
one this stage found and fixed. `php-src` remains a clean, pinned submodule.

## Starting point

Per `tasks/002-php-compile-first-pass.md`: cross-configure was fully green
(reviews/003). No compilation had been attempted. The task expected
`main/network.c`'s BSD sockets gap (reviews/002) to be the first compile
failure.

## First error / root cause

Compiling `main/network.c` directly (`make main/network.lo`) surfaced two
errors, in this order:

```
In file included from /work/build/php-src/main/php.h:408,
                 from /work/build/php-src/main/network.c:20:
/work/build/php-src/Zend/zend_virtual_cwd.h:194:9: error: unknown type name 'DIR'
  194 | CWD_API DIR *virtual_opendir(const char *pathname);
      |         ^~~
/work/build/php-src/main/network.c:55:10: fatal error: netinet/in.h: No such file or directory
```

Per the task's acceptance criteria ("If the first real error is something
else, resolve that instead"), the `DIR` error is the real first cause: it
comes from `main/php.h`, which every PHP core source file includes, not from
`network.c` itself. Confirmed by compiling `Zend/zend.c` (unrelated to
networking) directly: it hit the identical `DIR` error and nothing else.

Root cause: `Zend/zend_virtual_cwd.h` declares
`CWD_API DIR *virtual_opendir(const char *pathname);` with no guard. The rest
of the same header already guards `#include <dirent.h>` behind
`HAVE_DIRENT_H` (and provides Windows' own `DIR` via `win32/readdir.h` under
`ZEND_WIN32`) — this one declaration was left outside both guards, an
implicit upstream assumption that every non-Windows target has `dirent.h`.
This target's `HAVE_DIRENT_H` is unset (newlib has no `dirent.h`, confirmed
in stage 001's configure log).

## Chosen change

`patches/003-zend-virtual-cwd-optional-dirent.patch`, one file:

```diff
 CWD_API int virtual_rmdir(const char *pathname);
+#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)
 CWD_API DIR *virtual_opendir(const char *pathname);
+#endif
 CWD_API FILE *virtual_popen(const char *command, const char *type);
```

Scope was deliberately kept to this single declaration. A broader survey
found `DIR`/`opendir`/`readdir`/`closedir` also used unconditionally in
`Zend/zend_virtual_cwd.c` (the implementation of `virtual_opendir` itself),
`main/streams/plain_wrapper.c` (the plain-files directory stream wrapper),
`main/php_glob.c`, and `main/php_scandir.c`. None of those have been touched:
each is a separate translation unit with its own not-yet-reached compile
error, left for a later patch so this one stays a single semantic unit — the
same discipline used for `main/network.c` in stage 2. Directory listing is
out of scope until Milestone 3 (filesystem support) regardless of when each
of these is individually patched.

## Disabled functionality / shim semantics

None yet from this specific patch — it only removes a declaration that
nothing outside `Zend/zend_virtual_cwd.c` itself currently calls in a way
that reaches compilation. The actual disabling of directory-listing behavior
(making `virtual_opendir` and its callers fail explicitly rather than not
compile) is follow-on work for when `Zend/zend_virtual_cwd.c` is reached.

## Patch dependencies

None. Independent of `patches/001` and `patches/002`; listed third in
`patches/series` in discovery order.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `docker compose run --rm builder sh -c "cd build/php-src && make Zend/zend.lo"` | exit 2, "unknown type name 'DIR'" | **exit 0** (one pre-existing, unrelated upstream format-string warning) |
| `docker compose run --rm builder sh -c "cd build/php-src && make main/network.lo"` | exit 2, "unknown type name 'DIR'" then "fatal error: netinet/in.h: No such file or directory" | exit 2, only "fatal error: netinet/in.h: No such file or directory" (the already-documented reviews/002 cause) |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 (unaffected; this patch is a compile-time, not configure-time, fix) |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

`main/network.c` still cannot compile: it unconditionally uses the full BSD
sockets API (`AF_INET`, `struct sockaddr_in`, `struct in_addr`, `socklen_t`,
`inet_ntop`, `inet_pton`) that this target's newlib does not provide
(`sys/socket.h`, `netinet/in.h`, `arpa/inet.h` all absent). This is the same,
already-documented, not-yet-fixed cause from `reviews/002-disable-network-configure-requirement.md`
— unchanged by this stage, and still the next thing to resolve for
`main/network.c` specifically. Separately, `Zend/zend_virtual_cwd.c`,
`main/streams/plain_wrapper.c`, `main/php_glob.c`, and `main/php_scandir.c`
each have their own not-yet-reached `DIR`-related compile errors (see
"Chosen change" above). No attempt was made to compile the whole tree; only
two individual object files were targeted to isolate causes, per the task's
guidance to scope compile attempts narrowly.

## Upgrade risk

Same class of risk as prior patches: a future PHP version restructuring this
declaration will make the patch fail `--fuzz=0` and require re-derivation.
Additionally, if upstream ever adds a real caller of `virtual_opendir()` from
a header context reached by files unrelated to directory listing, guarding
only the declaration (without a matching stub) could shift from "not yet
compiled" to a real link-time gap sooner than expected; the current callers
(`Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`) are already known
and tracked above.

## Next stage

Two independent, already-identified compile causes remain open:
`main/network.c`'s BSD sockets gap (reviews/002) and the broader
`DIR`/`opendir`/`readdir`/`closedir` usage in `Zend/zend_virtual_cwd.c` and
its callers. Either is a valid next single-cause target. A new task file
should specify which, following the same narrow-scope, one-cause-per-patch
discipline used here.
