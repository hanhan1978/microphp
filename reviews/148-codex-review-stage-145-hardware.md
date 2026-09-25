# Codex review: Stage 145 hardware localization and next direction

## Verdict

**Stage 145 is accepted. The remaining 4 KiB page transition is conclusively inside standard's `url_scanner_ex` MINIT. The next candidate should omit that submodule's complete four-part lifecycle.**

Build/report commit: `7f9bcebd15cfd08465d713b42d90771f9dc289c1`

Approval commit: `820bae4`

Hardware artifact:

- path: `/tmp/microphp-review-145/build/platform/microphp.uf2`
- SHA-256: `2bbfc1ae577ac507569f15d5ffe91f646fb1b18567d67b0930edf0aac87f3db7`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 180 seconds
- raw transcript: `reviews/147-stage-145-raw-serial.log`
- transcript size: `22,528` bytes, 147 newline-terminated lines
- transcript SHA-256: `31fe0014575c5f5ae7cca9b8bbb74a104d4a0d0d3a07b7bad75d01c631e28d64`

## Decisive hardware evidence

The new `user_filters` skip still executes and leaves the break at `0x2007E000`, with 8,192 bytes remaining and 42 `sbrk` calls.

The detailed reports then show:

- before/after `dir`: unchanged at `0x2007E000`;
- before/after `array`: unchanged;
- before/after `assert`: unchanged;
- **before `url_scanner_ex`: `0x2007E000`, 8,192 remaining, 42 calls;**
- **after `url_scanner_ex`: `0x2007F000`, 4,096 remaining, 43 calls;**
- before/after `exec`: unchanged at `0x2007F000`.

This uniquely identifies `BASIC_MINIT_SUBMODULE(url_scanner_ex)` as the operation that obtains the page recovered by Stage 141. The rest of startup again reaches `MP:ZA:IC:B`, then fails at `malloc 4096`; `MP:IC:ARENA` remains absent.

## Source and dependency review

`PHP_MINIT_FUNCTION(url_scanner_ex)` registers the `url_rewriter.tags` and `url_rewriter.hosts` INI entries. The subsystem implements automatic URL/form rewriting for session IDs and the standard functions `output_add_rewrite_var()` and `output_reset_rewrite_vars()`.

Neither public function is in the active curated standard function table, which exposes only `count()` and `strtoupper()`. The session extension is disabled in this minimal build, so its internal calls into the URL scanner are not linked as a live consumer. Automatic URL rewriting is outside the current minimum embedded-PHP target.

This submodule has all four lifecycle calls in `ext/standard/basic_functions.c`:

- `BASIC_MINIT_SUBMODULE(url_scanner_ex)`
- `BASIC_MSHUTDOWN_SUBMODULE(url_scanner_ex)`
- `BASIC_RINIT_SUBMODULE(url_scanner_ex)`
- `BASIC_RSHUTDOWN_SUBMODULE(url_scanner_ex)`

All four must be controlled by the same omission flag. Calling request or shutdown hooks without the MINIT registration would violate lifecycle symmetry.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE`

Under that flag:

1. Replace only `BASIC_MINIT_SUBMODULE(url_scanner_ex)` with the existing allocation-free heap report:

   `standard MINIT: skipped url_scanner_ex (diagnostic)`

2. Skip the matching MSHUTDOWN, RINIT, and RSHUTDOWN calls under the same flag. Keep each original call unchanged in its `#else` path. Do not add markers to those three paths.

3. Ensure the `microphp_heap_report()` declaration is available when this new flag is enabled without either detailed telemetry flag.

4. Leave `ext/standard/url_scanner_ex.re`, its generated C source/build entry, `url_scanner_ex.h`, the functions in `main/output.c`, INI definitions, and all public/internal URL-scanner functions otherwise untouched.

5. Do not change output activation, the session configuration, another standard submodule, allocator behavior, stack boundary, compiler-arena size, or compact markers.

6. Add the new patch after patch 042, update `patches/series` and `PORTING.md`, and keep the diagnostic inactive by default.

Build the next quiet candidate with the seventeen Stage 141 flags plus `MICROPHP_DIAG_SKIP_STANDARD_URL_SCANNER_SUBMODULE=1`, for exactly eighteen active definitions. Remove `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` again now that localization is complete, and continue omitting `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`.

Perform a clean RP2350 build and report the commit, 43-patch order/count, exact active flag list/count, ELF sizes, UF2 size/SHA-256, unresolved symbols, focused skip marker, and all seven compact markers. Do not flash hardware in the implementation stage.

## Expected hardware discriminator

The next hardware run should retain `0x2007E000` and roughly 8 KiB through standard MINIT and request startup. The decisive expected sequence is:

- `standard MINIT: skipped url_scanner_ex (diagnostic)`;
- `MP:ZA:IC:B`;
- `MP:IC:ARENA` for the first time; and
- subsequent compact markers through `MP:ZA:IC:A`, followed by script evaluation and ideally `MICROPHP_RUNTIME_OK`.

Do not combine this omission with another memory reduction.
