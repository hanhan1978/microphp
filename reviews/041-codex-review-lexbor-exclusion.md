# Codex review — Stage 040 Lexbor/WHATWG exclusion

Date: 2026-09-09

Reviewed commit: `17591ab` (`Stage 40: exclude ext/lexbor, fitting the image in FLASH/RAM for the first time`)

## Verdict

**Accepted. Proceed to the next stage.**

This is the second major project milestone: the reachable PHP 8.5 firmware
image now fits in the Pico 2 W's internal FLASH and RAM. The only observed link
failure is the remaining POSIX surface.

The implementation correctly changed course after proving that all of
`ext/uri` cannot be removed. Keeping the generic URI API, RFC3986 parser, and
legacy parser while excluding the Lexbor-backed WHATWG parser is better than
the initial all-URI exclusion because core stream code calls the generic API
unconditionally.

## Independent verification

I independently reran the clean official build on `hanhan@192.168.10.26` from
`/home/hanhan/dev/microphp`.

- All seventeen patches applied cleanly.
- `libphp.a` built successfully at exactly 6,585,700 bytes.
- `HAVE_LEXBOR` is undefined.
- No Lexbor or `uri_parser_whatwg` build object is present.
- No Fiber symbol returned.
- The firmware link emitted zero FLASH/RAM fit or overflow diagnostics.
- The link still failed only on the recorded POSIX symbols.
- The repository remained clean.

The linker map supports the reported result: `.data` fell from 733,368 to
8,984 bytes after removing Lexbor's writable encoding maps. `.text` is
1,585,052 bytes, `.rodata` 1,109,220 bytes, and `.bss` 93,500 bytes. This is a
real capacity fix, not a hidden external-memory assumption.

The default-enabled configure switch preserves ordinary PHP builds. Guards for
the WHATWG class implementations, registrations, dependency declaration,
request hooks, and generated arginfo are internally consistent. The installed
WHATWG header may remain present; it contains no usable declarations when
`HAVE_LEXBOR` is absent and does not pull an object into the firmware.

## Direction for the next stage

Remove the **external process and command-execution feature family** as an
explicit MicroPHP build choice. A bare-metal Pico has no operating-system
process model, shell, child process, pipes, or sendmail process. These APIs
should be absent rather than linked to pretend-success stubs.

This stage should reduce the 41-symbol set before designing the small platform
layer required by PHP startup and any deliberately retained filesystem/time
behavior.

### Required investigation and implementation

1. Trace every build, registration, startup/shutdown, header, generated
   arginfo, and cross-file reference associated with:
   - `exec`, `system`, `passthru`, `shell_exec`, and `proc_nice`;
   - `proc_open`, `proc_close`, `proc_get_status`, and `proc_terminate`;
   - `popen` and `pclose`;
   - `mail`, where its implementation launches sendmail;
   - process-pipe branches in the plain stream wrapper.
2. Add one explicit default-enabled configure feature switch for external
   process support. Pass its disable form from `scripts/build.sh`. Ordinary
   builds must retain the current PHP 8.5 behavior.
3. When disabled, exclude complete source files where safe (`exec.c`,
   `proc_open.c`, and other process-only files), and guard mixed-file
   implementations and registrations narrowly where a source also contains
   retained functionality.
4. Remove the corresponding PHP functions entirely. Do not leave registered
   functions that only return false, and do not add fake implementations of
   `fork`, `exec*`, `waitpid`, `pipe`, `dup*`, `popen`, or `pclose`.
5. Verify whether `php://fd` or another retained, non-process feature still
   needs `dup`/`getdtablesize`. Do not remove that feature merely to satisfy
   this stage unless it is proven to be part of the process-only surface;
   record it for the following platform/filesystem decision if it remains.
6. Preserve the PHP language engine, embed/eval path, URI RFC3986/generic
   plumbing, date, PCRE, JSON, hash, random, Reflection, SPL, and ordinary
   string/array/file-neutral standard functions.
7. Do not add any POSIX compatibility functions, enable LTO, or make unrelated
   filesystem/user/time decisions in this commit.
8. Rerun the full clean build. Report the exact remaining unique undefined
   symbols, which symbols disappeared, archive and section sizes, FLASH/RAM
   fit, and whether an ELF/UF2 was produced.
9. Record the exact user-visible PHP functions removed. Update `PORTING.md`,
   add the stage evidence file, make one focused commit, and stop for review.

### Acceptance criteria

- All existing patches apply and `libphp.a` builds.
- External command/process APIs are controlled by a default-enabled option and
  are explicitly disabled for MicroPHP.
- No process-only object, PHP registration, lifecycle call, or process-pipe
  cleanup path remains reachable when disabled.
- No process syscall stub is introduced.
- The undefined-symbol list falls and every remaining symbol has its calling
  object/function recorded.
- The firmware continues to fit in internal FLASH/RAM.
- Essential embed/eval functionality and retained extensions still build.
- Any linker failure is reported exactly and the repository is clean after the
  single stage commit.

After this exclusion, the next review can divide the smaller remaining set into
the minimal real Pico platform services needed for startup and honest failure
behavior for deliberately retained filesystem APIs.
