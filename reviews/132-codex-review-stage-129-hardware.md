# Codex review: Stage 129 hardware post-MINIT telemetry

## Verdict

**The allocation window is now confined to the operations after `zend_startup_modules()` and before `zend_finalize_system_id()`. Extend the existing post-MINIT telemetry across that short sequence before making another functional omission.**

Reviewed candidate commit: `4c122ccd95f1bf73f9d8b922d6d2190ff882d5ef`

Loaded independent UF2 SHA-256:

`f8b1a8833731107ca461a8fb1c3d7b8b1918ab51dd101ead7eaff1427ce758b4`

The image was verified while loading into the RP2350 Pico 2 W. A privileged serial reader was active before application reboot and captured for 180 seconds. The complete unedited transcript is `reviews/131-stage-129-raw-serial.log` (118 newline-terminated lines, 17,184 bytes; SHA-256 `ee5d76fc193053bfd26bddb1dfd81a919faf199be808b90ef23de5d0f8c29cfc`).

## Decisive evidence

The page is still free immediately after all module MINIT functions return:

```text
MicroPHP: HEAP[php_module_startup: after zend_startup_modules]: brk=2007F000 used=417752 remaining_to_stack_limit=4096 sbrk_calls=43
```

It has been acquired before finalization begins:

```text
MicroPHP: HEAP[php_module_startup: before zend_finalize_system_id]: brk=20080000 used=421848 remaining_to_stack_limit=0 sbrk_calls=44
```

Every later new report remains at `brk=0x20080000`, and request startup still reaches `MP:ZA:IC:B` before the unchanged 4 KiB compiler arena fails. `MP:IC:ARENA` is absent.

This conclusively rules out `zend_finalize_system_id()`, `module_initialized`, `zend_post_startup()`, return to the embed SAPI, the embed request-field assignments, and the existing request-entry report as the initial page-acquisition boundary.

## Exact remaining sequence

The prepared PHP 8.5 source contains these operations between the two decisive reports, in this order:

1. `zend_startup_extensions()`;
2. `zend_collect_module_handlers()`;
3. optional SAPI `additional_functions` lookup and `zend_register_functions()`;
4. `zend_disable_functions(INI_STR("disable_functions"))`;
5. Core module lookup and assignment of `version` and `info_func`;
6. `zend_observer_post_startup()`;
7. `zend_init_internal_run_time_cache()`.

The current evidence does not identify which one crosses the allocator page boundary.

## Direction for the next implementation stage

Extend the existing `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` diagnostic; do not add another flag.

Under that existing flag, add allocation-free `microphp_heap_report()` calls immediately before and after each of the seven operations or logical blocks listed above. Requirements:

- bracket `zend_startup_extensions()` and `zend_collect_module_handlers()` separately;
- bracket the entire optional `sapi_module.additional_functions` block and report whether the branch is taken or skipped without changing its condition or behavior;
- bracket `zend_disable_functions()`;
- bracket the entire Core module lookup/assignment block and distinguish taken versus skipped;
- bracket `zend_observer_post_startup()`;
- bracket `zend_init_internal_run_time_cache()`;
- preserve all existing Stage 129 reports unchanged;
- reuse `microphp_heap_report()` and keep operation order identical.

Keep the same 16 diagnostic flags as Stage 129. Do not omit another extension, handler, function-registration phase, observer phase, cache phase, wrapper, module, or function. Do not change the allocator, stack limit, or 4 KiB compiler arena.

Create the next numbered patch and report, build cleanly for RP2350, and record the exact flags, ELF size, UF2 SHA-256, undefined-symbol count, every new marker string, and all compact compiler markers. Do not flash hardware during the implementation stage.

## Next hardware acceptance criteria

The next transcript must identify the first adjacent before/after pair where `brk` changes from `0x2007f000` to `0x20080000` and `sbrk_calls` changes from 43 to 44. Preserve branch outcomes and the later compiler failure as controls. Do not propose a functional omission until this exact operation is measured.
