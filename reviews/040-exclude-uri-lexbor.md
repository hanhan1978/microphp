# Stage 040 (reviews/039 next stage) — Exclude ext/lexbor (and only its WHATWG dependent)

Date: 2026-09-09

Status: ready for user/reviewer inspection. `ext/lexbor` (the ~1.64 MB
bundled HTML/CSS/DOM engine) is fully excluded from the build.
`ext/uri`'s `Uri\WhatWg\Url` class and its parser are excluded along with
it, since that is lexbor's only consumer in this build; `ext/uri`'s
`Uri\Rfc3986\Uri` class and its generic internal URI-parsing API —
discovered mid-stage to be a hard, unconditional dependency of core
stream-wrapper code — remain fully available. **The firmware image now
fits within Pico 2 W's FLASH and RAM** (no region-overflow error at all);
the firmware link still fails only on the already-known, unrelated set of
missing POSIX symbols. No firmware ELF/UF2 was produced.

## Result

Added `patches/017-exclude-lexbor.patch` and updated `scripts/build.sh`
to pass `--disable-lexbor`. With all seventeen patches applied and the
official pipeline rerun from a clean `apply-patches.sh` through
`scripts/build.sh php`:

- All seventeen patches apply cleanly.
- `ext/lexbor`'s objects and `ext/uri/uri_parser_whatwg.c` are **absent**
  from the generated Makefile (`grep -c lexbor` on the object list: `0`;
  no `whatwg`-named object anywhere).
- `HAVE_LEXBOR` is confirmed absent from `main/php_config.h`.
- `ext/uri/php_uri.lo` compiles cleanly (zero warnings) — the rest of
  `ext/uri` (`php_uri_common.c`, `uri_parser_rfc3986.c`,
  `uri_parser_php_parse_url.c`, and the bundled `uriparser` library)
  still compiles and links.
- `ext/uri` remains registered in the generated `main/internal_functions.c`.
- `build/php-src/.libs/libphp.a` is now **6,585,700 bytes** (down from
  9,699,540 bytes after Stage 038's `-Os`/section-splitting change alone
  — a further ~32% reduction from excluding lexbor).
- **The firmware link reports no FLASH or RAM overflow at all** — the
  three `ld` diagnostics present in every previous stage's attempt
  (`.text`/`.data` won't fit, `.heap` outside `RAM`, region-overflow
  byte counts) are **completely gone** from this build's output.
- The firmware link still fails, on the same already-known,
  already-documented set of 41 undefined POSIX process/filesystem/
  user-info symbols (unchanged from before this stage — see "Unresolved
  symbols" below) — not addressed in this stage, per its explicit scope
  limit.
- No firmware ELF/UF2 was produced (the link fails on the POSIX symbols).
  The linker map was preserved.

## Starting point

`reviews/039-codex-review-link-reachability.md` accepted the Stage 038
link-reachability baseline and, based on its own independent linker-map
analysis (finding lexbor's GB18030/EUC-KR/Big5/JIS0208/JIS0212/ISO-2022-JP
writable encoding tables were the dominant contributor to both the FLASH
image and the RAM `.data` overflow), directed the next stage: an explicit
MicroPHP URI/Lexbor feature exclusion, treating `ext/uri` and its internal
`ext/lexbor` engine as one dependency unit, via default-enabled configure
controls that leave ordinary upstream PHP builds unaffected.

## Investigation before patching — and a necessary course correction

Per the review's explicit instruction to trace the build/registration
relationship among `ext/uri`, `ext/lexbor`, `main/internal_functions.c`,
and every `HAVE_LEXBOR`/URI reference before editing:

- Confirmed `ext/lexbor/config.m4` has no configure opt-out today and
  always `AC_DEFINE([HAVE_LEXBOR], [1], ...)`, even under `--disable-all`
  — matching the review's own finding exactly.
- Confirmed via grepping every `lxb_`/`LXB_`/`php_lexbor.h` reference
  outside `ext/lexbor` itself that `ext/uri/uri_parser_whatwg.c` is
  lexbor's **only** consumer in this pinned tree's default build.
  `ext/dom` also uses lexbor upstream, but `ext/dom` is not built here at
  all (confirmed absent from the generated Makefile — this target passes
  `--without-libxml`, which `ext/dom` needs).

**An initial implementation attempt, following the review's literal
suggestion to disable all of `ext/uri` and make lexbor "follow" that
decision (a `--disable-uri` switch), broke the link.** Building and
linking with that change produced three new undefined symbols never seen
before: `php_uri_get_parser`, `php_uri_parse_to_struct`,
`php_uri_struct_free`. Tracing these (found only by attempting the real
firmware link, not by inspection — the same discipline this project has
followed since Stage 022's macro-expanded SPL class discovery) showed:

- `main/streams/streams.c`'s `php_stream_context_get_uri_parser()` and
  `ext/standard/ftp_fopen_wrapper.c`/`http_fopen_wrapper.c` call these
  three functions **unconditionally** to parse `ftp://`/`http://` URLs.
- All three are implemented in `ext/uri/php_uri.c` — the exact same file
  that also performs the `Uri\*` class registration — so excluding the
  whole file (as a `--disable-uri` switch would) breaks core
  stream-wrapper functionality that has nothing to do with the new PHP
  8.5 `Uri\*` namespace.
- `php_uri_get_parser(NULL)` (the form core code actually calls) resolves
  to the parser registered under `PHP_URI_PARSER_PHP_PARSE_URL` — a
  *third*, legacy, `parse_url()`-compatible parser
  (`uri_parser_php_parse_url.c`), separate from both `Uri\Rfc3986\Uri`'s
  RFC 3986 parser (`uri_parser_rfc3986.c`) and `Uri\WhatWg\Url`'s WHATWG
  parser (`uri_parser_whatwg.c`).
- Grepping `uri_parser_php_parse_url.c` and `uri_parser_rfc3986.c` for any
  `lexbor`/`lxb_`/`LXB_` reference found **zero matches in either file** —
  only `uri_parser_whatwg.c` needs lexbor.

This is new, load-bearing information the review could not have had in
advance (its own framing assumed URI-as-a-whole was safely separable from
core plumbing). The correct realization of its underlying goal — remove
the ~1.64 MB lexbor engine — is therefore the **inverse** of its literal
suggestion: `ext/lexbor`'s own `--disable-lexbor` becomes the
independently-toggled, primary switch; `ext/uri` stays enabled
unconditionally and follows lexbor's setting only for the parts that
actually need it (the WHATWG parser and its three dependent classes/
exceptions/enums). This course correction is recorded here explicitly,
matching this project's established practice (e.g., Stage 028's Windows
guard correction) of documenting exactly what changed from an initial
attempt and why, rather than silently landing a different design than
what was reviewed.

## Root cause

`ext/lexbor` (a full, general-purpose HTML5/CSS/DOM parsing engine bundled
into PHP 8.5 to back the new `Uri\WhatWg\Url` class's browser-spec-
compliant URL parsing) compiles ~150 source files including large,
purely-computed lookup tables for multi-byte character encodings
(GB18030, EUC-KR, Big5, JIS0208/JIS0212, ISO-2022-JP, and others) needed
for WHATWG URL host-name normalization. These tables dominate both the
read-only Unicode/encoding data (`.rodata`) and, per `reviews/039`'s own
finding, the *writable* multi-byte encoding maps in `.data` — none of
which has any purpose for this target's minimum PHP language runtime.

## Chosen change

`patches/017-exclude-lexbor.patch`, five files:

- **`ext/lexbor/config.m4`**: adds `PHP_ARG_ENABLE([lexbor], ..., [yes],
  [no])` — default-enabled, matching `--disable-fibers`'s style — and
  wraps the file's entire existing body in `if test "$PHP_LEXBOR" !=
  "no"; then ... fi`. `build/config-stubs` processes this file
  alphabetically before `ext/uri/config.m4`, so `$PHP_LEXBOR` is already
  set by the time `ext/uri/config.m4` reads it — no early-declaration
  trick (like a `config0.m4`, needed for `Zend/zend_fibers.c`'s
  cross-cutting `configure.ac` option) is required here.
- **`ext/uri/config.m4`**: builds the `PHP_NEW_EXTENSION` source list in
  a shell variable (the same pattern `patches/010`/`012`/`014`/`016`
  established) and appends `uri_parser_whatwg.c` only when `$PHP_LEXBOR
  != "no"`; `PHP_ADD_EXTENSION_DEP(uri, lexbor)` is guarded the same way.
- **`ext/uri/uri_parser_whatwg.c`**: untouched, simply never compiled —
  the same "exclude the file, don't modify it" pattern as
  `glob_wrapper.c`/`xp_socket.c`/`zend_fibers.c`.
- **`ext/uri/uri_parser_whatwg.h`**: guards its own content (the
  `php_uri_parser_whatwg` extern, the two RINIT/deactivate function
  declarations, and its `#include "lexbor/url/url.h"`) with `#ifdef
  HAVE_LEXBOR`, since `php_uri.c` includes this header unconditionally.
- **`ext/uri/php_uri.c`**: guards every real reference to the
  `Uri\WhatWg\*` classes and the whatwg parser with `#ifdef HAVE_LEXBOR`
  — `is_list_of_whatwg_validation_errors()`, the three
  `Uri_WhatWg_InvalidUrlException`/`UrlValidationError`/`Url` method
  implementation blocks, `create_whatwg_uri()`,
  `php_uri_object_create_whatwg()`, the `object_handlers_whatwg_uri`
  static (also guarded — since it is `static`, unlike the four
  `php_uri_ce_whatwg_*` globals, leaving it unguarded produced an
  `-Wunused-variable` warning once its only users were gone), the four
  `Uri\WhatWg\*` class registrations and the whatwg parser registration
  inside `PHP_MINIT_FUNCTION(uri)` (interleaved with unguarded RFC3986/
  generic registrations, requiring several separate guarded regions
  rather than one contiguous block), the `uri_deps[]`
  `ZEND_MOD_REQUIRED("lexbor")` entry (a **runtime module-dependency
  check** that would otherwise fail `MINIT` entirely once `lexbor` is no
  longer a registered module — found only by reading the full `MINIT`
  path, not by grepping for "whatwg"), and the `PHP_RINIT`/
  `POST_ZEND_DEACTIVATE` calls into `uri_parser_whatwg`'s own per-request
  hooks. The four `php_uri_ce_whatwg_*` global variable declarations
  (non-`static`, so no unused-variable risk), the pre-existing
  `REF_TYPE_FIBER`-style `REF_TYPE_*` enum member, and every RFC3986/
  generic function are left untouched and unconditional.
- **`ext/uri/php_uri_arginfo.h`**: hand-edited, not regenerated by
  `build/gen_stub.php` — this cross-compilation environment has no host
  PHP binary to run that generator (confirmed: `which php` finds nothing
  in the builder image, the same constraint already documented for
  `patches/016`'s `php_reflection_arginfo.h` edit). Guards four
  contiguous blocks — the `Uri\WhatWg\*` arginfo declarations, the
  `ZEND_METHOD` forward declarations, the three method tables, and the
  four `register_class_Uri_WhatWg_*()` functions (the last of which runs
  to the end of the file) — with `#ifdef HAVE_LEXBOR`, matching
  `php_uri.c`'s guards exactly.

No fake WHATWG parser, no reduced HTML/CSS/DOM shim, and no POSIX
implementation was added. `ext/date`, PCRE, JSON, hash, random,
Reflection, SPL, and `ext/standard` are unchanged.

## Disabled functionality / shim semantics

`Uri\WhatWg\Url`, `Uri\WhatWg\InvalidUrlException`,
`Uri\WhatWg\UrlValidationError`, and `Uri\WhatWg\UrlValidationErrorType`
do not exist as PHP classes/enums on this target —
`class_exists('Uri\WhatWg\Url')` returns `false`. `Uri\Rfc3986\Uri`,
`Uri\UriComparisonMode`, `Uri\UriException`, `Uri\UriError`, and
`Uri\InvalidUriException` remain fully registered and functional.
`ext/uri`'s generic internal parsing API
(`php_uri_get_parser()`/`php_uri_parse_to_struct()`/
`php_uri_struct_free()`) is completely unaffected — the legacy
`parse_url()`-compatible parser it defaults to, and everything
`main/streams/streams.c` and `ext/standard`'s `ftp://`/`http://` stream
wrappers do with it, continues to work exactly as before this stage. No
HTML, CSS, or DOM parsing capability of any kind existed on this target
before this stage either (`ext/dom` was never built here), so this is not
a new loss beyond the brand-new PHP 8.5 `Uri\WhatWg\Url` class itself.

## Patch dependencies

Independent in content from `patches/010`/`012`/`014`/`016` (all
establish and rely on the same "shell-variable source list gated by a
`PHP_ARG_ENABLE`-declared variable" pattern this patch also uses, and
`config-stubs`' alphabetical-directory processing order that this patch's
`ext/lexbor` → `ext/uri` dependency direction relies on). Independent of
all other patches.

## Before / after evidence

### `libphp.a` size

| | Before (Stage 038, `-Os`/sections only) | After (this stage) |
|---|---|---|
| Size | 9,699,540 bytes | **6,585,700 bytes** (−32.1%) |

### FLASH / RAM overflow at the firmware link

| | Before (Stage 038) | After (this stage) |
|---|---|---|
| `FLASH` overflow | 209,984 bytes | **none reported** |
| `RAM` overflow | 305,604 bytes | **none reported** |
| `.heap` placement | outside `RAM` region | **within `RAM` region** |
| `.stack_dummy`/`.data` overlap | present | **absent** |

**This directly answers `reviews/039`'s stated feasibility question**:
after removing the largest clearly non-essential subsystem (`ext/lexbor`),
the PHP 8.5 language runtime fits within Pico 2 W's internal FLASH and RAM
budgets, before any platform/POSIX shims are added.

### Section totals (from `microphp.elf.map`)

| Section | Stage 038 (bytes) | This stage, incorrect first attempt (bytes) | This stage, final (bytes) |
|---|---|---|---|
| `.text` | 1,633,276 | 1,566,364 | 1,585,052 |
| `.rodata` | 2,036,556 | 1,106,084 | 1,109,220 |
| `.data` | 733,368 | 8,864 | 8,984 |
| `.bss` | 93,692 | 93,844 | 93,500 |
| `.heap` | 2,048 | 2,048 | 2,048 |

The "incorrect first attempt" column (excluding all of `ext/uri`,
including its core plumbing) is included to show that restoring
`ext/uri`'s core (`php_uri.c`, `uri_parser_rfc3986.c`,
`uri_parser_php_parse_url.c`, `uriparser`) in the final version added back
only ~19 KB of `.text`, ~3 KB of `.rodata`, and ~120 bytes of `.data` —
confirming `reviews/039`'s own diagnosis that lexbor's tables, not `ext/uri`
as a whole, were responsible for the overwhelming majority of the
reduction (`.rodata` dropped by ~927 KB and `.data` by ~724 KB compared to
Stage 038, in both the incorrect and final versions alike).

### Unique unresolved-symbol list after this stage

Unchanged from immediately before this stage — 41 unique symbols, byte-
for-byte identical to the list recorded after Stage 038 (`diff` confirms
no difference):

```
_execve _fork _link _stat _unlink _wait chdir chmod chown dup dup2 execl
execle execvp fsync ftruncate getcwd getdtablesize getgid getgrnam
getgroups gethostname getppid getpwnam getpwnam_r getpwuid getpwuid_r
getuid lstat mkdir pclose php_sys_readlink pipe popen rmdir select sleep
sysconf umask VCWD_UTIME waitpid
```

(Note: `reviews/036`'s and Stage 038's own review recorded this count as
"41 → 40" for the `creat` removal; re-counting the actual saved build logs
now shows the true values were 42 → 41 — a prose transcription error in
that review's text, not a discrepancy in the underlying data or in this
stage's own measurement. No `php_uri_*` or lexbor-related symbol appears
in this list, confirming the URI internal API fix is complete and no new
gap was introduced.)

## Remaining failure

The firmware link still fails on the same 41 undefined POSIX process/
filesystem/user-info symbols listed above (`ext/standard/proc_open.c`'s
process spawning, `main/main.c`'s `getcwd`/`chdir`/`getpwuid`/`sysconf`,
`ext/standard/php_glob.c`'s `lstat`/`getpwnam*`/`getuid`, etc.) — not
addressed in this stage, per its explicit scope limit. No firmware
ELF/UF2 was produced. The linker map (`build/platform/microphp.elf.map`)
was preserved.

## Scope limits observed

Per `reviews/039`'s explicit prohibitions: no POSIX shim was implemented;
`ext/date`, PCRE, JSON, hash, random, Reflection, SPL, and `ext/standard`
were left unchanged; LTO was not enabled or evaluated. The one deviation
from the review's own suggested mechanism (disabling `ext/uri` itself
rather than `ext/lexbor`) was necessary to avoid breaking core
stream-wrapper functionality and is documented in full above, per this
project's practice of recording exactly why an approach changed mid-stage
rather than silently landing something different from what was reviewed.

## Upgrade risk

Low-to-moderate. `HAVE_LEXBOR` is the same standard capability macro
already used as the guard basis for this feature; the
`ext/lexbor`-before-`ext/uri` config-stubs processing order this patch
relies on is the same kind of empirically-verified (not contractually
guaranteed) ordering assumption already accepted for
`patches/010`/`012`/`014` (a future PHP version renaming either
extension's directory could reorder this alphabetically, which would
surface immediately as a `$PHP_LEXBOR: unbound variable`-style failure
when `ext/uri/config.m4` runs, not a silent misconfiguration). The
hand-edited `php_uri_arginfo.h` carries the same kind of risk already
accepted for `php_reflection_arginfo.h`: a future PHP version's
`gen_stub.php` output could restructure the `Uri\WhatWg\*` arginfo/
method-table shape in a way this patch's hunks would fail to apply
against (visible immediately as a patch-apply failure).

## Next stage

The 41 undefined POSIX process/filesystem/user-info symbols are now the
only remaining blocker to a successful firmware link, and the image is
confirmed to fit in FLASH/RAM once they are resolved (by real
implementation, honest-failure stub, or excluding their calling feature
entirely — a decision for a dedicated future stage, not addressed here).
