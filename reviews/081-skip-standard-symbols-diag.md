# Stage 081 (reviews/080 next stage) — standard-symbols registration skip diagnostic

Date: 2026-09-11

Status: `patches/029-skip-standard-symbols-diag.patch` (new, `php-src`)
adds `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS`, a new off-by-default
diagnostic that skips the single call to
`register_basic_functions_symbols(module_number)` inside
`PHP_MINIT_FUNCTION(basic)`, replacing it with one heap-report marker.
No class registration, standard submodule, URL wrapper, or other module
was touched. Both the diagnostics-off baseline and the combined
seven-flag candidate (date omitted + standard curated + Reflection
omitted + minimal uri + SPL omitted + standard-MINIT telemetry +
standard-symbols skipped) build cleanly with zero unresolved symbols;
the compile log confirms all seven diagnostic macros are actually
present in the candidate's compile commands. **The candidate UF2 has
not yet been flashed or observed on real hardware** — performing that
flash-and-capture cycle is the next action for whoever has physical
hardware access.

## Result

- `ext/standard/basic_functions.c`: the single call to
  `register_basic_functions_symbols(module_number);` inside
  `PHP_MINIT_FUNCTION(basic)` is now wrapped in
  `#ifdef MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS / #else / #endif`. Under
  the diagnostic, the call is skipped entirely and replaced by exactly
  one `microphp_heap_report("standard MINIT: skipped
  register_basic_functions_symbols (diagnostic)")` — the same
  skip-and-report shape already used for the `date`/`Reflection`/`SPL`
  module-omission diagnostics. Under `#else`, the code is byte-for-byte
  what `patches/028` already produces: the plain call, optionally
  bracketed by `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`'s own
  before/after markers, unchanged. Execution continues immediately into
  `register_class___PHP_Incomplete_Class()` and the rest of standard
  MINIT, completely unmodified.
- `scripts/build.sh`'s `MICROPHP_DIAG_CFLAGS` comment updated to show
  the full seven-flag combination as the current proven/candidate
  invocation.
- All twenty-nine patches apply cleanly to a clean checkout of the
  pinned `php-src` submodule (`git -C php-src status --porcelain` is
  empty throughout).
- Baseline (all diagnostics off): FLASH text 2,702,140 bytes, identical
  to Stage 77's own baseline — this patch adds no code to the
  diagnostics-off path beyond inert `#ifdef`/`#endif` guards. Confirmed
  by re-reading the patched source directly: the actual
  `register_basic_functions_symbols(module_number);` call site is
  textually unchanged from before this patch.
- Candidate (all seven diagnostics on): FLASH text 2,351,516 bytes / bss
  93,636 bytes (dec 2,445,152, hex 0x254f60) — **7,736 bytes smaller**
  than Stage 77's six-flag candidate, consistent with `--gc-sections`
  discarding the large generated constant-registration tables that
  `register_basic_functions_symbols()` was the only caller of, now that
  nothing calls it.
- Candidate `microphp.uf2` SHA-256 (64 hex characters, verified via
  `python3 -c "print(len(h))"` on the raw `sha256sum` output before
  transcribing):
  `58404ec06a45c861c2bdff065688fb0820bf8f390771dca8355af0ea0533c674`
  (built via `MICROPHP_DIAG_CFLAGS="-DMICROPHP_DIAG_SKIP_DATE_MODULE=1
  -DMICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1
  -DMICROPHP_DIAG_SKIP_REFLECTION_MODULE=1
  -DMICROPHP_DIAG_MINIMAL_URI_MODULE=1
  -DMICROPHP_DIAG_SKIP_SPL_MODULE=1
  -DMICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS=1
  -DMICROPHP_DIAG_SKIP_STANDARD_SYMBOLS=1"`).

## Starting point

`reviews/078-codex-review-standard-minit-telemetry.md` accepted Stage
77 (fine-grained standard-MINIT telemetry) for hardware validation.
`reviews/080-codex-review-stage-077-hardware.md` reported the real
hardware transcript (`reviews/079-stage-077-raw-serial.log`): with date
omitted, standard's function table curated, Reflection omitted, uri's
lifecycle reduced to a no-op, SPL omitted, and standard-MINIT telemetry
active, `Core`, `pcre`, `hash`, `json`, `random`, and minimal `uri` all
completed as in reviews/076's table, and standard MINIT then produced:

| Marker | Heap used | Delta |
|---|---:|---:|
| before `basic_globals_ctor` | 405,300 | — |
| after `basic_globals_ctor` | 405,300 | 0 |
| before `register_basic_functions_symbols` | 405,300 | — |
| *(no matching after marker)* | — | — |
| `malloc 16384 failed to allocate memory` | — | — |

This proved `register_basic_functions_symbols(module_number)` is the
exact operation requesting the failing 16,384-byte allocation — no
later class, standard submodule, or URL-wrapper registration ran. The
review identified `register_basic_functions_symbols()` as the generated
bulk registration routine for `ext/standard`'s userland constants
(extraction/sorting modes, count modes, assertion flags, URL parts,
math constants, crypt capabilities, HTML flags, image types,
info/credits flags, locale values, string/path flags, and others),
noted the embedded validation script's only `ext/standard` calls
(`count()`, `strtoupper()`) reference none of them, and directed adding
one off-by-default diagnostic to skip exactly this one call — explicitly
not combined with removing any class, submodule MINIT, or stream
wrapper in the same stage.

## Investigation (per the review's required work)

- **Audited both retained standard functions for constant reliance.**
  Read `PHP_FUNCTION(count)` in `ext/standard/array.c`: its `mode`
  parameter defaults to the C-level macro `PHP_COUNT_NORMAL` (a
  compile-time literal), and is compared directly against another
  compile-time macro, `PHP_COUNT_RECURSIVE` — there is no
  `zend_get_constant()`/runtime constant-table lookup anywhere in the
  function. `PHP_FUNCTION(strtoupper)` takes no mode/flags parameter at
  all, so it has no possible dependence on any registered constant.
  Both are unaffected whether or not `register_basic_functions_symbols()`
  has ever run.
- **Audited the embedded script itself.** `platform/pico/main_php.c`'s
  embedded validation script calls exactly `strtoupper('microphp')` and
  `count([1, 2, 3])` (no mode argument) — it references no
  `ext/standard` constant by name (no `COUNT_RECURSIVE`, no
  `SORT_*`/`STR_PAD_*`/`M_PI`/etc.), so nothing in the script itself
  could fail from a missing constant lookup either.
- **Scope discipline**: per the review's explicit instruction, this
  stage adds *only* the standard-symbols skip diagnostic — no class
  registration, standard submodule MINIT, or URL stream wrapper was
  removed, bypassed, or reordered, and the detailed standard-MINIT
  telemetry from `patches/028` remains fully active and unmodified
  elsewhere in the function.

## Chosen change

`patches/029-skip-standard-symbols-diag.patch`, one file
(`ext/standard/basic_functions.c`): the single
`register_basic_functions_symbols(module_number);` call site gains an
`#ifdef MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS` branch that skips it and
reports the skip; the `#else` branch reproduces `patches/028`'s
existing code exactly. When both `MICROPHP_DIAG_SKIP_STANDARD_SYMBOLS`
and `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS` are active together (as
in the actual seven-flag candidate), the skip marker fully replaces the
would-be before/after pair for this one step — the same convention the
`date`/`Reflection`/`SPL` diagnostics already use (one "skipped"
report, not a "before" followed by a differently-worded "after").

## Patch dependencies

Layered on top of `patches/019`-`028` (all kept active, unchanged).
Touches the same file as `patches/024` and `patches/028`
(`ext/standard/basic_functions.c`), but a disjoint region of each
(patches/024 edits the curated-function-table literal and module_entry
near the top of the file; patches/028 edits the `BASIC_MINIT_SUBMODULE`
macro and adds separate before/after markers around other operations)
— confirmed by `patch --fuzz=0` applying all three cleanly in sequence
with no fuzz or offset warnings.

## Before / after evidence

### Build/link outcome

| | Baseline (all diagnostics off) | Combined candidate (six prior switches + standard-symbols skip) |
|---|---|---|
| Patches applied | 29 | 29 |
| `MICROPHP_DIAG_CFLAGS` | unset | all seven macros (confirmed present in `ext/standard/basic_functions.c`'s actual compile command) |
| `arm-none-eabi-nm -u` on final ELF | empty | empty |
| Required symbols present (`__wrap__sbrk`, `__wrap_malloc`, `microphp_heap_report`, `__StackLimit`) | yes | yes |
| FLASH usage (text) | 2,702,140 bytes | 2,351,516 bytes |
| bss | 93,788 bytes | 93,636 bytes |
| New compiler warnings vs. baseline | — | 0 new (the same two pre-existing `ext/uri/php_uri.c` dead-code warnings from Stage 69's minimal-uri diagnostic are still present, unrelated to this stage) |
| Diagnostics-off call site unchanged | confirmed — `register_basic_functions_symbols(module_number);` is textually identical in the freshly re-applied source | — |

Diffing the full unique warning sets of this stage's clean baseline
rebuild against this stage's seven-flag candidate rebuild shows exactly
the same two lines already documented in reviews/069
(`ext/uri/php_uri.c:1044:21` and `ext/uri/php_uri.c:45:29`) — the new
standard-symbols skip introduces zero new warnings.

### Real-hardware state at the end of this stage

Not yet observed. The candidate UF2 has not yet been transferred to the
connected Pico 2 W.

## Steps needed for hardware verification (performed outside this stage)

1. Enter BOOTSEL mode on the Pico 2 W (disconnect USB, hold BOOTSEL,
   reconnect, release — enumerates as the `RPI-RP2` mass-storage drive).
2. Verify the UF2's SHA-256 is
   `58404ec06a45c861c2bdff065688fb0820bf8f390771dca8355af0ea0533c674`
   immediately before copying `build/platform/microphp.uf2` onto that
   drive; the board flashes and reboots automatically into the new
   firmware.
3. Capture serial from the earliest available boot output through
   `Out of mem`/`Out of memory`, or `MICROPHP_RUNTIME_OK`. Preserve the
   complete raw transcript in the repository.
4. Confirm the `"standard MINIT: skipped register_basic_functions_symbols
   (diagnostic)"` marker appears after `basic_globals_ctor`'s reports,
   and that `Core`, `pcre`, `hash`, `json`, `random`, and `uri`'s MINITs
   still show heap readings consistent with reviews/080's table.
5. Record every subsequent `"standard MINIT: before/after <step>"`
   marker (the three class registrations, every `BASIC_MINIT_SUBMODULE`
   step, and every URL stream-wrapper registration) with its before/after
   heap reading and delta, through to either standard MINIT's completion
   or the next allocation failure.
6. If standard MINIT completes, record whether SPL (already omitted),
   request startup, and script evaluation proceed, and whether
   `MICROPHP_RUNTIME_OK` appears.
7. If a new boundary appears, identify the exact `"standard MINIT:
   before <step>"` marker with no matching after marker, per the same
   evidence-first pattern used at every prior boundary — do not combine
   a fix for that boundary with any further reduction in the same
   stage.

## Scope limits observed

Per the review's explicit prohibitions: no class registration, standard
submodule MINIT, URL wrapper, or other module was removed, bypassed, or
reordered; no individual standard constant was curated or added back.
`json`, `random`, `pcre`, `hash`, the Stage 69 minimal-uri diagnostic,
and the Stage 73 SPL omission are all unchanged. The detailed
standard-MINIT telemetry from `patches/028` remains fully active. No
runtime success is claimed without a real hardware transcript.

## Next stage

Once the real transcript shows whether skipping
`register_basic_functions_symbols()` is sufficient to let standard MINIT
complete (and, if so, whether the firmware reaches
`MICROPHP_RUNTIME_OK`) or exposes a further boundary among the
remaining standard-MINIT steps, the following stage should either (a)
finalize the proven diagnostic selections into permanent, documented
build configuration and retire the temporary `MICROPHP_DIAG_*` switches
and phase-marker patches, or (b) continue the same narrow,
evidence-first localization pattern for whatever boundary is found
next, without combining it with any other reduction in the same
implementation stage.
