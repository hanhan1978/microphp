# Codex review — Stage 046 runtime startup instrumentation

Date: 2026-09-09

Reviewed commit: `ed314c1` (`Stage 46: audit Pico runtime startup and add phase-marker instrumentation`)

## Verdict

**Accepted. Proceed with per-module MINIT localization.**

The stage did exactly what its diagnostic scope required. It made php.ini
absence explicit, added flushed markers without changing the retained feature
set, kept the firmware fully linked and within internal memory, and localized
the real-device failure from all of `php_embed_init()` to one startup phase.

## Code review

- `php_embed_module.php_ini_ignore = 1` is set at the correct time, before
  `php_embed_init()` and therefore before `php_init_config()`.
- The embedded PHP test can only emit `MICROPHP_RUNTIME_OK` after arithmetic,
  string, array, named-call, closure, and loop checks pass.
- Every C-side phase marker is explicitly flushed.
- The markers cover SAPI startup, module startup, request startup, evaluation,
  and shutdown with no production behavior hidden behind them.
- The diagnostic patch is clearly temporary and isolated in the patch series.
- The reported build retains zero final unresolved symbols and the existing
  FLASH/RAM headroom.

No blocking code defect was found.

## Independent real-hardware verification

The instrumented firmware was flashed after the implementation commit to the
positively identified Pico 2 W:

- BOOTSEL USB ID: `2e8a:000f`;
- application USB ID: `2e8a:0009`;
- serial number: `74CBADE893B9FB1E`;
- instrumented UF2 SHA-256:
  `da75d0e52db368432cb7db633fc474632d3874fbd9bc930ad6ef39e43dfe1692`.

The board accepted the UF2, rebooted automatically, and enumerated USB CDC.
Serial was opened immediately after enumeration and captured:

```
MicroPHP: initializing PHP (embed SAPI)...
MicroPHP: embed_init: signal startup...
MicroPHP: embed_init: signal startup done.
MicroPHP: embed_init: sapi_startup...
MicroPHP: embed_init: sapi_startup done.
MicroPHP: embed_init: MINIT (php_module_startup)...
MicroPHP: MINIT: sapi_activate done.
MicroPHP: MINIT: zend_startup (engine core) done.
MicroPHP: MINIT: php_init_config (ini) done.
```

No later marker appeared during the bounded capture. This proves:

- reset, `main()`, USB stdio, and flushed output work;
- signal and SAPI startup complete;
- `zend_startup()` completes, so the base Zend engine and allocator get through
  core startup;
- php.ini suppression works and `php_init_config()` completes;
- the failure is inside `zend_startup_modules()`, before it returns;
- RINIT and PHP source evaluation are not reached yet.

The board did not emit a reboot-loop transcript. At this point a hang, fault,
or allocator failure inside one extension's MINIT remains possible.

## Direction for the next stage

Instrument the **common module startup path** so one firmware run identifies
the exact extension and startup callback that fails.

### Required work

1. Read `zend_startup_modules()`, `zend_startup_module_ex()`, dependency
   ordering, and delayed/conflicting-module startup paths before editing.
2. Add temporary flushed markers in the narrow common function that invokes a
   module's MINIT callback. Print the module name immediately before the call
   and print the same name plus success/failure immediately after it returns.
   This is preferable to patching date, PCRE, hash, JSON, random, Reflection,
   SPL, standard, and URI separately.
3. Ensure modules with no startup callback and dependency-recursive startup are
   still reported accurately. Do not dereference a missing name/callback and
   do not change startup order or return handling.
4. Keep the existing broader Stage 046 phase markers for this diagnostic run.
5. Rebuild cleanly, retain zero unresolved symbols, confirm internal-memory
   fit, record the UF2 hash, flash the connected Pico 2 W, and capture serial
   from before the first MINIT module until output stops.
6. Identify the last `starting` module and the last `completed` module. If they
   differ, the named module is the next blocker. Inspect its MINIT source and
   all capability assumptions before proposing a fix.
7. If the common module marker itself cannot print safely at that stage, use a
   numeric/index marker first and map it back to the module table afterward;
   do not alter module registration just for diagnostics.
8. Do not disable the suspected extension, add heap, or change a platform shim
   in the same commit as localization. This stage should produce evidence, not
   a speculative fix.
9. Update `PORTING.md`, write the complete first-boot transcript and diagnosis
   in the stage evidence file, make one focused commit, and stop for review.

### Acceptance criteria

- Existing nineteen patches apply and all four firmware formats build.
- The common module startup instrumentation preserves original control flow.
- The real Pico transcript names the exact module whose MINIT does not return,
  or proves that every MINIT returns and moves the boundary onward.
- No PHP feature, compatibility-layer semantics, or memory model is changed.
- The repository is clean after the focused commit.

Once the exact module is known, the following stage should investigate and fix
only that module's concrete bare-metal assumption, then rerun the full runtime
test toward `MICROPHP_RUNTIME_OK`.
