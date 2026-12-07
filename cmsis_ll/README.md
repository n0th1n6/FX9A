# FX-9A — standalone CMSIS-Core / STM32F1 LL firmware

Development branch: `cmsis-ll-port`. The `master` branch retains the
previously tested Mbed CE firmware. Do **not** merge or flash the experimental
image before hardware review.

## Software architecture

The full FX-9A application now has its own startup, vector table, 16 MHz HSE /
72 MHz PLL setup, an explicit ADC /6 prescaler (12 MHz ADC clock), linker
script and main loop. The independent full firmware
uses neither Mbed CE nor any old STM32 Standard Peripheral Library **source or
header** file.

The project uses pinned official vendor components:

| Component | Version | Source |
| --- | --- | --- |
| CMSIS-Core | `5.9.0` | `ARM-software/CMSIS_5` |
| STM32F1 CMSIS device | `v4.3.5` | `STMicroelectronics/cmsis-device-f1` |
| STM32F1 LL driver headers | `v1.1.10` | `STMicroelectronics/stm32f1xx-hal-driver` |

These files are fetched into the ignored `cmsis_ll/vendor/` directory.
They are **not** copied into the repository. The selected MCU is
`STM32F103xE`, with a 16 MHz HSE.

The complete application now calls CMSIS and the official STM32F1 LL APIs directly. The obsolete project-owned compatibility drivers and the entire `cmsis_ll/compat/` directory have been deleted. Native peripheral logic lives in the `cmsis_ll/app/` sources, while `board/ll_pins.h` converts board signal bitmasks to the STM32F1 LL pin-selection encoding.

The native application calls CMSIS/STM32F1 LL directly. Module ownership is
listed in the **BSP module ownership** section below. The board-facing
peripheral drivers still include the following subsystems:

| Module | Direct CMSIS/LL responsibility |
| --- | --- |
| `app/bsp_board.c`, `app/bsp_key.c` | GPIO, AFIO, EXTI and CMSIS interrupt priorities |
| `app/bsp_timer.c`, `app/bsp_pwm.c` | TIM2/TIM3/TIM4, encoder scheduling and sidetone |
| `app/bsp_adc.c` | ADC1 scan and DMA1 circular samples |
| `app/bsp_usart.c` | USART1 and DMA1 CH4 for CAT |
| `app/bsp_ad9834.c`, `app/bsp_ad9951.c` | DDS GPIO controls |
| `app/i2c.c`, `app/bsp_oled.c` | EEPROM bus and OLED bit-banged I/O |
| Other `app/bsp_*.c` | Amplifier, audio, VFO input and other board peripherals |

`RadioStation/BSP/` retains source files inherited from the original
firmware for reference; the independent CMake target explicitly selects its
native LL counterparts. The original `master` branch remains the known-good
Mbed CE reference.

## BSP module ownership

The reference Mbed split was committed to `master` as
[`987fc770`](https://github.com/n0th1n6/FX9A/commit/987fc770288486f3634ff295a4780fb50f76a726)
(`partial bsp split`). That commit uses `RadioStation/BSP/radio_*.c`
and preserves its Mbed/StdPeriph build. The independent CMSIS/LL branch uses
native `cmsis_ll/app/` modules instead; **do not copy the old Mbed BSP
implementation into the LL target**.

| Native LL source | Ownership |
| --- | --- |
| `bsp_board.c` | GPIO/power bring-up, peripheral initialization, main-loop scheduler |
| `radio_state.c` | Shared radio state, safe RAM defaults/restore and validation |
| `RadioStation/BSP/settings_store.c` | Versioned CRC32 settings, fixed save snapshot, verified I2C and incomplete-save detection |
| `frequency_state.c` | VFO and memory persistence, band bounds and tuning policy |
| `radio_synth.c` | LO/BFO frequency computation and RX alignment offsets |
| `radio_rf.c` | TX/RX sequencing, CW TUNE, SWR fast ISR and RF trip latch |
| `radio_ui.c` | OLED refresh, RX/TX meter display and held post-TUNE result |
| `radio_controls.c` | Front-panel key dispatch, menu editing, user input state |
| `radio_cat.c` | Deferred CAT command processing and DMA TX orchestration |

The same legacy EEPROM structures and numeric radio-mode values are retained.
The UI receives snapshots from RF state via `RadioRF_HasSample()` and
`RadioRF_LastSample()`. TUNE-start/stop presentation events are delivered
in the main loop, never from the high-rate SWR ISR.

`tests/test_bsp_split.py` enforces each important function's unique owning
module and prevents `bsp_board.c` from becoming monolithic again.
The full build and the production RF interrupt-injection test remain required
after every structural change. This refactor is **software-verified only**;
timing and RF behavior still require controlled physical tests.

## Build

From the repository root with `git`, `cmake`, `Ninja`, Python 3, and
`arm-none-eabi-gcc` installed:

```sh
bash cmsis_ll/vendor/fetch_vendor.sh
cmake -S cmsis_ll -B build-cmsis-ll -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/cmsis_ll/cmake/arm-none-eabi-gcc.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-cmsis-ll
```

The independent build produces **two distinct targets**:

- `fx9a_boot.elf/.bin/.hex`: diagnostic boot image, **not** radio firmware.
- `fx9a_full.elf/.bin/.hex`: complete experimental radio application,
  including RX/TX, VFO, DDS, OLED, CAT, encoder, keyer and EEPROM code.

Both use the current flash base `0x08000000`, 256 KiB flash and 48 KiB RAM,
matching the previous Mbed target assumptions. Verify the actual STM32 chip,
the saved flash image and bootloader regions before programming anything.

## Automated checks

The GitHub Actions workflow `.github/workflows/cmsis-ll-boot.yml`:

1. Downloads vendor packages at the pinned tags.
2. Builds both independent images with ARM GCC.
3. Checks reset vectors, stack addresses and flash image bounds.
4. Checks that the linked full ELF contains the radio/interrupt handlers.
5. Fails if the standalone build includes old Mbed, old CMSIS, or 2009
   StdPeriph headers/sources.
6. Compiles `platform/device_contracts.c`, asserting MCU IRQ positions,
   selected peripheral register offsets and compatibility structure layouts.
7. Runs the existing encoder, frequency and RX-alignment regression scripts.
8. Runs `tests/native_ll_smoke.c` on Linux with vendor LL GPIO code against
   mapped, simulated STM32F1 registers (GPIO pin encoding, timers, DMA, ADC,
   USART and EXTI).
9. Authenticates the reference v0.1.0 BIN by SHA-256 and compares boot vector
   structure. The 53,808-byte v0.1.0 image is the previous Mbed CE release,
   **not** functionally equivalent to the minimal boot image.

The native host test guards STM32F1 LL pin-mask encoding (including high GPIO
pins), timer PWM bit positions, DMA channel programming and USART divisor.
The platform clock initializes SYSCLK to 72 MHz and ADC clock to 12 MHz. Verified CI run:
https://github.com/n0th1n6/FX9A/actions/runs/44703550499

The host register tests cannot model physical clock startup, interrupt timing,
I2C bus transactions, radio RF outputs or analog measurement accuracy. Passing
them is necessary but not sufficient for radio safety.

## Experimental radio features added after the LL migration

The following features have been implemented **only on `cmsis-ll-port`**
and checked with ARM builds and host-model tests. None has been evaluated
on the physical radio yet.

- **Continuous tuning:** BAND long-press settings, item `CONTINUOUS TUNING`.
  ON is the default for old EEPROM records and allows cross-band scanning.
  OFF restricts both front-panel and CAT frequency setting to the selected
  band's frequency limits. The setting is in a formerly reserved byte of the
  original 44-byte menu record, so old EEPROM layouts are retained.
- **Automatic antenna tuner:** Long-press **V/M** in normal VFO mode
  starts a separate `TUNE` state. Any front-panel key, PTT, normal TX
  conflict, severe reflected-power detection, successful tune condition or
  10-second timeout ends it. The dormant Kenwood `CA1;` (start), `CA0;`
  (cancel) and `CA;` (query) commands now work. TUNE physically requests
  LOW power, uses CW carrier keying without changing `RADIO.mode`, and
  restores the user's power setting and RX mode afterward.
  On exit, the original USB/LSB/CW label is explicitly redrawn and the final
  RF-on SWR bar is held for five seconds with a `LAST SWR` marker. This uses
  the existing reflected-detector meter scale, not a calibrated numeric SWR
  ratio. If no sample was captured, `SWR --` is shown. The receive meter then
  resumes; changing frequency, entering settings or transmitting also clears
  the held result. `HI-SWR` warnings remain in their separate screen region.
- **Fast SWR monitoring:** TIM2 samples the reflected-power ADC every
  10 ms independently of OLED refresh. Normal TX requires three consecutive
  high readings (~30 ms); severe readings trigger immediate RF gate removal.
  TUNE has a 400 ms settle period and allows longer ordinary mismatch
  persistence while never disabling the severe-reflection cutoff.
- **TX/RX state:** LO/BFO programmed synchronously before asserting physical
  TX control; on RX return the RF gate drops before restoring receive DDS.
  A provisional 2 ms settling delay is not yet verified with a scope.
  TX gate/MIC enable and TUNE carrier enable each check the SWR latch with
  interrupts briefly masked, preserving the caller's PRIMASK. A trip during
  startup keeps TX inhibited until the existing input-release path clears
  the latch. The production transitions and SWR ISR are exercised with
  injected interrupts by `python3 cmsis_ll/tests/test_rf_protection.py`.
- **Board revisions:** `-DFX9A_BOARD_REVISION=2016_03` (default) or
  `-DFX9A_BOARD_REVISION=ORIGINAL`. Filter select GPIO maps are table driven
  and have per-band host tests. Confirm the *physical* board revision first.
- **Optical VFO acceleration:** enabled by default. Every fine-tuning action
  remains **10 Hz**, regardless of rotation speed. Completed optical cycles
  more than 30 ms apart add no repeats. Cycles 20-30 ms apart schedule one
  extra 10 Hz action; two consecutive intervals of 0-10 ms allow up to three
  queued 10 Hz actions. The main loop services at most one extra action per
  10 ms tick, after the previous frequency refresh. It never drains a burst
  in one pass. The queue is capped at three and expires more than 30 ms after
  the last physical cycle. Reversal, TS changes, invalid phases, lock, menu
  and RIT/XIT operation clear pending repeats. TS alone retains its explicit
  fixed 1 kHz step. Use `--no-vfo-accel` or `-DFX9A_VFO_ACCEL=OFF` to disable
  repeats. Speed thresholds are quantized by the 10 ms clock and require a
  physical feel check. Host tests cover fixed steps, pacing, cancellation,
  queue limits, clock wrap and both optical IRQ paths.
- **DDS:** Integer, rounded 28-bit AD9834 and 32-bit AD9951 FTWs; fixed
  AD9834 12-bit phase conversion. Host tests check reference values.
- **CAT/EEPROM:** Invalid CAT frames are rejected before parsing, CAT
  commands are serviced from the main loop rather than inside a USART ISR,
  IF response offsets and AG volume scaling are corrected, and EEPROM NACK
  paths release I2C with STOP; uninitialized EEPROM read defaults fixed.
  Error recovery and exhaustive CAT compatibility are still open.
- **Meter calibration:** Optional service screens for five S-meter, three
  RF-power and three reflected-power points. These live in a separate
  **30-byte record at EEPROM offset 1104**, with version and CRC16.
  Invalid/absent calibration retains the old display conversions. Calibrated
  readings **never** change the raw PA SWR shutdown thresholds. Edited
  calibration is committed when exiting the BAND settings menu.

**Unverified RF thresholds (provisional raw ADC units):** TUNE success
is reflected ADC ≤75 for 500 ms after initial settling; severe abort at
ADC ≥800; 10-second hard stop. The existing protection menu's trip level
still determines the ordinary mismatch threshold. These values are *not*
calibrated SWR ratios; radio measurements must establish usable limits before
enabling RF output.

The features are governed by pure-logic and register simulation tests under
`cmsis_ll/tests/`. Regression tests do not establish the completed
feature behavior under real GPIO, power amplifier, analog detector, EEPROM,
or oscillator conditions.

## Hardware and release validation still required

- [ ] Confirm exact STM32 model, RAM size, bootloader arrangement and flash map.
- [ ] Make a full verified backup and confirm DFU programming restrictions
      in the root `DFU_BACKUP.md`.
- [ ] Inspect initial clock, PC5 power-hold and vector behavior under SWD.
- [ ] Check GPIO mapping for the original and later board revisions.
- [ ] Check encoder, TIM3 sidetone, TIM4 keyer, ADC/DMA, EEPROM and CAT
      against the physical radio.
- [ ] Verify LO/BFO, filter switching, protection response and TX/RX
      sequencing before enabling RF output.
- [ ] Only then conduct controlled dummy-load transmit measurements.

The user-facing feature TODOs—low-power antenna-tuner TUNE mode,
continuous-tuning ON/OFF in the long-press BAND menu, TX/RX sequencing
refactor, faster SWR protection, board revision tables and calibration—are
**not automatically implemented by the LL port**. They remain separate tasks
in the root `TODO.md` and should be implemented and tested before making
a new radio firmware release.

Release reference:
https://github.com/n0th1n6/FX9A/releases/tag/v0.1.0

Settings metadata, legacy compatibility and save-failure recovery are described
in [SETTINGS_AND_CAT.md](../SETTINGS_AND_CAT.md).

## CAT investigation and wire probe

See [CAT investigation](../docs/CAT_INVESTIGATION.md) for the branch comparison,
read-only register snapshot and opt-in `FX9A_CAT_DIAGNOSTICS` raw TX probe.
The probe is OFF by default and is an exclusive wire test, not normal CAT.
