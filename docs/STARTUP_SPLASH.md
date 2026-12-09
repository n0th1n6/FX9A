# Startup splash (both firmware branches)

The final system-menu item is **SPLASH ON/OFF**. Turn the VFO encoder up
for ON or down for OFF. Save through the existing successful long-press
power shutdown; removing bench power does not save menu edits. Factory
reset enables the splash.

The splash shows **4G1ZYS** in smooth Arial Narrow Bold black/white lettering, filling
all 64 display rows and 250 of the 256 columns, centered horizontally.
See the [native preview](splash-preview.png). The earlier photographic logo
has been replaced to make the callsign readable across the full display.

`RadioStation/BSP/splash_bitmap.h` contains the only image data: a 2048-byte
`static const` array in firmware flash. Rows are left-to-right, top-to-bottom,
MSB first, one bit per pixel. The renderer streams each bit as SSD1322
4-bit black (0) or white (15), using the existing 0x1c column offset and
0..63 row window. No framebuffer, heap allocation, EEPROM image, or image
writes are required.

To replace it, install Pillow in a Python environment and run from the repo:

```sh
python3 tools/convert_splash.py --callsign --font '/System/Library/Fonts/Supplemental/Arial Narrow Bold.ttf'
# Alternatively: python3 tools/convert_splash.py '/path/to/logo.png'
python3 tools/test_splash.py
python3 tools/test_settings_cat.py
python3 tools/build_radio.py
```

The callsign is rendered from Arial Narrow Bold at high resolution, cropped,
then scaled to 250×64 with Lanczos resampling and thresholded at 128. The
font is needed only when regenerating the bitmap; it is not bundled or
linked into firmware. Image input uses Lanczos aspect-fit resizing and a fixed luminance
threshold of 90, without dithering. Commit the generated header and preview;
Pillow is not required for firmware builds or regression tests.

## EEPROM compatibility

The existing packed 44-byte `MENU_AttrDef` remains unchanged. Only its
previously unused `uint16_t null1` at menu offset 18 (EEPROM 1042..1043)
is assigned: little-endian `0x5300` means OFF; `0x5301` means ON. All other
values, including zero and erased `0xffff`, mean ON. The load path does not
rewrite old settings merely to configure this option. Existing save logic
persists the field with the menu record; other fields, memory records,
calibration, and the legacy validity marker retain their offsets. Older
firmware in these branches leaves this reserved field untouched on normal
save; an older firmware factory reset can clear it, which again means ON.
A compile-time assertion pins its offset as well as the existing record ABI.

## Startup and safety

Power hold, mute, EEPROM loading, key initialization, and the factory-reset
key check precede splash selection. It begins immediately after OLED setup,
then ADC, filters, PWM/keyer, DDS, UART, and RX initialization continue in
normal order. No splash delay is added to `board_init` or the main loop.
Only normal screen refresh is deferred. RF protection, key/power processing,
CW scheduling, optical tuning, and CAT service continue in the main loop.

The deadline is five seconds from completion of the bitmap draw/display-on,
using the independent Cortex-M3 DWT cycle counter at the supported 72 MHz.
It does not depend on TIM2 starting and never resets the shared counter.
Unsigned subtraction handles rollover. Expiry is checked each main-loop
iteration, so normal task latency can extend visibility slightly. If hardware
initialization itself exceeds five seconds, expiry occurs on the first loop.
OFF performs no bitmap transfer, clock setup, or extra wait.

The power key must first be released for eight scans (40 ms) after reset
before it can generate a power-button event; the initial power-on hold is
ignored. This prevents an unintended early splash dismissal and shutdown.

A front-panel key event, CAT parser invocation, or TX transition dismisses
it early, restoring the normal screen scaffolding and requesting a complete
refresh. This prioritizes operating controls and shutdown over the splash.
RF initialization and interlock policy are unchanged.

## Validation

`tools/test_splash.py` executes the production renderer/deadline with a mock
clock and OLED, checking every output pixel, window bounds, OFF fast path,
all reserved values, five-second expiry, rollover, and cancellation. It also
checks startup ordering and service integration on either branch.
`tools/test_settings_cat.py` uses production state/persistence code with a
mock EEPROM to check ON/OFF save/reload, read-only legacy loading, factory
reset, preserved calibration, save retries, shutdown, and CAT/RF interlocks.
`tools/test_startup_power.py` checks held-at-reset rejection, release
debouncing, re-press behavior, and reset. All three run in CI. Hardware power-cycle persistence, OLED appearance/orientation,
measured startup timing, RF/audio, CAT wiring and shutdown still require
physical validation; a host test or linked build does not establish those.
