# Codex review: Stage 121 hardware HTTP-wrapper omission

## Verdict

**The HTTP omission executed correctly, but one omitted wrapper was not enough to retain the final 4 KiB page. The remaining FTP registration now crosses the page boundary. Add one reversible FTP-wrapper omission diagnostic next.**

Reviewed candidate commit: `b275e06ca8d1869492f7c8dc45f859a9096bb226`

Loaded independent UF2 SHA-256:

`a518685bc8b3d743caa1c167d77392e15234828a85e91da26591e0c69f610588`

The image was verified while loading into the RP2350 Pico 2 W. A privileged serial reader was active before application reboot and captured for 180 seconds. The complete unedited transcript is `reviews/123-stage-121-raw-serial.log` (106 newline-terminated records, 15,561 bytes; SHA-256 `f4f0c822934743e0d98ebb2a1f44acd26d464fedda08bc7e4195c7c338d7c80f`).

## Hardware result

The focused HTTP skip marker appears with the final page still free:

```text
MicroPHP: HEAP[standard MINIT: skipped url_stream_wrapper http (diagnostic)]: brk=2007F000 used=417708 remaining_to_stack_limit=4096 sbrk_calls=43 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007E000
```

Before standard MINIT returns, the allocator nevertheless acquires one more page:

```text
MicroPHP: HEAP[module MINIT: after standard (completed)]: brk=20080000 used=421804 remaining_to_stack_limit=0 sbrk_calls=44 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007F000
```

The prepared PHP source has exactly one operation between the skipped HTTP site and return from `PHP_MINIT_FUNCTION(basic)`:

```c
php_register_url_stream_wrapper("ftp", &php_stream_ftp_wrapper);
```

Therefore the FTP registration is the operation that now crosses the allocator's page boundary. Stage 117 showed no additional sbrk at FTP only because HTTP had already acquired that page. The evidence describes cumulative URL-wrapper registry cost and page granularity; it does not mean the HTTP implementation intrinsically allocates a private 4 KiB block.

Request startup again reaches `MP:ZA:IC:B`, then the unchanged 4 KiB compiler arena fails. `MP:IC:ARENA` is absent.

## Direction for the next implementation stage

Add one off-by-default diagnostic flag named `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER`.

When enabled:

1. Skip only `php_register_url_stream_wrapper("ftp", &php_stream_ftp_wrapper)` in `PHP_MINIT_FUNCTION(basic)`.
2. Emit `microphp_heap_report("standard MINIT: skipped url_stream_wrapper ftp (diagnostic)")` at that exact site.
3. Skip the matching `php_unregister_url_stream_wrapper("ftp")` in `PHP_MSHUTDOWN_FUNCTION(basic)` under the identical flag and emit the corresponding MSHUTDOWN skip marker.
4. Leave the FTP stream implementation compiled.
5. Keep the existing HTTP-wrapper skip enabled and unchanged; the experiment must omit both network URL-wrapper registrations while retaining `php`, `file`, and `data`.
6. Do not change another wrapper, module, function table, allocator setting, stack limit, or the 4 KiB compiler arena.

Build the next quiet candidate with the 14 Stage 121 flags plus `MICROPHP_DIAG_SKIP_STANDARD_FTP_URL_WRAPPER=1`, for exactly 15 diagnostic definitions. Continue to omit `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`.

Perform a clean RP2350 build and report the ELF size, UF2 SHA-256, undefined-symbol count, exact flag list, both new FTP skip strings, the existing HTTP skip strings, and all seven compact compiler markers. Do not flash hardware during the implementation stage.

## Next hardware acceptance criteria

The next device run must confirm:

- both HTTP and FTP focused MINIT skip markers appear while the final 4 KiB remains free;
- standard MINIT and request startup continue;
- `MP:IC:ARENA` appears, proving the unchanged compiler arena gets the retained page;
- subsequent compact markers identify any next allocation boundary;
- no other reduction is combined with the experiment.

If the compiler arena succeeds, follow execution through `MP:ZA:IC:A`, script evaluation, and `MICROPHP_RUNTIME_OK`, or preserve the next exact failure. Permanent feature-selection work should wait for that runtime evidence.
