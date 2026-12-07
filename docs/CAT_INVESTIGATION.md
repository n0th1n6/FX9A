# FX-9A CAT investigation — 2026-12-08

## Result and scope

No root cause is established yet. The running CMSIS image has the expected
clock/divisor, pin configuration and idle TX input level. The jack measurements
and earlier serial failures therefore do not establish MCU damage or a CMSIS
baud-rate fault. The next useful comparison is the user's planned Mbed test
with the same verified cable, adapter and radio settings.

Compared CMSIS `1024f06` plus the existing uncommitted optical-tuning edits
against `origin/master` `83ff063`. The stale legacy BSP files retained on the
CMSIS branch are **not** the Mbed baseline; this comparison used `git show
origin/master:...` for Mbed application sources and the local Mbed submodule's
clock implementation. Neither branch was switched or flashed in this investigation.
The existing tuning edits remain intact. No EEPROM access was performed.

## Connected-radio evidence

ST-Link reads used `init` and `read_memory`; no halt, reset, peripheral writes,
USART DR reads, erase or programming commands. A 64 KiB flash read identified
the running image: its first 42,928 bytes match the last flashed CMSIS binary,
SHA256 `929e6f8a1032c09853e9578ee2287a556b7db75a023b1dc73c46eae57d13f4ee`.

| Register/state | Observed | Interpretation |
|---|---|---|
| RCC CR | `0x03035283` | HSE and PLL ready |
| RCC CFGR | `0x001f840a` | SWS=PLL, HSE /2 ×9, AHB /1, APB2 /1 |
| Clock RAM variables | `72000000`, status `0x72` | Firmware reports successful PLL startup |
| RCC APB2ENR | `0x427d` | GPIOA, AFIO and USART1 clocks enabled |
| AFIO MAPR | `0x04000000` | USART1_REMAP bit 2 is clear; do not interpret SWJ_CFG readback |
| GPIOA CRH | `0x888444b2` | PA9 alternate-function push-pull, PA10 floating input |
| GPIOA IDR, first sample | `0xdebf` | Both PA9 and PA10 sampled high |
| GPIOA IDR, later sample | `0xdabf` | PA9 high, PA10 low after adapter connection changed |
| USART BRR | `0x271` = 625 | 72,000,000 /625 = 115200 baud |
| USART CR1/CR2/CR3 | `0x202c /0 /0x80` | UE, TE, RE, RXNE interrupt; 8N1; TX DMA; no RTS/CTS |
| USART SR | first `0xc0`, later `0x1c0` | TXE and TC set; no FE/NE/ORE in either snapshot |
| DMA1 channel 4 CCR | `0x2092` | Channel disabled, normal byte TX config, TC interrupt, no TE interrupt |
| DMA channel 4 CNDTR | `0x40` | 64, matching initialization; no active transfer at snapshot |
| DMA completion RAM flag | `1` | Ready; not currently stuck waiting for completion |
| CAT mailbox / RX length | `0 /0` | No pending command in snapshot |
| RX overflow / queue-drop / malformed counts | `1 /0 /0` | One historical software frame overflow; no validated traffic established |

Clock frequencies above are decoded using the board's expected **16 MHz** HSE;
register reads and firmware variables are not an oscilloscope measurement.
A GPIO IDR high is an observed logic level, not a measured 3.3 V voltage or a
continuity test to the CAT jack. It contradicts a permanently-low MCU TX pin,
not necessarily a broken jack, cable, ground or intermediate circuit.

A CP2102 appeared at `/dev/cu.usbserial-0001` in place of the previous FTDI.
Opening first failed as busy. After the terminal was closed, PySerial failed
at `tcsetattr` with `EINVAL`; **no query bytes were sent in that attempt**.
Reading port settings with `stty` succeeded and showed 9600 baud. Before the
115200 configuration test could run, the device node disappeared. This is an
independent host/adapter obstacle, not proof of a firmware response failure.

## Branch comparison

| Area | CMSIS/LL | Mbed CE (`origin/master`) | Finding |
|---|---|---|---|
| Startup clock | `platform/clock.c`: HSE16 /2 ×9, APB2 /1 | Custom target selects F103xE Mbed `system_clock.c`: HSE16 /2 ×9, APB2 /1 | Both intend 72 MHz |
| USART divisor | LL called with hardcoded 72 MHz | SPL `USART_Init` calls `RCC_GetClocksFreq` | CMSIS constant agrees with live snapshot, but fails in its 8 MHz HSI fallback (625 then gives 12800 baud) |
| HSE macros | Official `HSE_VALUE=16000000` | Mbed `HSE_VALUE=16000000`; legacy header separately defines `HSE_Value=8000000` | Different identifiers; neither overrides the other |
| Legacy HSE /2 computation | Not compiled | `(HSE_Value >> 1) * pllmull * 2` | Extra ×2 compensates for the legacy 8 MHz value: (8/2)×9×2=72 MHz. This is fragile, not a present 2:1 baud error |
| PA9/PA10 | AF push-pull / floating input | Same via SPL | No active encoder use on these pins; volume encoder is PD10/PD11 |
| Remap | Not explicitly cleared in UART init | Not explicitly cleared | Normal reset default is unmapped; live bit is clear. Re-initialization after another owner's remap is not defensive |
| Other owners | No Mbed console | Console pin names are PA9/PA10 | No explicit Serial/printf use in application entry. Lazy Mbed stdio/error paths could contend; not observed here |
| DMA flag | `static bool DMA_IsReady` | Same | Missing volatile for ISR/main sharing in both branches |
| DMA errors | TC interrupt only; no TE recovery | Same | A transfer error could leave the ready flag false indefinitely; not observed live |
| RX errors | Tests RXNE, then reads DR | Same via SPL | Does not explicitly count FE/NE/ORE, discard damaged frames, or handle ORE-only interrupt with RXNE clear |
| CAT parser | Deferred main-loop mailbox and existing Kenwood subset | Same policy | No protocol rewrite needed for transport diagnosis |

Do **not** change only `HSE_Value` to 16 MHz: the existing extra ×2 would then
report 144 MHz in the HSE/2 path. Remove the compensation and update the legacy
constant together, with clock-tree tests, if that cleanup is later authorized.
Other clock paths (direct HSE, PLL without HSE/2) already expose the macro mismatch.
The unused `RadioCom` initializer says 9600, but actual Mbed initialization
explicitly selects **115200**; it is not the active baud setting.

The running CMSIS `DMA_IsTxComplete` disassembly contains an `ldrb` from
`0x20000088` on every call. Missing volatile is a real source-level defect, but
this non-LTO binary does not demonstrate a cached flag causing the current fault.
Mbed CMake already renames its generic DMA1-channel-4 handler to preserve the
radio's DMA vector ownership. The CMSIS linked-image checks pass IRQ ownership.

ST specifies SR-then-DR reads to clear receive errors, including ORE-only cases:
[RM0008 USART error handling](https://www.st.com/resource/en/reference_manual/rm0008-stm32f101xx-stm32f102xx-stm32f103xx-advanced-arm-based-32-bit-mcus-stmicroelectronics.pdf#page=796).
A follow-up recovery fix should reject the entire damaged semicolon frame,
resynchronize at a delimiter, count errors and restore RX service without
executing a damaged suffix as a command. DMA TE handling should release the
channel and drop/count the failed response rather than replay a partial frame.

## Optional raw TX diagnostic

Added `FX9A_CAT_DIAGNOSTICS`, **OFF by default**, to the CMSIS full-image build.
It substitutes an exclusive TX wire probe for `RadioCAT_Task`: no parser,
no RXNE interrupt, no DMA setup/request, no printf and no blocking wait.
Every 50 TIM2 10 ms ticks it checks UE/TE/TXE and writes a single `0x55`
directly to USART1 DR. The nominal interval is 500 ms at the intended timer
clock; it is not an independent time reference if the system clock is wrong.

`fx9a_cat_probe` is a debugger-visible register snapshot and poll/sent counter.
It decodes SWS and the AHB/APB2 prescalers, using explicit physical HSE16/HSI8
values, and reports inferred PCLK2 and baud. It does **not** correct BRR, remap,
GPIO settings or other suspected faults, so those remain visible to diagnosis.
RX framing/status flags can accumulate in this exclusive mode; they are not
normal-CAT receive test results. It is not compatible with CAT client operation.

Build separately from the normal image:

```sh
cmake -S cmsis_ll -B build/cat-probe-cmsis -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi-gcc.cmake \
  -DFX9A_CAT_DIAGNOSTICS=ON
cmake --build build/cat-probe-cmsis --target fx9a_full.elf --parallel 4
```

Image: `build/cat-probe-cmsis/fx9a_full.bin`. It has **not been flashed**.
Expected serial capture: byte `55` (ASCII `U`) approximately twice per second,
with a nominal bit period of 8.68 us. Compare PA9, jack TX and adapter RX to
locate where the waveform disappears. A sent counter proves a DR write, not
physical transmission at the jack. A scoped bit period tests the clock/divisor.

`cat-probe-mbed.patch` provides the equivalent opt-in mode against the exact
`origin/master` baseline, including the shared header and CMake option. It is
**not applied to master**. Its patch application was checked, and its two changed
Mbed C translation units compiled with original master headers and the existing
Mbed build settings. A complete Mbed diagnostic link/run remains unverified.
Do the user's baseline Mbed CAT comparison before applying that patch.

For subsequent non-intrusive register snapshots:

```sh
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -f tools/inspect_cat.tcl
```

## Validation and next decisions

- Normal CMSIS build and linked-image checks pass. With diagnostics OFF, its
  binary SHA256 remains exactly `929e6f8a1032c09853e9578ee2287a556b7db75a023b1dc73c46eae57d13f4ee`.
  No parser/protocol or normal transport behavior changed.
- CMSIS diagnostic build and vector-layout check pass; full diagnostic structural
  checks intentionally differ because linker GC removes the unused CAT parser.
- Host register tests cover clock source/prescalers, fallback, TX enable/TXE,
  single-byte polling, pacing and tick wrap. Production settings/CAT and transport
  regressions pass. One pre-existing OLED const-qualifier warning remains.
- No erase, firmware flash, reset, halt, EEPROM operation, DMA replacement or
  normal transport fix was performed. Earlier worktree edits remain uncommitted.

After the baseline Mbed test, compare live BRR/clock/GPIO on that image. If Mbed
works with the same cable, inspect CMSIS RX interrupt entry and SR/DR handling
before rewriting TX. If both fail, verify PA9-to-jack continuity and ground with
the radio unpowered, then use the raw probe to separate physical TX from parsing.
Interrupt-driven TX using TXEIE would remove channel-4 ownership/completion state
at 115200 baud, but adds per-byte IRQs and a new queue synchronization path.
It is a reasonable later alternative, not justified as the first diagnostic change.

## Mbed baseline flash and comparison — 2026-12-08

At the user's request, built `origin/master` `83ff063` in a detached temporary
worktree at `/private/tmp/fx9a-mbed-cat-baseline-20261208`. The original CMSIS
checkout and its uncommitted changes were preserved. The shared Mbed source is
at the expected gitlink `8168efeaed633b910b3975a134e983c8e1e024df`; no diagnostic
patch or transport changes were applied to this Mbed baseline.

Build, linked-image checks, settings/CAT and transport regressions passed.
The durable image/ELF/manifest are under `build/mbed-cat-baseline-83ff063/`.
Image: 59,320 bytes, SHA256
`1197454bea49491c64e39be9fe0a2f9d289b7c5e58fe0fe395c83bee3a04ee07`.

Flashed with two matching full-flash and option-byte backups, reset-halt before
programming, full readback/tail/options verification and final reset-run.
EEPROM backup and preservation reads were explicitly skipped, as requested;
EEPROM was not programmed by the flashing tool. Normal firmware startup may
read EEPROM settings. Backups and logs:
`backups/flash-20261207T171333.670101Z/` (UTC directory name).

The final OpenOCD start stage printed `Error setting register pc` despite exiting
successfully. Subsequent independent live reads confirmed Mbed startup and a
running TIM2: SystemCoreClock=72,000,000 and its tick counter advanced from
`0x9f7` to `0xa1b` across two reads with a 200 ms delay plus debug-access latency.
USART1 and DMA addresses/configuration also match the newly linked Mbed ELF.

| Register | CMSIS before flash | Mbed after flash |
|---|---|---|
| RCC CFGR | `0x001f840a` | `0x001f840a` |
| GPIOA CRH | `0x888444b2` | `0x888444b2` |
| GPIOA IDR | `0xdabf` | `0xdabf` |
| USART BRR | `0x271` | `0x271` |
| USART CR1 | `0x202c` | `0x202c` |
| USART CR2 | `0` | `0x200` (CPHA; synchronous clock disabled, no asynchronous frame change) |
| USART CR3 | `0x80` | `0x80` |
| DMA CNDTR at idle | `0x40` | `0x64` (legacy initialization count=100; channel disabled) |
| DMA completion flag | ready | ready |

Live CAT protocol testing remains incomplete at this stage: CP2102 opens failed
as busy and then the device node disappeared. No holder appeared in `lsof`.
These attempts sent no queries, so they do not establish whether Mbed CAT works.
An adapter with a stable host connection is required for the protocol comparison.

The subsequent adapter reconnect still enumerated as **CP2102**, VID:PID
`10c4:ea60`, serial `0001`, not the former FTDI `A50285BI`. A bounded test
performed discovery and open in the same process: attempt 1 found the device
but configuration failed with `EINVAL`; attempt 2 found no USB serial adapter;
attempt 3 found the device but open failed with `EBUSY`. No CAT queries were
sent in this test. The Mbed protocol comparison is therefore blocked by the
host/adapter connection, not recorded as a CAT pass or CAT failure. The radio
is left running the verified Mbed baseline; the original source checkout remains
on `cmsis-ll-port` with its existing edits preserved.

A further retry with ST-Link physically disconnected also failed before sending
queries: the CP2102 returned `Device not configured` (`ENXIO`) on two opens,
then disappeared from enumeration on the third attempt. Removing ST-Link did
not resolve the host-side adapter instability in that test.
