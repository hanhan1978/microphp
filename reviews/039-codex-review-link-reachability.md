# Codex review — Stage 038 link reachability and size baseline

Date: 2026-09-09

Reviewed commit: `2a4e3ba` (`Establish a link reachability and size baseline before POSIX shims`)

## Verdict

**Accepted. Proceed to the next stage.**

The requested optimization and measurement stage is complete and stayed within
scope. The flags are applied to the real PHP compilation and firmware link,
the result is reproducible, and no POSIX shim or PHP feature removal was mixed
into the commit.

## Independent verification

I independently reran the clean official pipeline on
`hanhan@192.168.10.26` from `/home/hanhan/dev/microphp`.

- All sixteen patches applied and `prepare-php` succeeded.
- The generated Makefile's effective `CFLAGS_CLEAN` contains `-Os
  -ffunction-sections -fdata-sections`.
- The actual firmware linker command contains `-Wl,--gc-sections`.
- `libphp.a` built successfully at exactly 9,699,540 bytes, down from
  12,258,432 bytes.
- No Fiber object or symbol returned.
- The firmware link reproduced FLASH overflow of 209,984 bytes and RAM
  overflow of 305,604 bytes.
- The required embed/eval entry route remains linked.
- The repository was clean after verification.

The fall in FLASH overflow from 4,590,168 bytes to 209,984 bytes confirms that
section splitting and garbage collection are doing real work. The explicit
`--gc-sections` entry is redundant with the Pico SDK today, but retaining it on
the application target documents and enforces this build requirement; it is
acceptable.

## Additional review finding

The map confirms a stronger and more useful diagnosis of the RAM overflow than
the aggregate object table alone shows. `.data` is 733,368 bytes, and its
dominant entries are Lexbor's writable multi-byte encoding maps:

- GB18030 tables;
- EUC-KR tables;
- Big5 tables;
- JIS0208/JIS0212 and ISO-2022-JP tables.

These tables occupy hundreds of kilobytes of RAM and also require a FLASH load
copy. Thus Lexbor is responsible for most of the remaining RAM overflow and a
large part of the FLASH image. This is not only a general code-size issue.

`ext/lexbor/config.m4` currently has no configure opt-out and always defines
`HAVE_LEXBOR`, even under `--disable-all`. Its module is registered in
`main/internal_functions.c`. The URI implementation is also present and uses
Lexbor's URL/encoding facilities. Removing Lexbor alone without examining that
dependency would be an incomplete change.

## Direction for the next stage

Make the next stage an explicit **MicroPHP URI/Lexbor feature exclusion**.
This project requires a minimum PHP language runtime, and URI/HTML/CSS/DOM URL
processing is outside that minimum. Treat URI and its internal Lexbor engine as
one dependency unit for this target.

### Required investigation and implementation

1. Trace the build and registration relationship among `ext/uri`, `ext/lexbor`,
   `main/internal_functions.c`, their generated forms, module dependencies, and
   all `HAVE_LEXBOR`/URI references before editing.
2. Add explicit default-enabled configure controls so ordinary upstream-style
   builds keep PHP 8.5 behavior, while MicroPHP can request URI/Lexbor removal.
   Prefer disabling the public URI feature and making Lexbor follow that
   dependency. Do not create a configuration where URI is enabled without the
   Lexbor pieces it needs.
3. Pass the new disable option(s) explicitly from `scripts/build.sh`. The
   resulting MicroPHP build must omit both URI module registration and all
   Lexbor objects; merely relying on section garbage collection is insufficient.
4. Preserve core parsing, compilation, ordinary strings, arrays, exceptions,
   calls, closures, and `zend_eval_string()`. Record the user-visible loss
   precisely, including the URI classes/functions that cease to exist.
5. Keep `ext/date`, PCRE, JSON, hash, random, Reflection, SPL, and the standard
   extension unchanged in this stage. Do not add POSIX shims and do not enable
   LTO.
6. Rerun the complete clean pipeline. Confirm from the generated Makefile,
   configuration header, module-registration source/build output, archive
   symbols, and linker map that URI and Lexbor are absent.
7. Report before/after values for archive size, `.text`, `.rodata`, `.data`,
   `.bss`, FLASH/RAM use or overflow, and the unique unresolved-symbol list.
8. If removal makes the image fit both memory regions, state that clearly but
   keep this stage focused: the expected unresolved POSIX symbols may still
   prevent an ELF/UF2. Do not implement them in the same commit.
9. Update `PORTING.md`, write the stage evidence/review file, create one focused
   commit, and stop for review.

### Acceptance criteria

- Existing patches apply cleanly and `libphp.a` still builds.
- URI and Lexbor are disabled by an explicit, documented MicroPHP build choice,
  while their default behavior remains enabled outside MicroPHP.
- No `ext/uri` or `ext/lexbor` object/module registration remains in the
  MicroPHP build.
- The large Lexbor encoding maps are absent from the linker map and `.data`
  falls substantially.
- The essential embed/eval route remains present.
- Exact capacity and unresolved-symbol evidence is recorded, including any
  failure honestly.
- No unrelated feature removal, POSIX implementation, or LTO is included.
- The repository is clean after the single stage commit.

This stage should answer the immediate feasibility question: after removing the
largest clearly nonessential subsystem, does the PHP 8.5 language runtime fit
within Pico 2 W's internal FLASH and RAM before platform shims are added?
