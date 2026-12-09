# Configurable startup splash (both branches)

Long-press **BAND** while receiving to open the system menu. Use the **CH**
encoder to select an item and the main **VFO** knob to edit it.

- **SPLASH ON/OFF** enables or disables the startup display.
- The following six **SPLASH TEXT** positions edit a separate splash callsign.
  CH selects a character; VFO cycles space, A–Z, and 0–9 in either direction.
  Short-press **TS/RIT** to replace the selected character with a space.
- Short-press **BAND** to exit. Save through the existing successful long-press
  power shutdown. Removing bench power does not save edits.

The default text is `4G1ZYS`. Text can contain up to six uppercase letters,
digits, or spaces. Trailing spaces are omitted when centering the display;
internal spaces are preserved. Six spaces produce a blank splash. This field
is independent of the existing ten-character CW/CQ callsign.

## Rendering and margins

The text uses smooth **Arial Narrow Bold** monochrome glyphs. Each glyph fits
inside a 32×48 cell, with four pixels between cells. At six characters, the
212-pixel text area has 22-pixel side margins; fewer characters are centered
with larger margins. Eight blank rows at both top and bottom keep the text
away from the bezel. See the [default preview](splash-preview.png).

`RadioStation/BSP/splash_font.h` stores 37 glyphs as a 7,104-byte constant
1-bit atlas in firmware flash (row-major, MSB first). `splash_render.h`
positions glyphs; `splash_screen.c` streams black/white pixels in the SSD1322's
native two-pixel-per-byte format using the existing 0x1c column offset. Only
seven text bytes are needed on the stack; no framebuffer or heap is used.
Only text and enable/disable settings go into EEPROM, never glyph images.

To regenerate the atlas and preview, install Pillow and run:

```sh
python3 tools/generate_splash_font.py --font '/System/Library/Fonts/Supplemental/Arial Narrow Bold.ttf'
python3 tools/test_splash.py
python3 tools/test_splash_text.py
python3 tools/test_settings_cat.py
python3 tools/test_rx_alignment.py
python3 tools/build_radio.py
```

The font is needed only for regeneration; its file is not bundled or linked
into firmware. Builds and regression tests use the generated header directly.

## EEPROM compatibility

The packed 44-byte menu record and every existing offset remain unchanged:

| Field | Menu offset | EEPROM address | Use |
| --- | --- | --- | --- |
| `null1` | 18 | 1042..1043 | Splash format and enabled state |
| `null2` | 28 | 1052..1055 | Six base-37 text characters |

The alphabet is space, A–Z, 0–9. Six base-37 digits fit in the reserved
32-bit field (`37^6 = 2,565,726,409`). No six-byte string or new EEPROM
record is allocated. The value uses least-significant digit first.

Legacy `null1` values `0x5300`/`0x5301` retain OFF/ON and use default text.
All other unconfigured legacy values default ON with `4G1ZYS`. Text editing
writes `0x5400` (configured OFF) or `0x5401` (configured ON) alongside the
encoded text. An invalid encoded value falls back to the default text.
Toggling ON/OFF preserves configured text. Factory reset enables the splash
and restores the default text. Boot loading never writes a migration record.
Existing shutdown-save logic persists both fields in the menu record.
Calibration, memories, volume, CW callsign, and marker offsets are unchanged.

Downgrading to older firmware preserves the record layout but older splash
code does not understand the configured-text signature; it may show the
fixed default and enable the splash. Changing its splash setting or resetting
there can discard the new text configuration. This does not affect other
radio settings.

## Startup and power behavior

The splash begins after OLED setup, settings load, key initialization and
the factory-reset key check. ADC, filters, PWM/keyer, DDS, UART and RX setup
continue normally. Only normal screen refresh is deferred. RF protection,
keys, power, CW scheduling, tuning and CAT remain serviced.

The timer expires five seconds after the draw/display-on completes, using
the independent 72 MHz DWT counter without resetting it. Unsigned subtraction
handles rollover. Main-loop latency can extend visibility slightly; lengthy
hardware initialization can consume some or all of the interval. OFF skips
all splash drawing, clock setup and waits.

**Original power-button behavior is retained**, including power-on hold and
shutdown handling. The experimental release-before-shutdown arming change
has been removed at the user's request pending external-power testing. A
front-panel key event, CAT command or TX transition can dismiss the splash
early. A power-button event under ST-Link power was observed at about one
second; this is not treated as evidence of external-power startup behavior.

## Validation

Host tests execute production rendering/deadline logic, checking margins,
centering for one/two/six characters, custom text, blank text, exact pixel
streams, five-second expiry, rollover, OFF and cancellation. Compact-text
tests cover all characters in every position, random round trips, invalid
records, legacy defaults and editor wrap/space. Settings/CAT tests cover
save/reload, configured ON/OFF text retention, factory reset, calibration
preservation, save failures, shutdown and RF interlocks. Menu tests exercise
the six positions, ON/OFF retention, TS-space and existing alignment pages.

Physical appearance, external-power startup/shutdown and persistence still
require observation on the radio. Host tests and linked builds do not prove
those behaviors.
