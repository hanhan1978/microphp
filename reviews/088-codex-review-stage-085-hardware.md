# Stage 85 Hardware Review: Standard MINIT advances to user streams

Date: 2026-09-12

## Verdict

Stage 85 is accepted. The independently rebuilt firmware was flashed to the Raspberry Pi Pico 2 W and the file-submodule lifecycle omission behaved as intended. The run advances the known boundary from `user_filters` to `user_streams`.

## Hardware evidence

The complete 117-line transcript is preserved in `reviews/087-stage-085-raw-serial.log`.

- `standard MINIT: skipped file (diagnostic)` appeared in the expected location.
- The before/skipped/after file readings remained at 413,492 bytes used with 8,192 bytes of headroom. The 8 KiB consumed by file MINIT in the preceding hardware run was retained.
- `browscap` and `standard_filters` completed without heap growth.
- `user_filters`, which was the prior failure site, completed after consuming one 4 KiB heap page. Headroom fell from 8,192 to 4,096 bytes.
- `password`, `image`, and `crypt` completed without heap growth.
- `dir` consumed the final 4 KiB heap page. Headroom fell from 4,096 bytes to zero.
- `array`, `assert`, `url_scanner_ex`, and `exec` completed without another heap-page allocation.
- The final line is `standard MINIT: before user_streams`; no matching after marker, allocator diagnostic, standard-MINIT completion, or runtime marker followed during the 60-second capture.

The terminal sequence is:

```text
MicroPHP: HEAP[standard MINIT: before dir]: ... remaining_to_stack_limit=4096 ...
MicroPHP: HEAP[standard MINIT: after dir]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before array]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: after array]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before assert]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: after assert]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before url_scanner_ex]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: after url_scanner_ex]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before exec]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: after exec]: ... remaining_to_stack_limit=0 ...
MicroPHP: HEAP[standard MINIT: before user_streams]: ... remaining_to_stack_limit=0 ...
```

## Interpretation

The file omission recovered exactly the predicted 8 KiB and resolved the previous `user_filters` boundary. The new unmatched marker identifies `BASIC_MINIT_SUBMODULE(user_streams)` as the immediate stopping operation, but it begins with zero reported headroom. Skipping only `user_streams` would therefore leave the runtime unable to satisfy the next allocation.

`BASIC_MINIT_SUBMODULE(dir)` is the smallest measured optional unit that now provides useful headroom: it consumes exactly 4 KiB. Directory and filesystem-facing PHP functionality is outside the current `count()`/`strtoupper()` validation script and the no-filesystem milestone.

The directory submodule also has `BASIC_RINIT_SUBMODULE(dir)` in `PHP_RINIT_FUNCTION(basic)`. It has no MSHUTDOWN or RSHUTDOWN hook. A diagnostic omission must keep the MINIT/RINIT pair consistent so request startup does not initialize a submodule whose class and symbols were not registered.

## Next instruction: reversible directory-submodule lifecycle omission

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_SKIP_STANDARD_DIR_SUBMODULE` in the existing ext/standard patch series. When enabled:

1. Skip only `BASIC_MINIT_SUBMODULE(dir)` in `PHP_MINIT_FUNCTION(basic)`.
2. Skip its matching `BASIC_RINIT_SUBMODULE(dir)` in `PHP_RINIT_FUNCTION(basic)`.
3. Emit explicit diagnostic markers for both skipped lifecycle calls. Keep comparable before/skipped/after heap markers at the MINIT location.
4. Do not skip `user_streams`, alter the curated function table, remove directory source files, or change any other standard submodule in this stage.
5. Keep the diagnostics-off behavior unchanged.
6. Add source-level verification that both lifecycle sites use the same switch, no directory lifecycle site remains unguarded, and unrelated lifecycle calls remain present.
7. Build from a clean pinned PHP 8.5 tree with all eight prior switches plus the new switch. Record the actual compiler definitions, ELF size, unresolved-symbol check, and UF2 SHA-256.

Do not flash hardware in the implementation stage. Commit the implementation, verification, build evidence, and a short Stage 89 report. The next review will independently rebuild the candidate before another Pico run.
