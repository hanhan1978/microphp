# Codex review — Stage 042 external-process exclusion

Date: 2026-09-09

Reviewed commit: `eb7227a` (`Stage 42: exclude the external process/command-execution feature family`)

## Verdict

**Accepted. Proceed to the next stage.**

The external process family is removed consistently and honestly. No process
function remains registered as a fake implementation, the build still fits in
internal memory, and the unresolved-symbol set is reduced from 41 to 30.

## Independent verification

I independently reran the clean official pipeline on
`hanhan@192.168.10.26` from `/home/hanhan/dev/microphp`.

- All eighteen patches applied cleanly.
- `libphp.a` built successfully at exactly 6,561,280 bytes.
- `PHP_EXTERNAL_PROCESS_SUPPORT` and `PHP_CAN_SUPPORT_PROC_OPEN` are both
  undefined in the effective configuration.
- No `zif_exec`, `zif_system`, `zif_passthru`, `zif_shell_exec`, `zif_proc_*`,
  `zif_popen`, `zif_pclose`, or `zif_mail` symbol remains in the archive.
- The firmware link emitted no FLASH/RAM overflow diagnostic.
- It failed only on the documented smaller POSIX set.
- The repository remained clean.

Keeping `escapeshellcmd()` and `escapeshellarg()` is correct because they are
pure string transformations. Leaving `sysconf(_SC_ARG_MAX)` temporarily for
their shared length bound is also correct for this isolated stage. The existing
upstream `PHP_CAN_SUPPORT_PROC_OPEN` guards were used well. The retained
`dup`/`getdtablesize` references were correctly traced to `php://fd`, rather
than being incorrectly removed as process dependencies.

The special `error_log(..., 1, ...)` route now returns false through the shared
internal mail helper. That is an honest result for an unavailable mail
destination and does not expose the removed `mail()` PHP function.

## Direction for the next stage

Implement a small, explicit **Pico platform compatibility layer** for the
remaining 30 symbols, with the immediate goal of producing the first firmware
ELF and UF2. This project prioritizes a compiling minimum language runtime.

Every operation must either provide meaningful bare-metal behavior or fail with
an accurate return value and `errno`. Do not report success for filesystem,
descriptor, user database, or multiplexing operations that do not exist.

### Required investigation

1. Before implementing anything, record the exact prototype, caller, startup
   relevance, expected return convention, and newlib interaction for each of
   the remaining symbols:

   `VCWD_UTIME`, `_link`, `_stat`, `_unlink`, `chdir`, `chmod`, `chown`, `dup`,
   `fsync`, `ftruncate`, `getcwd`, `getdtablesize`, `getgid`, `getgrnam`,
   `getgroups`, `gethostname`, `getppid`, `getpwnam`, `getpwnam_r`, `getpwuid`,
   `getpwuid_r`, `getuid`, `lstat`, `mkdir`, `php_sys_readlink`, `rmdir`,
   `select`, `sleep`, `sysconf`, and `umask`.

2. Check which definitions are already weakly supplied by newlib/nosys and
   why these exact references remain. Avoid duplicate or mismatched ABI
   definitions. Inspect the declaration of `php_sys_readlink` and the reason a
   literal `VCWD_UTIME` symbol is emitted before choosing their implementation.

### Required semantics

3. Put target-specific implementations under `platform/pico` and add them to
   the `microphp` target explicitly. Do not scatter Pico behavior through PHP
   source when a platform function can provide the boundary cleanly.
4. Provide a stable virtual process identity suitable for a single bare-metal
   runtime: UID/GID/parent identity and passwd/group lookups must agree with one
   another. Use bounded buffers correctly for reentrant lookup functions.
5. Provide a stable hostname and a minimal current directory required by PHP
   startup. A root-only virtual CWD is acceptable: `getcwd()` may return `/`,
   and `chdir()` may accept `/` while rejecting nonexistent paths accurately.
6. Implement `sleep()` using the Pico SDK's real timing primitive and preserve
   its specified return convention.
7. Implement only the `sysconf()` queries actually reached by the retained
   build, with documented conservative values and correct failure for unknown
   queries. In particular, preserve the command-length safety bound needed by
   the retained escape functions.
8. For unavailable filesystem mutation/metadata, file-descriptor duplication,
   stream selection, and link/readlink operations, return failure and set a
   suitable `errno` such as `ENOSYS`, `EROFS`, `ENOENT`, or `EBADF` according
   to the operation. Do not fabricate files, descriptors, readiness, or
   successful persistence.
9. Keep the implementation allocation-free where practical and avoid external
   memory, an on-flash filesystem, networking, threading, and process support.

### Verification and scope

10. Run the complete clean build and require the firmware linker to succeed.
    Confirm production of `.elf`, `.uf2`, `.bin`, and `.hex`, then run
    `arm-none-eabi-size` and record FLASH/RAM headroom.
11. Confirm with `arm-none-eabi-nm -u` that no unresolved symbol remains in the
    final ELF. Distinguish archive-local unresolved entries from final-image
    unresolved entries.
12. Add a small host-buildable or target probe only if it meaningfully verifies
    buffer/error semantics; do not replace the real firmware link with mocks.
13. Do not change the PHP feature set, add LTO, introduce a filesystem, or
    claim PHP startup/source execution yet. ELF/UF2 creation is the acceptance
    boundary for this stage.
14. Document each shim's exact contract and limitation in `PORTING.md` and the
    stage evidence file. Make one focused commit and stop for review.

### Acceptance criteria

- All eighteen existing patches still apply and `libphp.a` builds.
- All 30 final-link symbols are resolved with ABI-correct definitions.
- Supported virtual services behave consistently; unsupported services fail
  accurately with `errno` and never pretend success.
- No external memory, filesystem, process, network, or thread dependency is
  introduced.
- The firmware remains within internal FLASH/RAM limits.
- `.elf`, `.uf2`, `.bin`, and `.hex` are produced by the official pipeline.
- The final ELF has no unresolved symbols.
- The repository is clean after the single stage commit.

If this succeeds, the following stage will move from build feasibility to
runtime validation: inspect startup hazards, flash the Pico 2 W, and prove a
minimal `zend_eval_string()` program through USB serial output.
