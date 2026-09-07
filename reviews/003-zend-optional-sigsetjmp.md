# Stage 003 — Second patch: fall back to plain setjmp when sigsetjmp is absent

Date: 2026-09-07

Status: ready for user/reviewer inspection. **Cross-configure now succeeds end
to end (exit 0).** Compilation and linking have not been attempted; this is
not build or execution success.

## Result

Added `patches/002-zend-optional-sigsetjmp.patch`. With both accepted patches
applied, `docker compose run --rm builder ./scripts/build.sh prepare-php`
completes with exit code 0 and generates `build/php-src/Makefile` and
`main/php_config.h`. `php-src` remains a clean, pinned submodule.

## First error / root cause

Stage 002 left configure failing on:

```
checking for sigsetjmp... no
checking whether sigsetjmp is declared... no
configure: error: in `/work/build/php-src':
configure: error: Required sigsetjmp not found.
```

`Zend/Zend.m4:164-167` hard-fails configure if `sigsetjmp` is neither a
linkable function nor a declared macro. `Zend/zend_portability.h:427-435`
uses it (via `SETJMP`/`LONGJMP`/`JMP_BUF` macros) as the Zend engine's
bailout/unwind mechanism on every non-Windows target unconditionally.

newlib on this target has neither `sigsetjmp` nor `siglongjmp` (confirmed by
the same "no" results). This is unrelated to the stage 002 networking finding
— it is Zend Engine core, not `main/network.c`.

Key observation that shaped the fix: the call site is `sigsetjmp(a, 0)` — the
second argument (`savesigs`) is `0`, meaning the signal mask is never saved or
restored. Functionally this makes `sigsetjmp(a, 0)`/`siglongjmp` identical to
plain `setjmp`/`longjmp` on every platform Zend already runs on; the same file
already falls back to plain `setjmp`/`longjmp` on `ZEND_WIN32` for the same
underlying reason (Windows also lacks `sigsetjmp`). This is upstream's own
existing, proven answer to "no sigsetjmp available" — reused here rather than
inventing a new mechanism.

## Chosen change

`patches/002-zend-optional-sigsetjmp.patch`, two files:

- `Zend/Zend.m4`: `AC_CHECK_FUNC([sigsetjmp], ...)` now defines
  `HAVE_SIGSETJMP` on success (function or declared macro) instead of calling
  `AC_MSG_FAILURE` when absent. Confirmed `HAVE_SIGSETJMP` is correctly
  `#undef`'d in the generated `main/php_config.h` on this target (newlib truly
  has neither).
- `Zend/zend_portability.h`: the `SETJMP`/`LONGJMP`/`JMP_BUF` selection is now
  `#if !defined(ZEND_WIN32) && defined(HAVE_SIGSETJMP)` (previously
  `#ifndef ZEND_WIN32`), so any target without `sigsetjmp` — not just Windows
  — falls back to plain `setjmp`/`longjmp`.

## Disabled functionality / shim semantics

None. This is not a shim or a disabled feature — it activates an existing,
semantically equivalent upstream code path (plain setjmp/longjmp) that was
previously gated only on `ZEND_WIN32`. Zend's bailout mechanism keeps its
normal behavior; only the underlying primitive changes, and only on targets
that already cannot use the signal-mask-saving variant anyway (`savesigs=0`
means they were never using that capability).

## Patch dependencies

None on `patches/001-configure-optional-inet-functions.patch`; applies
independently, but is listed second in `patches/series` in discovery order.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `docker compose run --rm builder ./scripts/apply-patches.sh` | exit 0, 1 patch applied | exit 0, 2 patches applied |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 1, "Required sigsetjmp not found." | **exit 0** — Makefile and main/php_config.h generated, "Thank you for using PHP." |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

None at the configure stage. `main/network.c`'s unconditional use of a full
BSD sockets API (no `sys/socket.h`/`netinet/in.h`/`arpa/inet.h` on this
target — see `reviews/002-disable-network-configure-requirement.md`) has
still not been reached, because configure never compiles PHP source files;
it only probes the toolchain and headers. It is expected to surface as a
compile error once actual compilation (`make`, i.e. the `php` stage of
`scripts/build.sh`) is attempted — that stage remains unimplemented
(`platform/pico/build-php.sh` does not exist yet) and is out of scope for
this stage.

Configure succeeding does not mean PHP compiles, links, or runs. No `make`
was attempted in this stage.

## Upgrade risk

Same class of risk as stage 002: if a future PHP version changes this check's
line numbers or structure, the patch will fail `patch --fuzz=0` and must be
re-derived rather than force-applied. The fix itself (definition-gated
fallback instead of platform-name-gated fallback) is more robust to unrelated
upstream changes than a line-number-only patch would be, since it follows the
same pattern Zend already uses for Windows.

## Next stage

Cross-configure is now fully reproducible and green. The next milestone-1
step (PLAN.md section 20, item 2: "コンパイル失敗を原因ごとの小段階で解消する")
is to attempt actual compilation and resolve the first real compile error —
expected to be the `main/network.c` BSD sockets gap flagged in stage 002.
This is a new task boundary (no `tasks/002-*.md` exists yet) and needs its own
task file and review before starting, per AGENTS.md.
