# Codex review: Stage 125 hardware HTTP/FTP-wrapper omission

## Verdict

**Both network-wrapper omissions worked and retained the final page through standard MINIT. The page is consumed later, somewhere between completion of the standard module and the existing `php_request_startup()` entry report. Add focused post-MINIT telemetry before changing behavior again.**

Reviewed candidate commit: `16296e9a2e2a0bd03b65227e5f0252061893c019`

Loaded independent UF2 SHA-256:

`9ba8aa4f0bc4ac42abd60165e62978f6362f7d96a6d7cb89e1a5e38aeb67010e`

The image was verified while loading into the RP2350 Pico 2 W. A privileged serial reader was active before application reboot and captured for 180 seconds. The complete unedited transcript is `reviews/127-stage-125-raw-serial.log` (112 lines, 15,828 bytes; SHA-256 `bae7725ac97c1156bce9a21155c238eb5b2ea80b74a6cf6e29e9e2080c0eae66`).

## Hardware result

Both focused skips execute with the final page free:

```text
MicroPHP: HEAP[standard MINIT: skipped url_stream_wrapper http (diagnostic)]: brk=2007F000 used=417752 remaining_to_stack_limit=4096 sbrk_calls=43
MicroPHP: HEAP[standard MINIT: skipped url_stream_wrapper ftp (diagnostic)]: brk=2007F000 used=417752 remaining_to_stack_limit=4096 sbrk_calls=43
```

The page is still free when standard MINIT has completed:

```text
MicroPHP: HEAP[module MINIT: after standard (completed)]: brk=2007F000 used=417752 remaining_to_stack_limit=4096 sbrk_calls=43
```

By the existing request-startup entry report, one page has been acquired:

```text
MicroPHP: HEAP[request RINIT: entry]: brk=20080000 used=421848 remaining_to_stack_limit=0 sbrk_calls=44
```

The request then reaches `MP:ZA:IC:B`, and the unchanged 4 KiB compiler arena fails. `MP:IC:ARENA` remains absent.

This disproves the expectation that retaining the page through standard MINIT alone was sufficient. It does not identify the entry heap report as the allocator trigger: several unmeasured module-finalization and embed-SAPI operations occur between the two measured points.

## Unmeasured boundary

The existing source markers show this order after the last measured module-MINIT heap report:

1. return from `zend_startup_modules()`;
2. `zend_finalize_system_id()` and setting `module_initialized`;
3. `zend_post_startup()`;
4. return from `php_module_startup()` to `php_embed_init()`;
5. embed SAPI request-field assignments;
6. call to `php_request_startup()`;
7. existing `request RINIT: entry` heap report.

Plain phase-marker output confirms completion but does not reveal which boundary changes `brk` from `0x2007f000` to `0x20080000`.

## Direction for the next implementation stage

Add one off-by-default, observation-only diagnostic flag named `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`.

Under that flag, add allocation-free `microphp_heap_report()` calls at these exact points:

1. immediately after `zend_startup_modules()` returns;
2. immediately before and after the `zend_finalize_system_id()` / `module_initialized` phase;
3. immediately before and after `zend_post_startup()`;
4. in `php_embed_init()`, immediately after `php_embed_module.startup()` returns successfully;
5. in `php_embed_init()`, immediately before calling `php_request_startup()`, after all intervening `SG(...)` assignments.

Use clear phase names that distinguish every boundary. Reuse the existing `microphp_heap_report()` implementation; do not introduce another reporter or change operation order.

Keep all 15 Stage 125 flags and add this telemetry flag for exactly 16 diagnostic definitions. Do not omit another wrapper, module, function, finalization step, request field, or diagnostic already active. Do not change the allocator, stack limit, or 4 KiB compiler arena.

Build cleanly for RP2350 and report the exact flags, ELF size, UF2 SHA-256, undefined-symbol count, presence of every new marker string, and the compact compiler markers. Do not flash hardware during the implementation stage.

## Next hardware acceptance criteria

The next device transcript must identify the first adjacent post-MINIT telemetry pair where `brk` changes from `0x2007f000` to `0x20080000` and `sbrk_calls` changes from 43 to 44. Preserve the later compact compiler result as a control.

Do not propose another functional omission until that boundary is measured. If all new reports still show 4 KiB free immediately before `php_request_startup()`, then the existing request-entry report itself becomes the next isolated suspect and should be tested separately.
