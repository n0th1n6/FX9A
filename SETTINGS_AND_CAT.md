# Settings persistence and CAT behavior

Both firmware branches retain the original EEPROM layout and 0x5A marker
at 1600. Obsolete CRC metadata and calibration are untouched.

Startup reads memory and VFO records in sequential chunks confined to
256-byte banks, then reads the remaining settings. A RAM baseline records
the bytes actually loaded. Shutdown snapshots live settings and writes
only changed records, with no CRC or read-back verification. Unchanged
settings need no EEPROM write, including the marker. A blank EEPROM or
failed write requires a complete initialization/retry. ACK polling replaces
the fixed 8 ms write wait: at most 80 probes, spaced by 100 us plus bus
overhead. Busy NACKs are expected and may appear in raw I2C diagnostics.
Eight-byte write boundaries are retained for compatibility.

Boot read errors use RAM defaults and normal save retries the read check.
Reported I/O failures retain power and ERR. Runtime diagnostics record
the failing record address. Silent corruption and interrupted saves are
not detected; back up EEPROM before hardware testing.

CAT parsing now validates supported write lengths and values, answers malformed
or unsupported commands with `?;`, separates VFO A/B access, clamps key speed,
converts CAT offset Hz to the radio's 10 Hz resolution, and serializes IF offsets
with a sign. A conflicting write during TUNE cancels TUNE and is rejected; RX
cancels it directly. Writes affecting radio state are rejected during TX or
front-panel setup. Queries continue to work. The TX queue drops an entire reply
when capacity is insufficient, preventing partial protocol frames.

The implemented legacy read-only compatibility replies remain fixed for features
that this radio does not implement (for example split operation and DSP controls).
This is a subset of the [Kenwood reference](https://www.kenwood.com/i/products/info/amateur/pdf/ts590_g_pc_command_en_rev3.pdf),
not full TS-590 emulation. MR01/M4 remain the existing FX-9A extension.

Run `python3 tools/test_settings_cat.py` and `python3 tools/test_transport.py`.
These link production modules with mocked EEPROM/RF and exercise selective writes,
block reads, failure propagation, parser fuzzing and RF/TUNE interlocks.
RF behavior, synthesizer settling, real CAT clients and EEPROM timing still need
connected-radio checks. No hardware flash is part of these changes.

## Startup splash settings

The existing reserved `MENU.null1` (offset 18, EEPROM 1042..1043) stores the
splash signature and enabled state. Reserved `MENU.null2` (offset 28,
EEPROM 1052..1055) packs six base-37 splash characters. The 44-byte record
and all other offsets remain unchanged. Legacy settings retain ON/OFF and
use default `4G1ZYS` text; configured text uses signatures `0x5400` (OFF)
and `0x5401` (ON). Changes persist on successful power-button shutdown.
The splash text is independent of the CW callsign. Font glyphs reside only
in flash. See [startup splash details](docs/STARTUP_SPLASH.md).
