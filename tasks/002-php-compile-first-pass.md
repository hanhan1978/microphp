# Stage 002 (tasks): First PHP compile pass

Review reviews/001-php-configure.md, reviews/002-disable-network-configure-requirement.md,
and reviews/003-zend-optional-sigsetjmp.md before starting. Work only on this stage.

## Starting point

Cross-configure (`docker compose run --rm builder ./scripts/build.sh prepare-php`)
currently succeeds end to end (exit 0) with two accepted patches:
`patches/001-configure-optional-inet-functions.patch` and
`patches/002-zend-optional-sigsetjmp.patch`. Neither `make` nor any other
compilation has been attempted yet. `platform/pico/build-php.sh` does not exist,
so `./scripts/build.sh` (no stage argument) still exits 2 by design.

reviews/002 already identified a known, not-yet-fixed problem that blocks
compilation: `main/network.c` (PHP core, always built regardless of SAPI or
extension selection) unconditionally uses the full BSD sockets API —
`AF_INET`, `struct sockaddr_in`, `struct in_addr`, `socklen_t`, `inet_ntop`,
`inet_pton` — with no `#ifdef HAVE_*` guards around the actual calls, only
around the header includes. This target's newlib has none of `sys/socket.h`,
`netinet/in.h`, `arpa/inet.h`. The user and agent already decided (reviews/002)
to disable this network-dependent core code via patches rather than build a
BSD-sockets compatibility shim, since networking is out of scope until
Milestone 5 (PLAN.md). This is expected to be the first compile failure.

## Objective

Attempt the first real compilation of the configured PHP tree, identify the
first meaningful compile failure, and resolve at most one root cause. Do not
attempt to make the whole build succeed in this run. Compiling successfully is
not linking successfully, and linking is not device execution.

## Procedure

1. Read PLAN.md, AGENTS.md, PORTING.md, this file, and the three reviews listed
   above. Inspect `git status` and `git diff`.
2. Run `docker compose run --rm builder ./scripts/build.sh prepare-php` to
   reconfirm the known-good configure baseline before touching compilation.
3. Attempt compilation of the configured tree (e.g. `make` inside
   `build/php-src`, scoped to a minimal target — a single object file or
   `main/main.lo` — rather than a full `make` run, so the first failure is
   easy to isolate). Do not invent a `platform/pico/build-php.sh` entry point
   yet; that is follow-on work once at least one real compile cause is
   resolved. If a minimal, repeatable compile invocation is useful for later
   stages, record it in the review rather than wiring it into `scripts/build.sh`
   prematurely.
4. Reproduce the first meaningful compile error. If it is the expected
   `main/network.c` BSD sockets gap, resolve it by disabling the
   network-dependent portions of that file (guard the offending code out,
   consistent with the existing `#ifdef HAVE_SYS_SOCKET_H` style already used
   for the header includes in the same file) rather than stubbing individual
   functions or types. Unsupported paths must fail explicitly at runtime if
   ever reached, not silently succeed — do not invent behavior for code paths
   you disable.
   If the first real error is something else, resolve that instead; do not
   assume reviews/002's finding is still the very next blocker.
5. Fix at most one evidenced cause using a small patch (`patches/003-*.patch`
   onward) added to `patches/series`. Recreate the patched source via
   `scripts/apply-patches.sh` and rerun the same compile command to confirm.
6. Record the result in `reviews/004-php-compile-first-pass.md` (or the next
   free review number) and update `PORTING.md`'s Current state. Include exact
   commands, exit statuses, and log excerpts, per the recording format in
   PORTING.md.
7. Commit only verified work and the review record, report the SHA, then STOP.

## Acceptance

The first real compile attempt is reproducible from a clean checkout. The
selected cause is resolved with evidence — no invented defines, no guessed
cache answers, no silently-succeeding stubs for functionality that isn't
there. A later independent compile failure is allowed and must be stated
plainly. This does not count as full PHP compilation, linking, or
actual-device execution success. If no cause can be resolved, report the
evidence and stop without a success claim.
