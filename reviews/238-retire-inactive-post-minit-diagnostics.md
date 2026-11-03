# Stage 238: retire patches 032/039/040 together, rebase patch 041

## Scope and status

Per reviews/237's direction, following up on reviews/234/236's finding that
a prior single-patch (032-only) retirement attempt silently misplaced
patch 039's markers. This stage retires the three inactive output-only
patches (032, 039, 040) **together**, with the minimal required rebase of
patch 041 (which depended on 039), and keeps the known-good 33-flag
PHP/Pico behavior unchanged. No hardware flash performed. No other patch
cleanup or Milestone 2 work started.

## 1. Starting state confirmed

- `/home/hanhan/dev/microphp` clean at `e6444dd` on `codex/opencode-runner`
  before this stage. Tag `milestone-1-php-execution`
  (`13ea4b16f1c34bb7420a27a7a84b5e3f8f412ec3`) unchanged throughout.
- `php-src` submodule pinned and clean at `34308a6666b2d489c509541ea9befea9e2b42348`
  throughout (reverified before and after).
- Read `PLAN.md`, `AGENTS.md`, `PORTING.md`, `reviews/232`, `reviews/233`,
  `reviews/236`, and patches 032/039/040/041 in full before starting.

## 2. Reproducing the failure (isolated scratch copies, not `build/php-src`)

All reproduction work in this section used disposable copies under `/tmp`
(`git -C php-src archive HEAD | tar -x -C <scratch-dir>`), never touching
`build/php-src` or `build/platform/microphp.uf2` — nothing here overwrote
the known-good retained artifacts.

- **Test 1 (original 59-patch baseline):** all 59 patches applied with
  `patch --batch --forward --fuzz=0 -p1`, exit 0. Reference positions in
  `main/main.c`: `zend_finalize_system_id();` at line 2691, with its
  "before"/"after" `microphp_heap_report()` markers immediately adjacent
  at 2689/2695; `zend_post_startup()` similarly bracketed at 2701/2707.
  `zend_interned_strings_switch_storage(1)` / `#if ZEND_RC_DEBUG` (an
  unrelated block) sits at 2787/2789 with no markers nearby.
- **Test 2 (patch 032 removed, 58 patches):** patches 001-031, 033-039
  applied cleanly; **patch 040 failed: `Hunk #1 FAILED at 2602`, exit 1**.
  More importantly, patch 039's markers did **not** fail — they silently
  reapplied to the **wrong location**: "before/after
  `zend_finalize_system_id`" landed at lines 2635/2641, immediately next
  to `zend_interned_strings_switch_storage(1)` / `#if ZEND_RC_DEBUG` at
  2633/2638 — the same unrelated block Test 1 showed has no markers in the
  correct tree — while the real `zend_finalize_system_id();` call (now at
  line 2543) has no markers at all. A clean-looking partial apply (39 of
  40 patches "succeeding") hid a real semantic misplacement; `patch`'s own
  exit code was not sufficient evidence.
- **Test 3 (032/039/040 removed together, patch 041 not yet rebased):**
  patches 001-038, 042-059 (minus 032/039/040) applied cleanly; **patch
  041 failed loudly and specifically: "Hunk #1 FAILED at 159", "Hunk #2
  FAILED at 181"** (both touching patch 039's now-absent extern
  declaration of `microphp_heap_report()` in `sapi/embed/php_embed.c`),
  while **hunk #3** (the unrelated `additional_functions` assignment
  wrap) succeeded cleanly with a `-26` line offset — confirming it never
  depended on patch 039 and needs no rebase. This loud, specific failure
  (unlike patch 039's silent one in Test 2) is what the dependency
  analysis in §3 predicted.

## 3. Dependency check

Grepped every patch (001-059) for `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`
and `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`, then inspected each hit's
surrounding lines directly:

- **032** (`REQUEST_STARTUP_HEAP_REPORTS`): read in full. Every hunk is
  `#ifdef MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` / `#endif`-guarded,
  zero removed lines, zero unconditional lines. No other patch (033-059)
  references this flag in an `#if`/`#ifdef` — every other occurrence is
  plain prose in a commit-message-style list of "currently active flags".
- **039/040** (`POST_MINIT_HEAP_REPORTS`): read both in full. Same result
  — every hunk guarded, zero unconditional lines. **041 is the one
  exception**: it widens 039's extern declaration from
  `#ifdef MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` to
  `#if defined(MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS) || defined(MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION)`
  — a real code dependency on 039 existing first. **042** also mentions
  `POST_MINIT_HEAP_REPORTS` and `STANDARD_MINIT_HEAP_REPORTS` by name, but
  only in prose explaining it adds its *own* local extern declaration
  specifically *because* neither flag is active — confirmed no code
  dependency.
- Both flags confirmed absent from the saved, hardware-validated
  `build/platform/compile_commands.json`'s 33-flag `main_php.c` entry
  (reconfirmed this stage, see §6).
- Conclusion: only patch 041 needs rebasing; no other patch, and no
  active behavior, depends on 032/039/040.

## 4. The retirement and the 041 rebase

- `git mv patches/032-request-startup-heap-reports.patch patches/retired/032-request-startup-heap-reports.patch`
  (and the same for 039, 040) — moved, not deleted, per the user's explicit
  preference that retired patches stay visible in the working tree rather
  than relying solely on Git history. Confirmed via `git status --short`
  as `R` (rename), not delete+add.
- Removed exactly the three corresponding lines from `patches/series`,
  replacing each with an explanatory `#`-comment (the apply script already
  skips `#`-prefixed and blank lines). No other entry's number or position
  changed; `patches/series` still lists `001`...`059` by filename, just
  with 032/039/040 as comments instead of active entries — 56 active
  entries total.
- Added `patches/retired/README.md` explaining the retirement criteria,
  naming the three files, and recording the Test 2 misplacement finding
  so a future retirement attempt doesn't trust a clean exit code alone.
- **Rebased `patches/041-skip-embed-dl-function.patch`:** replaced the two
  hunks that widened 039's extern declaration with one hunk that inserts
  a new, standalone `extern void microphp_heap_report(const char *phase);`
  declaration, guarded solely by `#ifdef MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`,
  at the same insertion point (immediately after the `additional_functions[]`
  table, before `php_embed_init()`). The third hunk (wrapping the
  `php_embed_module.additional_functions = additional_functions;`
  assignment in `#ifdef .../#else/#endif`) is **unchanged** from the
  original patch — confirmed in Test 3 it never depended on 039. Verified
  by direct test-application against a clean `patches/001-038` (032
  skipped) copy: applies with `--fuzz=0`, exit 0, no offset.

## 5. Full reapplication and placement verification

Ran the repository's own `bash scripts/apply-patches.sh` (56-entry series)
against the pinned, clean `php-src` submodule. **Exit code 0.** All 56
patches applied with `patch --dry-run` then a real apply, `--fuzz=0`, no
rejects.

Placement checks on the resulting `build/php-src` (not relying on exit
code alone):

- `grep -rn "#ifdef MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS\|#ifdef MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS\|defined(MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS)"`
  over `build/php-src/**/*.{c,h}` → **zero matches** (the only remaining
  textual mention of either name is inside patch 041's own explanatory
  comment, in prose).
- `zend_finalize_system_id();` and `zend_post_startup()` in `main/main.c`:
  no markers adjacent (expected — both marker patches are retired).
  `zend_interned_strings_switch_storage(1)` / `#if ZEND_RC_DEBUG`: no
  stray markers nearby either — confirms the Test 2 misplacement does not
  recur now that 039 itself is gone rather than reapplied out of place.
- `sapi/embed/php_embed.c`: the new standalone `#ifdef MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`
  declaration sits at lines 162-173 (right after the `additional_functions[]`
  table); the wrapped assignment sits at 252-257 with `NULL`/`#else`/the
  original assignment/`#endif` in the expected order.

## 6. Preprocessed source comparison (before building)

Built two preprocessed outputs of `main/main.c` and `sapi/embed/php_embed.c`
under the **identical, saved 33-flag `MICROPHP_DIAG_CFLAGS` profile**
(`reviews/233-patch-inventory.md` §3's list; reconfirmed via the generated
Makefile's `CFLAGS_CLEAN` after `scripts/build.sh prepare-php`):

- "original": the 59-patch tree (Test 1's output).
- "candidate": the 56-patch tree (this stage's `build/php-src`).

Used the exact `arm-none-eabi-gcc` invocation from the configured
`Makefile` (via `make -n main/main.lo` / `sapi/embed/php_embed.lo`),
substituting `-E` for `-c .../-o .../-MMD...`, run inside the project's own
`microphp-builder:bootstrap` image (`docker run --network none`, no
network access, matching `compose.yml`'s `network_mode: none`). Stripped
`# <N> "<file>"` line-marker directives from both outputs, then diffed:

- **`sapi/embed/php_embed.c`: byte-for-byte identical** between original
  and candidate once line directives and blank lines are stripped (`diff`
  exit 0).
- **`main/main.c`: identical except one line.** `_zend_bailout("/work/build/php-src/main/main.c", 2891);`
  (candidate) vs. `..., 3048);` (original) — a `__LINE__` literal from
  `zend_bailout()`'s `#define zend_bailout() _zend_bailout(__FILE__, __LINE__)`
  (`Zend/zend.h`), differing only because the candidate file is physically
  shorter (fewer total lines above that call site from the removed
  patches). This is inert debug/crash-reporting metadata with no effect on
  control flow; every other preprocessed line, including every blank-line
  count once that one source-length difference propagates forward, is
  identical. No other difference exists in either file.

This is the strongest evidence available short of a hardware capture: the
retirement changes nothing about what the compiler actually sees, beyond
one harmless embedded line number.

## 7. Build via the official Docker entry point

```
docker compose run --rm -e MICROPHP_DIAG_CFLAGS="<the saved 33-flag string>" builder ./scripts/build.sh prepare-php
docker compose run --rm -e MICROPHP_DIAG_CFLAGS="<the saved 33-flag string>" builder ./scripts/build.sh php
```

- `prepare-php`: exit 0 (`./buildconf` + `./configure --host=arm-none-eabi ...`
  succeeded; `config.status` generated `main/php_config.h`, `Zend/zend_config.h`,
  `main/build-defs.h` etc.).
- `php`: exit 0. `make` compiled all PHP objects and linked
  `build/php-src/.libs/libphp.a`; `cmake`/`ninja` then configured and
  built `platform/pico`'s `microphp` target, producing
  `build/platform/microphp.elf`/`.bin`/`.hex`/`.uf2`.
- `compile_commands.json`: confirmed **exactly 33** `-DMICROPHP_DIAG_*=1`
  definitions reach `main_php.c`'s compile command — the identical set
  listed in `reviews/233-patch-inventory.md` §3.
- `arm-none-eabi-nm -u build/platform/microphp.elf | wc -l` → **0**
  unresolved symbols.
- `arm-none-eabi-size build/platform/microphp.elf`:
  text **2320228**, data **0**, bss **93464**, dec **2413692**, hex
  **24d47c** — **identical** to the known-good Stage 227 baseline
  (reviews/227) on every field.
- `MICROPHP_SCRIPT` symbol size: **0x4d = 77 bytes**, unchanged.
- Total `MP:*` marker strings in the ELF: **66**, unchanged from the
  known-good baseline; spot-checked 11 named markers
  (`MP:IC:ARENA`, `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, `MP:HE:AUTOGLOBALS`,
  `MP:ZC:AST`, `MP:ZC:PARSE:B`/`:A`, `MP:ZC:OPARR:B`/`:A`,
  `MP:ZC:STMT:B`/`:A`) each appear **exactly once**.
- UF2: `build/platform/microphp.uf2`, **4,633,088 bytes** — identical
  size to the known-good artifact. SHA-256:
  `7554c12a34bb677d632e1f52619082f46c0c55047d1c435f219c274a8de51342` —
  **differs** from the known-good `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`,
  consistent with build metadata (timestamps, build IDs) rather than any
  source difference, per reviews/236's own instruction not to require
  hash equality for a build whose source content has been shown identical
  (§6) and whose compiled size/symbols/markers match exactly (above). This
  build superseded the previously-retained `build/platform/microphp.uf2`
  on disk (`build/` is gitignored and disposable); the superseded
  artifact's hash and size remain recorded in writing in reviews/227,
  230, 233, 235, and 236 regardless.
- **No hardware flash was performed.**

## 8. Documentation updates

- `scripts/build.sh`: corrected the source-location comment per
  reviews/236's minor finding, and rephrased for the retirement —
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`'s historical implementation
  is now named as kept at `patches/retired/032-request-startup-heap-reports.patch`
  (not "remains available in the active build", since it no longer does);
  `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` (still active, off-by-default)
  correctly named as living in `Zend/zend.c` (patches/033). Comment-only;
  `bash -n scripts/build.sh` passes.
- `PORTING.md`: added one bullet recording the retirement, the Test 2
  misplacement finding, and a pointer to this review, per reviews/237's
  instruction to keep the retirement discoverable.
- `patches/retired/README.md`: added, explaining retirement criteria and
  naming the three files and this stage's finding.

## 9. Verification summary

- `bash -n scripts/build.sh`: pass.
- `git diff --check`: **one warning**, `patches/041-skip-embed-dl-function.patch:126: space before tab in indent.` —
  inspected directly: this is a context line (`	}`, a tab-indented closing
  brace) carried over unchanged from the original patch's own hunk. The
  identical byte pattern (one space from the diff's context marker,
  followed by a tab from the real C source's indentation) already exists,
  unflagged by this same check, in multiple **already-committed** patch
  files (confirmed: `patches/034-small-compiler-arena-diag.patch` and
  `patches/044-small-vm-stack-diag.patch` each already contain 4 such
  lines; patch 041's own prior committed version had the identical
  sequence on now-unchanged lines). This is inherent to representing
  tab-indented C source as diff context inside a text patch file, not a
  real whitespace defect — rewriting it to avoid the warning would make
  the patch no longer match the real source's indentation. Not fixed, for
  that reason.
- `git status --short` after staging: only the intended files —
  `patches/series` (modified), `patches/041-skip-embed-dl-function.patch`
  (modified), `patches/032/039/040-...patch` (renamed into
  `patches/retired/`), `patches/retired/README.md` (added),
  `PORTING.md` (modified), `scripts/build.sh` (modified).
- No `php-src/` change (clean, pinned throughout). No Pico hardware
  touched.

## Acceptance and handoff

- Patches 032, 039, and 040 retired together, preserved under
  `patches/retired/` per the user's preference, with their mutual
  dependent (041) rebased to a minimal, verified-equivalent form.
- The bounded scope held: no other patch needed touching, no broad
  rewrite occurred, and the one real dependency (041) required only the
  single-hunk rebase anticipated.
- Reapplication (56/56, `--fuzz=0`), placement verification, preprocessed-
  source equivalence, and a full official-pipeline build (identical ELF
  size/symbols/markers, UF2 size; hash intentionally not required to
  match) all pass.
- Per instructions: **no hardware flash in this stage.** Hardware
  regression testing is the next step, once the user is ready to
  reconnect the Pico board, and should be a separate stage/review before
  any further cleanup proceeds.
