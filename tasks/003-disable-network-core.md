# Stage 003 (tasks): Disable main/network.c's BSD sockets dependency

Review reviews/002-disable-network-configure-requirement.md and
reviews/004-php-compile-first-pass.md before starting. Work only on this stage.

## Starting point

`main/network.c` (PHP core, always built regardless of SAPI/extension
selection) unconditionally uses the full BSD sockets API — `AF_INET`,
`struct sockaddr_in`, `struct sockaddr_in6`, `struct in_addr`, `socklen_t`,
`inet_ntop`, `inet_pton`, and (not yet individually confirmed) likely
`connect`, `bind`, `listen`, `accept`, `select`/`poll`, `getsockopt`,
`setsockopt`. This target's newlib has none of `sys/socket.h`,
`netinet/in.h`, `arpa/inet.h` (confirmed via configure in reviews/001).
`docker compose run --rm builder sh -c "cd build/php-src && make main/network.lo"`
currently fails with:

```
main/network.c:55:10: fatal error: netinet/in.h: No such file or directory
```

The user and agent already decided (reviews/002) to disable this
network-dependent core code via patches rather than build a BSD-sockets
compatibility shim, since networking is out of scope until Milestone 5
(PLAN.md). This stage carries out that decision for `main/network.c`
specifically. The separate `DIR`/`opendir`/`readdir`/`closedir` family of
compile failures (`Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`,
`main/php_glob.c`, `main/php_scandir.c`, per reviews/004) is out of scope for
this stage — do not touch those files here.

## Objective

Make `main/network.c` compile for this target without inventing working
network behavior. Any code path that cannot function without a real BSD
sockets implementation must fail explicitly and loudly when reached (return
its natural failure value — e.g. `-1`, `NULL`, `false` — matching what that
function already returns on error in the unmodified upstream code), never
silently pretend to succeed. Resolve at most this one cause. Do not attempt
the `DIR`/`opendir` family or any other independent failure in this run.

## Procedure

1. Read PLAN.md, AGENTS.md, PORTING.md, this file, and the two reviews above.
   Inspect `git status` and `git diff`.
2. Reconfirm the baseline: `docker compose run --rm builder ./scripts/build.sh
   prepare-php` exits 0; `make main/network.lo` fails only on the
   `netinet/in.h` error above (not on `DIR`, which stage 004 already fixed).
3. Read the entirety of `main/network.c` (1425 lines) and enumerate every BSD
   sockets type, macro, and function it uses — do not assume the two headers
   already seen are the only gap. Check `main/php_network.h` for the public
   declarations other files rely on.
4. Determine which functions declared in `main/php_network.h` are actually
   called from other mandatory (always-built) source files, so the patch
   knows which function signatures must keep compiling for callers even when
   their bodies are disabled. (Stage 002's review found none outside
   `main/network.c`/`main/fastcgi.c` via `inet_ntop`/`inet_pton` specifically;
   re-verify for the broader socket API surface, including `main/fastcgi.c`
   and `main/streams/xp_socket.c` if present.)
5. Decide the guarding strategy before writing the patch: prefer the fewest,
   coarsest guards that keep the file's real logic intact for platforms that
   do have BSD sockets, and make every disabled path fail explicitly on this
   target. Do not fabricate socket behavior (e.g. a fake loopback-only
   implementation) — that would violate PORTING.md's "must not pretend to
   succeed" rule.
6. Implement the smallest patch that gets `main/network.c` compiling.
   Regenerate `build/php-src` via `scripts/apply-patches.sh` and rerun
   `make main/network.lo` to confirm, or reproduce the next independent
   failure exactly and stop there if a single evidenced cause cannot be fully
   resolved in one pass.
7. Record the result in `reviews/005-disable-network-core.md` (or the next
   free review number) and update `PORTING.md`'s Current state, per the
   recording format there (stage / file+symbol / first error / root cause /
   chosen change / disabled functionality or shim semantics / patch
   dependencies / before-after commands and exit codes / remaining failure /
   upgrade risk).
8. Commit only verified work and the review record, report the SHA, then STOP.

## Acceptance

`main/network.c` compiles (`make main/network.lo` exits 0) without any
invented working network behavior — every disabled code path documented and
confirmed to fail explicitly if it were ever reached. A later, independent
compile failure elsewhere (a different file needing `main/php_network.h`
symbols, or the already-known `DIR`/`opendir` family) is allowed and must be
stated plainly. This does not count as full PHP compilation, linking, or
actual-device execution success. If no cause can be fully resolved, report
the evidence and stop without a success claim.
