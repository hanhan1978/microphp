# Retired patches

Patches here are **excluded from `patches/series`** and are not applied by
`scripts/apply-patches.sh`. They are kept in the working tree, with their
original filenames unchanged, rather than deleted, so their content stays
directly visible without digging through Git history.

A patch is retired only after confirming every one of its hunks sits behind
a `MICROPHP_DIAG_*` compile-time flag that is absent from the hardware-
validated, known-good 33-flag build (see `reviews/233-patch-inventory.md`
§3 for the full list), with zero unconditional (always-compiled) lines.
Retiring such a patch changes nothing about the known-good build's compiled
behavior.

## Retired in reviews/238

- **`032-request-startup-heap-reports.patch`** — off-by-default
  `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` telemetry in
  `main/main.c`'s `php_request_startup()`. Confirmed: every hunk is behind
  `#ifdef MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS`, zero removed or
  unconditional lines.
- **`039-post-minit-heap-reports.patch`** and
  **`040-extend-post-minit-heap-reports.patch`** — off-by-default
  `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS` telemetry in `main/main.c`'s
  `php_module_startup()` and `sapi/embed/php_embed.c`. Confirmed: every
  hunk in both is behind `#ifdef MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`,
  zero removed or unconditional lines.

**Important finding from this retirement (see
`reviews/238-retire-inactive-post-minit-diagnostics.md` for full
evidence):** removing patch 032 alone from `patches/series` and reapplying
the remaining stack with `patch --fuzz=0` does **not** fail loudly. Patch
040 fails outright, but patch 039 silently re-applies its
"before/after `zend_finalize_system_id`" markers to the *wrong* location in
`main/main.c` — a textually similar but unrelated
`zend_interned_strings_switch_storage(1)` / `#if ZEND_RC_DEBUG` block,
roughly 90 lines away from the real `zend_finalize_system_id()` call. A
clean `patch` exit code alone is not sufficient evidence that a patch
removal left the remaining stack correctly placed; this is why 032, 039,
and 040 were retired **together** in one stage, with their mutual
dependency (patch 041's declaration) rebased in the same stage rather than
assessed patch-by-patch in isolation.

Patch **`041-skip-embed-dl-function.patch`** (still active, in
`patches/`, not here) was rebased in the same stage: it originally widened
patch 039's extern declaration of `microphp_heap_report()` in
`sapi/embed/php_embed.c`. It now supplies its own standalone declaration,
guarded solely by `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`, with no other
behavior change.

To reuse a retired diagnostic (e.g. to re-investigate the telemetry it
provided), move the file back into `patches/`, add its line back to
`patches/series` in its original numeric position, and re-verify the
patch stack reapplies cleanly before rebuilding. **A clean `patch` exit
code alone is not enough** — the finding above is precisely that a
successful-looking reapplication can still place a hunk at the wrong
location; re-verify the restored patch's actual markers/declarations
land next to the real call sites they document (e.g. by grepping the
regenerated `build/php-src` for the marker text and checking its
surrounding lines), not just that `scripts/apply-patches.sh` exits 0.

**Restoring `039-post-minit-heap-reports.patch` specifically also
requires reviewing (and likely rebasing) `patches/041-skip-embed-dl-function.patch`.**
Patch 041 originally widened 039's extern declaration of
`microphp_heap_report()` in `sapi/embed/php_embed.c`; Stage 238 rebased
it to supply its own standalone declaration instead, guarded solely by
`MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION`, so that it no longer depends on
039. Reintroducing 039 as-is will leave two separate declarations of
the same `extern` in that file once both flags are active together
(harmless at the preprocessor level since both are mere declarations of
the same signature, but redundant and a sign the two patches have
drifted apart) — review whether 041 should be reverted to its
pre-Stage-238 form or left as the now-independent version before
re-adding 039 to `patches/series`.
