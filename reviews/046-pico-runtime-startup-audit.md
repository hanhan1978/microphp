# Stage 046 (reviews/045 next stage) — Pico runtime startup audit and phase-marker instrumentation

Date: 2026-09-09

Status: firmware still builds and links cleanly (all four outputs
regenerated, zero unresolved symbols, unchanged FLASH/RAM headroom).
`php.ini` discovery is now explicitly disabled via the supported
embed-SAPI configuration field, and fine-grained, flushed phase markers
now cover every internal step of `php_embed_init()`/
`php_module_startup()`/`php_embed_shutdown()`. **The new instrumented
firmware has not yet been flashed or observed on real hardware**: the
Pico 2 W is present but currently running the prior (Stage 44,
uninstrumented) firmware in application-USB mode, not BOOTSEL mode, and
flashing a new UF2 requires a manual BOOTSEL button action this stage
cannot perform remotely. This stage's own re-capture of the
already-running firmware's serial output (see below) independently
corroborates reviews/045's reported hang location.

## Result

- `platform/pico/main_php.c` now sets `php_embed_module.php_ini_ignore =
  1;` before calling `php_embed_init()`, using the supported embed-SAPI
  configuration field rather than relying on repeated failed `stat()`
  calls through `platform/pico/posix_shims.c` as normal configuration.
- `patches/019-embed-startup-phase-markers.patch` (new, `php-src`) adds
  temporary, explicitly-flushed diagnostic phase markers at every
  internal step of `sapi/embed/php_embed.c`'s `php_embed_init()`/
  `php_embed_shutdown()` and `main/main.c`'s `php_module_startup()`.
- The embedded test script now exercises arithmetic, string functions,
  arrays, a named function call, and a closure with a loop, printing one
  `MICROPHP_CHECK_OK`/`MICROPHP_CHECK_FAILED` line per check and exactly
  one of `MICROPHP_RUNTIME_OK` (only if every check passed) or
  `MICROPHP_RUNTIME_FAILED` at the end.
- All nineteen patches apply cleanly; `libphp.a` builds; the Pico
  firmware link succeeds; `microphp.elf`/`.uf2`/`.bin`/`.hex` are all
  regenerated; `arm-none-eabi-nm -u` on the final ELF is still empty
  (zero unresolved symbols); FLASH usage is 2,695,436/4,194,304 bytes
  (64.3%, 1,498,868 free — 2,000 bytes more than Stage 44's image, from
  the added diagnostic string literals); main-bank RAM usage is
  unchanged at 104,852/524,288 bytes (20.0%, 419,436 free); no
  FLASH/RAM overflow diagnostic appeared.
- `git -C php-src status --porcelain` (the real pinned submodule) is
  empty throughout.
- **No new firmware was flashed.** The Pico 2 W is present and positively
  identified (see below) but is currently running the prior,
  uninstrumented Stage 44 UF2, not this stage's newly built one — see
  "Device discovery result" for the exact manual action needed to
  resume.

## Starting point

`reviews/045-codex-review-pico-compat-layer.md` accepted Stage 44's
first successful firmware link and directed moving to startup hardening
and real Pico 2 W runtime validation. It included a "First hardware
observation" section from a session between Stage 44 and this review: the
user flashed the Stage 44 UF2 to a positively-identified Pico 2 W and
captured serial continuously across a power cycle, observing exactly one
line —

```
MicroPHP: initializing PHP (embed SAPI)...
```

— with no further output, no failure/success/shutdown line, and no
reboot loop. This proves entry into `main()`, Pico stdio init, the
2-second startup delay, and the print immediately before
`php_embed_init()`, and localizes the first runtime blocker inside
`php_embed_init()` itself without further distinguishing a hang, silent
fault, bailout, or allocator exhaustion.

## Startup audit (per the review's item 1)

Traced the retained path from `main()` through `php_embed_shutdown()`,
reading `sapi/embed/php_embed.c` and `main/main.c`'s
`php_module_startup()` directly rather than assuming their structure:

1. `main()` (`platform/pico/main_php.c`): `stdio_init_all()`,
   `sleep_ms(2000)`, print — all confirmed reached (per the captured
   transcript).
2. `php_embed_init()` (`sapi/embed/php_embed.c`), in order:
   - `signal(SIGPIPE, SIG_IGN)` — a real libc call; resolves fine (not
     one of the 30 symbols this project had to implement, so some
     definition already exists in this toolchain/Pico SDK).
   - `zend_signal_startup()` — confirmed a **no-op macro** on this
     target: `main/php_config.h` has `/* #undef ZEND_SIGNALS */`, and
     `Zend/zend_signal.h`'s `#else /* ZEND_SIGNALS */` branch defines
     `#define zend_signal_startup()` with an empty body. Not a
     candidate for the hang.
   - `sapi_startup(&php_embed_module)` — zeroes SAPI globals; no
     filesystem/environment access.
   - Sets `ini_entries`, `additional_functions`,
     `executable_location` — plain struct-field assignments, no I/O.
   - `php_embed_module.startup(&php_embed_module)` → `php_embed_startup()`
     → `php_module_startup(sf, NULL)` — the first call that reaches
     filesystem-adjacent code (see below); this is the largest single
     step and the most likely location for the observed hang.
   - `php_request_startup()` (RINIT) — runs every registered
     extension's `RINIT`; reached only if MINIT above succeeds.
3. `php_module_startup()` (`main/main.c`), in order (the filesystem/
   environment-relevant steps):
   - `sapi_activate()` — `php_embed_module.activate` is `NULL` in the
     module struct literal, so this is framework bookkeeping only.
   - `zend_startup(&zuf)` — the Zend engine's own core startup (memory
     manager already selected as the no-mmap system allocator since
     `patches/015`; class/function tables; no filesystem access).
   - `tzset()` (guarded `#if HAVE_TZSET`) — reads timezone environment
     state; not one of the 30 implemented symbols, so it must already
     resolve via newlib/Pico SDK; not otherwise investigated further
     this stage since it is not on `platform/pico/posix_shims.c`'s
     symbol list.
   - `php_init_config()` — **the filesystem-relevant step this stage's
     `php_ini_ignore = 1` change targets.** Reading `main/php_ini.c`
     directly: without `php_ini_ignore`, this function would probe
     `php_ini_path_override`, an environment variable
     (`PHPRC`/`PHP_INI_SCAN_DIR`), the current working directory
     (`VCWD_GETCWD`/`chdir`-adjacent, which now honestly succeed for
     `"/"` via `platform/pico/posix_shims.c`), and a hardcoded default
     path — each requiring a `stat()`/`fopen()` call that
     `posix_shims.c` makes fail immediately and honestly (`ENOENT`), so
     this was very unlikely to be an infinite loop, but it was still
     unnecessary, misleading work on a target that will never have a
     real `php.ini`, and the review explicitly asked for the supported
     field instead of relying on that failure path. Setting
     `php_embed_module.php_ini_ignore = 1` (read by `php_ini.c` at three
     separate points, confirmed via `grep`) skips essentially all of it.
   - `zend_startup_modules()` — runs every registered extension's
     `MINIT` in turn (`ext/date`, `ext/pcre`, `ext/hash`, `ext/json`,
     `ext/random`, `ext/reflection`, `ext/spl`, `ext/standard`,
     `ext/uri`). This is the largest remaining unknown: a hang inside
     any one extension's MINIT would be indistinguishable from a hang
     inside `php_init_config()` without a marker in between them, which
     this stage now provides — but does not further subdivide by
     individual extension, a deliberate scope limit (see below).
   - `zend_post_startup()` — finalizes engine startup after all
     extensions are registered.
4. `php_request_startup()` (RINIT) — runs every extension's `RINIT`;
   `ext/standard`'s own RINIT touches environment variables
   (`php_import_environment_variables`, called from
   `php_embed_register_variables`, itself only invoked later when a
   superglobal is actually accessed) but not the filesystem directly.
5. `zend_eval_string()` — compiles and executes the embedded script;
   already has before/after markers in `main_php.c` from Stage 016
   onward, now supplemented by the script's own per-check output.
6. `php_embed_shutdown()` — RSHUTDOWN, MSHUTDOWN, SSHUTDOWN in sequence;
   now individually marked.

**The Pico allocator** (`-Wl,--wrap=malloc -Wl,--wrap=calloc
-Wl,--wrap=realloc -Wl,--wrap=free`, from `pico_malloc`, backed by
`_sbrk`) was not re-investigated this stage: it was already validated at
link time by the dedicated `microphp_allocator_probe` target
(`reviews/018-execution-status-and-heap-probe.md`) and is unmodified
since. If the phase markers below eventually show a hang or crash deep
inside a MINIT/RINIT call rather than at one of the checkpoint
boundaries, exhausting or corrupting this allocator (e.g. from PHP's
early zend_alloc chunk requests) becomes the next most likely
explanation and should be investigated directly at that point, not
guessed at now.

## Chosen change

- **`platform/pico/main_php.c`**: `php_embed_module.php_ini_ignore = 1;`
  set immediately before `php_embed_init()` (review item 2); an
  `fflush(stdout)` added after every existing `printf()` (previously
  only relying on this target's newlib treating USB CDC stdio as a tty
  — confirmed true via `pico_clib_interface/newlib_interface.c`'s
  `_isatty()` — for line-buffered auto-flush on `\n`, kept as a
  documented assumption but no longer solely relied upon); the embedded
  script rewritten per review item 3 (arithmetic, `strtoupper()`,
  `count()`, a named function call, a closure with a loop, ending in
  `MICROPHP_RUNTIME_OK`/`MICROPHP_RUNTIME_FAILED`).
- **`patches/019-embed-startup-phase-markers.patch`** (`php-src`,
  temporary diagnostic instrumentation, explicitly labeled as such in
  both files' comments): `sapi/embed/php_embed.c` gains markers around
  signal startup, `sapi_startup()`, MINIT, RINIT, and each of
  RSHUTDOWN/MSHUTDOWN/SSHUTDOWN; `main/main.c`'s `php_module_startup()`
  gains markers after `sapi_activate()`, after `zend_startup()`, after
  `php_init_config()`, after `zend_startup_modules()`, after
  `module_initialized = true`, and after `zend_post_startup()`. Every
  marker is `printf(...)` immediately followed by `fflush(stdout)`.

No PHP feature, configuration default, or runtime behavior is changed by
either change beyond disabling ini-file search (an explicit,
already-intended target property, not a workaround) and printing
diagnostic lines.

## Patch dependencies

`patches/019` is independent of every prior patch — it only adds
`printf`/`fflush` calls, touching no logic any other patch depends on.

## Device discovery result (per review items 7-10)

Identified via `lsusb` and `/dev/serial/by-id/`:

- USB device: `Bus 001 Device 009: ID 2e8a:0009 Raspberry Pi Pico`
  (application-mode identity, matching reviews/045's own identification
  of the same physical board, serial `74CBADE893B9FB1E`).
- USB CDC serial node:
  `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00` →
  `/dev/ttyACM0`.
- The board is **not** in BOOTSEL mode (no `2e8a:000f` USB ID, no
  mounted `RPI-RP2` volume) — it is currently running the previously
  flashed Stage 44 firmware (the uninstrumented image; this stage's
  newly built, instrumented UF2 has not been transferred to it).
- Permission check: `/dev/ttyACM0` is owned `root:dialout` mode
  `crw-rw----`; the `hanhan` account used for this session's shell
  access is in `adm, cdrom, sudo, dip, plugdev, users, lpadmin, docker`
  but **not** `dialout`, so a plain (non-root) serial read/write from
  this account is denied. Passwordless `sudo` is available for this
  account, which was used (see below) for a bounded, read-only
  diagnostic capture; no group membership or permission was changed,
  per the review's explicit instruction not to apply broad permission
  changes.
- `picotool` is present inside the Docker builder image only (used
  earlier for `.uf2`/`.hex` generation and `arm-none-eabi-nm`/`-size`);
  it is not installed on the host, and the builder container has no USB
  device access (`compose.yml`'s `builder` service sets
  `network_mode: none` and declares no `devices:`/`--privileged`), so
  flashing must happen from the host directly, using either the
  standard BOOTSEL mass-storage drag-and-drop or a host-installed
  `picotool`.

**Independent corroboration of reviews/045's finding**: using `sudo
timeout 8 cat /dev/ttyACM0`, this stage captured **zero bytes** of
output from the currently-running (Stage 44) firmware across an 8-second
window. Since that firmware's `main()` loop reprints a `MicroPHP: halted
(embed_status=...)` line every 5 seconds once it reaches its final
fallback loop, a genuinely silent 8-second window is exactly what
reviews/045's own transcript predicts if the board is still parked
inside `php_embed_init()` and has never reached that loop: it
independently confirms, from a fresh capture rather than only the
review's own quoted transcript, that the board remains stuck at the same
point since it was last flashed.

**Exact manual action needed to resume**: this stage cannot enter BOOTSEL
mode without a physical button press.

1. Disconnect the Pico 2 W's USB cable.
2. Press and hold the BOOTSEL button, then reconnect the USB cable while
   still holding it; release once connected. The board will enumerate as
   a USB mass-storage drive named `RPI-RP2` (USB ID `2e8a:000f`).
3. Copy this stage's freshly built `build/platform/microphp.uf2` onto
   that drive (drag-and-drop, or `cp build/platform/microphp.uf2
   /media/<user>/RPI-RP2/` on Linux). The board flashes and automatically
   reboots into the new, instrumented firmware.
4. Capture serial from
   `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00` (baud
   rate is not meaningful over USB CDC-ACM; any common terminal
   setting works), e.g. `sudo cat
   /dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00`, or
   grant the operating account `dialout` group membership first if a
   persistent, non-`sudo` capture setup is preferred (a decision left to
   the user, not applied here).
5. Preserve the complete transcript from first boot; the new phase
   markers should narrow the hang to one of: before `zend_signal_startup()`
   (would mean the hang is in `signal()` itself, unlikely but now
   distinguishable), `sapi_startup()`, `zend_startup()` (Zend engine
   core / allocator), `php_init_config()` (should now complete
   near-instantly with `php_ini_ignore` set — if it still hangs here,
   the ini-search bypass itself, or something else, is not taking
   effect), `zend_startup_modules()` (one of the retained extensions'
   `MINIT`), `zend_post_startup()`, `php_request_startup()` (RINIT), the
   script evaluation itself (already marked since Stage 016), or
   shutdown.

## Runtime acceptance criteria

Not yet evaluable — no new firmware has been flashed or observed. This
stage's own build/link verification (all four outputs, zero unresolved
symbols, unchanged headroom) is the extent of what could be confirmed
without the manual BOOTSEL action above.

## Scope limits observed

Per the review's explicit prohibitions: no filesystem, networking,
external memory, LTO, or new PHP feature was added; the compatibility
layer (`platform/pico/posix_shims.c`) was not weakened or altered to
make any test pass — it was not touched at all this stage. The phase
markers are explicitly temporary diagnostic instrumentation, labeled as
such in both patched files and this review, intended for removal once
runtime startup is validated (per reviews/045's own review comment: "Keep
this behavior documented and revisit it when the PHP snapshot changes" —
applied here to the diagnostic markers' own lifecycle, not the
compatibility layer). `zend_startup_modules()` was deliberately NOT
further subdivided into one marker per extension this stage: doing so
would mean patching (or otherwise instrumenting) each of `ext/date`,
`ext/pcre`, `ext/hash`, `ext/json`, `ext/random`, `ext/reflection`,
`ext/spl`, `ext/standard`, and `ext/uri`'s individual `MINIT` entry
points, a much larger and more invasive change than "the narrowest
practical sub-stages" calls for before even knowing whether the hang is
inside `zend_startup_modules()` at all — deferred to a follow-up stage
if the next captured transcript shows the hang is indeed within that
call.

## Next stage

Perform the manual BOOTSEL action documented above, flash this stage's
`build/platform/microphp.uf2`, and capture the complete first-boot
serial transcript. If the hang has moved or resolved, report exactly
which marker is now last-seen and proceed accordingly (per-extension
MINIT subdivision if it is now isolated to
`zend_startup_modules()`; RINIT/allocator investigation if past MINIT;
runtime acceptance-criteria evaluation if `MICROPHP_RUNTIME_OK` is
reached). If access to `/dev/ttyACM0` remains the practical blocker
rather than firmware behavior, either request `dialout` group membership
for the operating account or continue using `sudo` for each capture, per
the user's preference — not decided in this stage.
