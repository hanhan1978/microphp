# Codex review: Stage 133 hardware extended post-MINIT telemetry

## Verdict

**The final 4 KiB page is acquired by registration of the embed SAPI's additional function table. That table contains only `dl()`. Add one reversible diagnostic that does not expose `dl()` from the embed SAPI.**

Reviewed candidate commit: `a7cd4b1d909231b246caed1fc5db03acfecd4eb7`

Loaded independent UF2 SHA-256:

`a5654ec4fe82d9fbd574f8e78e5109926c27ab4fc41d1db130b8192377db28b4`

The image was verified while loading into the RP2350 Pico 2 W. A privileged serial reader was active before application reboot and captured for 180 seconds. The complete unedited transcript is `reviews/135-stage-133-raw-serial.log` (127 newline-terminated lines, 19,849 bytes; SHA-256 `d3c59e29cbe4ae24ce1661979eaa05a2f5e3b3d11d991e040f161e66ac9541be`).

## Decisive evidence

The heap remains unchanged through Zend extension startup and module-handler collection:

```text
before/after zend_startup_extensions:      brk=2007F000, remaining=4096, sbrk_calls=43
before/after zend_collect_module_handlers: brk=2007F000, remaining=4096, sbrk_calls=43
```

The optional additional-functions branch runs and crosses the page boundary:

```text
MicroPHP: HEAP[php_module_startup: before additional_functions]: brk=2007F000 used=417752 remaining_to_stack_limit=4096 sbrk_calls=43
MicroPHP: HEAP[php_module_startup: after additional_functions (taken)]: brk=20080000 used=421848 remaining_to_stack_limit=0 sbrk_calls=44
```

Every later operation leaves the break unchanged. The Core-module branch is also taken but is not the initial allocator boundary.

The high-volume telemetry transcript ends after `zend_activate: after gc_reset`, before the compact compiler markers. That truncation does not weaken the allocation result: the before/after additional-functions pair is complete and uniquely identifies the transition.

## Feature inspection

The embed SAPI defines this complete table:

```c
static const zend_function_entry additional_functions[] = {
    ZEND_FE(dl, arginfo_dl)
    ZEND_FE_END
};
```

`php_embed_init()` assigns it to `php_embed_module.additional_functions`, and `php_module_startup()` registers it persistently into the standard module. Thus the measured cost is registration of the single `dl()` function.

Dynamic PHP extension loading is unavailable and outside the minimum RP2350 target. The candidate already links its PHP extensions statically.

## Direction for the next implementation stage

Add one off-by-default diagnostic flag named `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`.

When enabled in `sapi/embed/php_embed.c`:

1. Set `php_embed_module.additional_functions = NULL` instead of `additional_functions`.
2. Leave the original assignment unchanged in the `#else` path.
3. Emit one clear, allocation-free diagnostic marker indicating that the embed SAPI `dl()` additional function was omitted. Place it before module startup and do not introduce a new reporting helper.
4. Leave the `additional_functions` table and `dl()` implementation source compiled; this experiment tests registration cost and API exposure only. Link-time section removal is acceptable if it becomes unreachable.
5. Do not skip or alter the generic `php_module_startup()` additional-functions block; its branch should naturally be skipped because the SAPI pointer is NULL.
6. Do not omit any other function, module, wrapper, finalization phase, observer phase, or cache phase.

Build the next quiet candidate with the 15 Stage 125 flags plus `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION=1`, for exactly 16 definitions. Omit `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`; its detailed telemetry has completed its purpose. Continue omitting `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`.

Keep `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`, `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS`, the 4 KiB compiler arena, and compact compiler markers unchanged. Report ELF size, UF2 SHA-256, undefined-symbol count, exact flag list, focused `dl()` omission marker, and all compact markers. Do not flash hardware during implementation.

## Next hardware acceptance criteria

The next device run must confirm the focused embed `dl()` omission marker and then follow the quiet compact path. The decisive success criterion is `MP:IC:ARENA`, proving the unchanged 4 KiB compiler arena acquired the retained page. Continue through `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, `MP:ZA:IC:A`, script evaluation, and `MICROPHP_RUNTIME_OK`, or preserve the next exact failure.
