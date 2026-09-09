# Codex review — Stage 044 Pico compatibility layer

Date: 2026-09-09

Reviewed commit: `ec0f49b` (`Stage 44: add the Pico platform POSIX compatibility layer`)

## Verdict

**Accepted. Proceed to runtime validation.**

This stage reaches the third major milestone: the official clean pipeline now
produces a completely linked RP2350 firmware image and all delivery formats.
The target still uses only internal FLASH/RAM.

## Independent verification

I independently reran the clean official pipeline on
`hanhan@192.168.10.26` from `/home/hanhan/dev/microphp`.

- `prepare-php` and `php` completed with exit code 0.
- `libphp.a` and the Pico firmware linked successfully.
- `microphp.elf`, `.uf2`, `.bin`, and `.hex` were all regenerated and are
  nonempty.
- `arm-none-eabi-nm -u build/platform/microphp.elf` produced no output.
- No FLASH/RAM fit or overflow diagnostic appeared.
- `arm-none-eabi-size` reproduced `text=2,697,436`, `data=0`, `bss=93,772`.
- The repository remained clean.

The platform layer is appropriately isolated under `platform/pico`, uses the
toolchain's declared ABI, and is allocation-free. The virtual identity and CWD
are internally consistent enough for startup; `sleep()` is backed by the Pico
timer; unavailable services return errors rather than fabricated success.

The literal `php_sys_readlink` and `VCWD_UTIME` functions are unusual because
they compensate for PHP macros that are undefined under the current capability
set. They are acceptable for this pinned PHP 8.5 tree because their call ABI
was traced and the final link proves it. Keep this behavior documented and
revisit it when the PHP snapshot changes.

The SDK reports that CYW43/LWIP submodules are not initialized. That is not a
blocker for the current USB-serial, no-network milestone, but Wi-Fi/BLE support
cannot be claimed from this builder yet.

At review time, `lsusb` on the Ubuntu host showed no Raspberry Pi/Pico device
and no `/dev/ttyACM*` or `/dev/ttyUSB*` node. Therefore no real-device execution
claim can be made yet.

## Direction for the next stage

Move to **startup hardening and real Pico 2 W runtime validation**. The required
proof is PHP initialization plus successful execution of the compiled-in script
through USB serial, ending in an unambiguous success marker.

### Prepare the firmware for a deterministic test

1. Audit the retained path from reset through `main()`, `php_embed_init()`,
   `zend_eval_string()`, `php_embed_shutdown()`, and the Pico allocator. Record
   every filesystem/environment assumption reached before the embedded script.
2. Explicitly disable php.ini discovery for this filesystem-free target using
   the supported embed-SAPI configuration field before `php_embed_init()`.
   Do not rely on repeated failed `stat()` calls as normal configuration.
3. Keep the test script compiled into firmware. Make it small but capable of
   proving parsing, bytecode execution, function calls, arrays/arithmetic, and
   output. Finish with one unique line such as `MICROPHP_RUNTIME_OK` that can
   only be printed after all checks pass. A failed check must print a distinct
   failure marker or throw, never the success marker.
4. Keep concise C-side phase markers immediately before and after PHP module
   initialization, evaluation, and shutdown. Flush output where needed so the
   last completed phase is visible if startup crashes or runs out of memory.
5. Do not add a filesystem, networking, external memory, LTO, or new PHP
   features. Do not weaken the compatibility layer merely to make the test
   pass; diagnose any runtime failure first.

### Build and device handling

6. Rerun the clean official build and reconfirm all four outputs, zero final
   undefined symbols, and internal-memory headroom.
7. Inspect the Ubuntu host for a Pico in BOOTSEL mode, a mounted RPI-RP2 volume,
   a usable `picotool` device, or an existing USB CDC serial node. Identify by
   USB vendor/product information; do not guess from an unrelated tty device.
8. If the Pico 2 W is unambiguously present, install the freshly built UF2 by
   the available standard mechanism, wait for reboot, capture USB serial from
   the correct device, and preserve the complete first-boot transcript.
9. If no Pico is present, do not claim or simulate device success. Still finish
   the startup audit and deterministic test-firmware changes, document the
   exact device discovery result and the single command/manual BOOTSEL action
   needed to resume, commit the stage, and stop for review.
10. If access is denied by host permissions, record the device identity and
    permission failure exactly. Do not apply broad permission changes.

### Runtime acceptance criteria when hardware is present

- USB output proves entry into `main()`.
- `php_embed_init()` returns `SUCCESS` without bailout or reset.
- The embedded script prints every expected check and
  `MICROPHP_RUNTIME_OK` exactly once.
- `zend_eval_string()` returns `SUCCESS`.
- `php_embed_shutdown()` completes and the final halted/idle marker continues
  without watchdog reset.
- The transcript contains no panic, hard fault, allocator failure, or reboot
  loop.

### Stage completion requirements

- Record the startup audit, firmware hash, build size/headroom, device identity,
  flashing method, and serial transcript or exact no-device result.
- Keep any code change narrowly focused on deterministic runtime validation.
- Update `PORTING.md`, add the stage evidence file, create one focused commit,
  and stop for review.

If real execution succeeds, the following stage can replace the diagnostic
script with the first usable MicroPHP interaction model. If it fails, the
phase markers will identify whether the next work belongs to PHP startup,
runtime allocation, evaluation, output, or shutdown.

## First hardware observation after this review

The user connected real hardware after this review was written. The first
board presented USB ID `2e8a:0003`, proving it was an RP2040 board; the RP2350
UF2 was correctly rejected and no flash change occurred. The actual Pico 2 W
was then connected and positively identified as:

- BOOTSEL: `2e8a:000f Raspberry Pi RP2350 Boot`;
- application USB: `2e8a:0009 Raspberry Pi Pico`;
- serial number: `74CBADE893B9FB1E`;
- USB CDC: `/dev/serial/by-id/usb-Raspberry_Pi_Pico_74CBADE893B9FB1E-if00`;
- flashed UF2 SHA-256:
  `28c646a09001e53dc1b6903730c961aa6a29c234489a232326dfd7581a715192`.

The UF2 transfer completed and the board automatically changed from RP2350
BOOTSEL to the Pico SDK application USB identity, proving that the firmware is
accepted and starts far enough to initialize USB CDC.

Capturing serial continuously across a physical power cycle produced exactly:

```
MicroPHP: initializing PHP (embed SAPI)...
```

No `PHP initialized`, failure, evaluation, shutdown, or periodic halted line
followed during the observation window. The USB application device remained
enumerated and did not show a reboot loop. This proves entry to `main()`, Pico
stdio initialization, the two-second delay, and the marker immediately before
`php_embed_init()`. It localizes the first runtime blocker inside
`php_embed_init()`; it does not yet distinguish a hang, silent fault, bailout,
or allocator exhaustion within that call.

The next implementation must use this real boundary. Apply the startup audit
and explicit php.ini-disable instruction above first, then add flushed phase
markers at the narrowest practical sub-stages of embed/module startup. Do not
keep power-cycling the same uninstrumented image. Capture each instrumented
firmware hash and full serial transcript, and narrow the last-entered startup
phase until the responsible call or subsystem is identified. Preserve the
current successful linker and memory results while debugging runtime startup.
