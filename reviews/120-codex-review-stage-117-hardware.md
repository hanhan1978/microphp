# Codex review: Stage 117 hardware URL-wrapper telemetry

## Verdict

**Hardware evidence conclusively identifies the standard extension's HTTP URL-wrapper registration as the allocation that consumes the final 4 KiB page. Implement one reversible HTTP-wrapper omission diagnostic next.**

Reviewed candidate commit: `433ea84d963090f917f84f6401bd098dfc997bbc`

Loaded independent UF2 SHA-256:

`1cb0a8326e4f4a3a97fcdedce7db7c387e6e53879b68e8c5ab1fd1ec7c9064d6`

The UF2 was verified while loading into the RP2350 Pico 2 W. A privileged serial reader was active before application reboot and captured 180 seconds from `/dev/ttyACM0`. The complete unedited transcript is `reviews/119-stage-117-raw-serial.log` (150 lines, 22,810 bytes; SHA-256 `111ea96bf9bdabe83f71a9bc6b7daec6cdfbef3ced05a9d44f516de57cb7c0a2`).

## Decisive evidence

The `php`, `file`, and `data` registrations do not change the program break or sbrk count:

```text
before/after php:  brk=2007F000, remaining=4096, sbrk_calls=43
before/after file: brk=2007F000, remaining=4096, sbrk_calls=43
before/after data: brk=2007F000, remaining=4096, sbrk_calls=43
```

The HTTP registration is the exact boundary where the final page is acquired:

```text
MicroPHP: HEAP[standard MINIT: before url_stream_wrapper http]: brk=2007F000 used=417708 remaining_to_stack_limit=4096 sbrk_calls=43 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007E000
MicroPHP: HEAP[standard MINIT: after url_stream_wrapper http]: brk=20080000 used=421804 remaining_to_stack_limit=0 sbrk_calls=44 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007F000
```

The later FTP registration makes no further change. Request startup still reaches `MP:ZA:IC:B`, then the unchanged 4 KiB compiler-arena allocation fails. `MP:IC:ARENA` is absent, as expected for this observation-only run.

## Direction for the next implementation stage

Add one off-by-default diagnostic flag named `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER`.

When enabled:

1. Skip only `php_register_url_stream_wrapper("http", &php_stream_http_wrapper)` in `PHP_MINIT_FUNCTION(basic)`.
2. Emit one allocation-free `microphp_heap_report("standard MINIT: skipped url_stream_wrapper http (diagnostic)")` at that exact position.
3. Preserve lifecycle symmetry by also skipping the matching `php_unregister_url_stream_wrapper("http")` in `PHP_MSHUTDOWN_FUNCTION(basic)` under the same flag. Do not change the `php` or `ftp` unregister calls.
4. Leave the HTTP stream implementation compiled. This stage tests persistent registration cost only.
5. Keep the Stage 101 4 KiB compiler arena and all other runtime choices unchanged.
6. Do not omit any other wrapper, module, class, function, or initialization step.

Build the next quiet candidate with the 13 Stage 113 flags plus `MICROPHP_DIAG_SKIP_STANDARD_HTTP_URL_WRAPPER=1`, for exactly 14 definitions. Omit `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`; its detailed telemetry has completed its purpose. The focused skip marker must remain present.

Perform a clean RP2350 build and report the ELF size, UF2 SHA-256, undefined-symbol count, exact flag list, presence of the focused skip marker, and presence of all compact compiler markers. Do not flash hardware during the implementation stage.

## Next hardware acceptance criteria

After independent review, the next device run must verify:

- the focused HTTP-wrapper skip marker appears while 4 KiB remains;
- standard MINIT and request startup continue;
- `MP:IC:ARENA` appears, proving the unchanged 4 KiB compiler arena can now be allocated;
- subsequent compact markers determine the next boundary;
- no additional reduction is combined with this experiment.

The minimum embedded target does not currently require PHP's HTTP stream wrapper. Any decision to make this omission permanent should still follow successful execution evidence rather than this allocation measurement alone.
