# Codex review: Stage 137 hardware validation and next direction

## Verdict

**Stage 137 is accepted. The `dl()` omission works, but the runtime still stops at the unchanged 4 KiB compiler-arena allocation. The next candidate should recover one additional 4 KiB page by omitting standard's `user_filters` submodule.**

Implementation commit reviewed: `81d9ede4c0de81018ca277db54b9b78398febcc0`

Independent-build approval commit: `2acab5f`

Hardware artifact:

- path: `/tmp/microphp-review-137/build/platform/microphp.uf2`
- SHA-256: `7b0cee072bce00ec97c6c017669c1cc0625b86b19c7a03561156148a1bafe3f6`
- load: `picotool load -v` completed successfully, including verification
- target: RP2350 Pico 2 W
- capture duration: 180 seconds
- complete raw transcript: `reviews/139-stage-137-raw-serial.log`
- transcript SHA-256: `429a18a379080169b5ffb2fd3d423a6f2421eabb5c9b8ceda93b5f6ad019358c`

## Hardware result

The new branch executed. The transcript contains:

`HEAP[embed_init: skipped dl() additional function (diagnostic)]`

The omission retained one page compared with the preceding failing layout. Standard MINIT completed with the heap break at `0x2007F000`, 4,096 bytes reported between the break and stack limit, and 43 successful `sbrk` calls. That state remained exactly unchanged through:

- completion of standard MINIT;
- embed MINIT completion;
- request-startup entry;
- interned-string activation;
- output activation;
- `zend_activate()` entry; and
- completion of `gc_reset()`.

The compact marker immediately before compiler initialization then appeared:

`MP:ZA:IC:B`

The next operation failed:

`malloc 4096 failed to allocate memory`

The transcript contains no `MP:IC:ARENA`. Therefore the unchanged call `zend_arena_create(4 * 1024)` still cannot complete. Stage 137 has ruled out an intervening request-startup allocation: all reported heap counters remain unchanged up to the arena call.

The allocator has exactly 4,096 apparent bytes left, but a 4,096-byte `malloc` request also needs allocator bookkeeping/alignment or cannot meet the strict heap/stack boundary condition. Treat 4,096 reported bytes as insufficient for a 4,096-byte allocation. Do not shrink the compiler arena again and do not weaken the stack limit.

## Evidence for the next page

Two independent earlier RP2350 transcripts identify a single existing 4 KiB page transition inside standard MINIT:

- `reviews/099-stage-097-raw-serial.log`, lines 97-102
- `reviews/103-stage-101-raw-serial.log`, lines 97-102

Both report the same sequence:

- before `standard_filters`: break `0x2007E000`, 8,192 bytes remaining, 42 `sbrk` calls;
- after `standard_filters`: unchanged;
- before `user_filters`: unchanged;
- after `user_filters`: break `0x2007F000`, 4,096 bytes remaining, 43 `sbrk` calls;
- after `password`: unchanged.

This is reproducible evidence that `BASIC_MINIT_SUBMODULE(user_filters)` is the operation that obtains the page now needed by the compiler arena.

Source inspection confirms `PHP_MINIT_FUNCTION(user_filters)` in `ext/standard/user_filters.c` registers:

- the `php_user_filter` class;
- the `StreamBucket` class;
- two resource destructors; and
- the six `PSFS_*` constants.

Its PHP-visible bucket and user-filter functions are absent from the active `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS` table, which exposes only `count()` and `strtoupper()`. User-defined stream filters are outside the current minimum embedded-PHP target.

Unlike the previously omitted `user_streams` submodule, `user_filters` has a matching `BASIC_RSHUTDOWN_SUBMODULE(user_filters)` call. The MINIT and RSHUTDOWN calls must be guarded by the same flag.

## Next implementation instruction

Add one new off-by-default compile-time diagnostic flag:

`MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE`

Under that flag:

1. In `ext/standard/basic_functions.c`, replace only `BASIC_MINIT_SUBMODULE(user_filters)` with an allocation-free heap report:

   `standard MINIT: skipped user_filters (diagnostic)`

2. Guard the matching `BASIC_RSHUTDOWN_SUBMODULE(user_filters)` so it is not called when its MINIT was skipped. Keep the original call byte-for-byte in the `#else` branch. A shutdown marker is unnecessary.

3. Reuse the existing `microphp_heap_report(const char *phase)` declaration and implementation. Ensure its declaration is available when this new flag is enabled even though both detailed standard-MINIT and post-MINIT telemetry flags remain disabled.

4. Leave `ext/standard/user_filters.c` compiled and otherwise untouched. Do not remove its functions, classes, constants, source entry, or generated arginfo.

5. Do not change any other module/submodule, wrapper, SAPI registration, allocator behavior, stack boundary, compiler-arena size, compact marker, or earlier accepted diagnostic.

6. Add the new patch after `patches/041-skip-embed-dl-function.patch`, document it in `PORTING.md`, and update the reproducible build inputs. Keep the change reversible and inactive unless the new macro is defined.

Build the next quiet candidate with all sixteen Stage 137 definitions plus `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE=1`, for exactly seventeen active `MICROPHP_DIAG_*` definitions. Continue to omit:

- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`
- `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`

Perform a clean RP2350 build and report the exact commit, patch count/order, active definition list/count, ELF text/data/BSS/total sizes, UF2 size and SHA-256, unresolved symbol count, presence of the new skip marker, and presence of all seven compact compiler markers. Do not flash hardware in the implementation stage.

## Expected hardware discriminator

If the implementation is correct, the next hardware run should show:

- the new `skipped user_filters` marker;
- break `0x2007E000` and approximately 8,192 bytes remaining through request startup;
- `MP:ZA:IC:B`;
- `MP:IC:ARENA` for the first time, proving the unchanged 4 KiB compiler arena was allocated; and
- later compact markers identifying the next boundary, ideally followed by `MP:ZA:IC:A`, script evaluation, and `MICROPHP_RUNTIME_OK`.

If the break remains `0x2007F000`, first verify that the new branch executed and that both detailed telemetry flags were absent. Do not add a second memory reduction to the same candidate.
