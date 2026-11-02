# Stage 008 — Milestone 1 patch inventory

Read `PLAN.md`, `AGENTS.md`, `PORTING.md`, `reviews/230-codex-review-stage-227-hardware.md`, and `reviews/232-codex-review-stage-227-repeat.md` before starting. Work only on this stage.

## Starting point

The annotated tag `milestone-1-php-execution` marks the known-good Milestone 1 baseline at commit `13ea4b16f1c34bb7420a27a7a84b5e3f8f412ec3`. The 77-byte embedded PHP script printed `MICROPHP_RUNTIME_OK` on two ordinary Pico 2 W boots. The captured serial logs establish successful script execution and request shutdown, but do not establish completion of `php_embed_shutdown()`. The validated UF2 SHA-256 was `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9` for that exact build; a fresh build may differ because of build metadata.

## Objective

Inventory the 59 patches and the enabled diagnostic flags so that subsequent cleanup can be planned without losing a working runtime change or the evidence needed to diagnose regressions. This stage is documentation and analysis only.

## Required work

1. Confirm the branch, clean working tree, tag target, pinned `php-src` commit, and the exact entries in `patches/series`. Do not reset, rebase, or alter the known-good tag.
2. For **each** patch in `patches/series`, record in `reviews/233-patch-inventory.md`:
   - patch number/name and the PHP source files it changes;
   - its present role: required porting fix, feature omission, memory reduction, diagnostic marker/report, or a mixture (multiple roles are allowed);
   - the specific reason it was introduced, with a pointer to the relevant review/`PORTING.md` evidence;
   - dependencies on earlier patches, build flags, or later code; and
   - a disposition: retain as-is, candidate for a later focused cleanup, or investigate further. Do not equate a `-diag` filename with safe removal.
3. Inventory the `MICROPHP_DIAG_*` definitions used by the known-good 33-flag quiet build. Distinguish tracing-only flags from flags that alter module selection, allocation sizes, or execution behavior. Identify the two verbose heap-report flags deliberately omitted from the successful build. Cite the source of the exact build profile; do not infer it solely from patch names.
4. Check whether `patches/series` has missing, duplicate, out-of-order, or unreferenced `.patch` files. Verify that the unchanged patch stack applies cleanly from the pinned, clean PHP submodule using the repository's normal patch preparation path. Record command, exit status, and any limitation. A full PHP/Pico rebuild and hardware flash are not required for this documentation-only stage.
5. Recommend **one small, reviewable cleanup stage** to do next. Name the exact patches/flags involved, the proposed behavior after cleanup, the baseline comparison and build checks, and what Pico hardware evidence would be needed. If no removal is demonstrably safe yet, recommend the smallest experiment that would settle it.
6. Record the inventory and findings in `reviews/233-patch-inventory.md`. Do not edit `patches/`, `patches/series`, `php-src/`, firmware code, build scripts, or `PORTING.md` in this stage.

## Acceptance and handoff

- All 59 patches and the known-good diagnostic profile are accounted for; mixed diagnostic/behavioral patches are explicitly called out.
- The patch stack reapplication result is reported with its exit code. No compile, link, or hardware success is claimed from an inventory-only check.
- The next proposed cleanup is narrow enough to implement and review as a separate stage.
- Run `git diff --check`, inspect the staged diff, commit only the inventory report, and confirm the working tree is clean. Report commit SHA and stop for Codex/user review. Do not start cleanup or Milestone 2 automatically.
