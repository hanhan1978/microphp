# Codex review: Stage 113 hardware validation

## Verdict

**The diagnostic worked, but the memory hypothesis was disproved. Do not make another functional omission yet.**

Reviewed implementation commit: `678ea0b6ac976cc8542d5b213b139e61463ee410`

Loaded independent UF2 SHA-256:

`8c59b91751d90432c826bbc17ae5a6e1ef411845dbc5ff937307877c2f72a11a`

The image was loaded into the RP2350 Pico 2 W with `picotool` and verified successfully. A privileged reader was established before application reboot and captured 180 seconds from `/dev/ttyACM0`. The complete, unedited transcript is `reviews/115-stage-113-raw-serial.log` (109 lines, 15,410 bytes).

## Hardware result

The new branch executed exactly as intended:

```text
MicroPHP: HEAP[standard MINIT: skipped user_streams (diagnostic)]: brk=2007F000 used=417708 remaining_to_stack_limit=4096 sbrk_calls=43 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007E000
```

At that point the final 4 KiB page was still free. However, before standard MINIT returned, one additional 4 KiB allocation occurred:

```text
MicroPHP: HEAP[module MINIT: after standard (completed)]: brk=20080000 used=421804 remaining_to_stack_limit=0 sbrk_calls=44 sbrk_fails=0 last_sbrk_incr=4096 last_sbrk_result=2007F000
```

Request startup later reached the unchanged compiler boundary and failed exactly as before:

```text
MicroPHP: MP:ZA:IC:B
malloc 4096 failed to allocate memory

*** PANIC ***

Out of memory
```

`MP:IC:ARENA` is absent. Therefore the unchanged 4 KiB compiler arena still cannot be allocated.

The prior conclusion that `PHP_MINIT(user_streams)` itself consumed the final page was too strong. Earlier logs only bracketed the region broadly enough that the allocation appeared after that submodule. This run proves the `user_streams` call can be skipped while the following standard-MINIT work still consumes the page.

## Narrowed source boundary

Direct source inspection shows that only these calls occur between `BASIC_MINIT_SUBMODULE(user_streams)` and return from `PHP_MINIT_FUNCTION(basic)`:

```c
php_register_url_stream_wrapper("php", &php_stream_php_wrapper);
php_register_url_stream_wrapper("file", &php_plain_files_wrapper);
php_register_url_stream_wrapper("glob", &php_glob_stream_wrapper);
php_register_url_stream_wrapper("data", &php_stream_rfc2397_wrapper);
php_register_url_stream_wrapper("http", &php_stream_http_wrapper);
php_register_url_stream_wrapper("ftp", &php_stream_ftp_wrapper);
```

One of these registrations triggers the page allocation, or several registrations cumulatively exhaust the allocator's current page. The hardware evidence does not yet justify choosing one wrapper to omit.

## Direction for the next stage

Perform one instrumentation-only run before changing runtime behavior.

1. Keep all 13 Stage 113 flags, including `MICROPHP_DIAG_SKIP_STANDARD_USER_STREAMS_SUBMODULE=1`.
2. Additionally enable the existing `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1` flag, for 14 diagnostic definitions total.
3. Do not add another omission flag, remove a URL wrapper, shrink the compiler arena, change the stack limit, or alter allocator behavior.
4. Confirm in the prepared source that the existing instrumentation reports immediately before and after each of the six URL-wrapper registrations. If any boundary is missing, add only the missing allocation-free heap reports under the existing detailed-report flag.
5. Produce a clean RP2350 build and record ELF size, UF2 SHA-256, undefined-symbol count, and the exact 14 definitions.
6. Do not flash hardware during the implementation stage. Submit the candidate for independent review first.

For the following hardware run, the decisive evidence will be the first before/after wrapper pair where `brk` moves from `0x2007f000` to `0x20080000` and `sbrk_calls` moves from 43 to 44. That measurement will determine whether a wrapper can be removed from the minimum embedded profile or whether a different retained allocation must be reduced.
