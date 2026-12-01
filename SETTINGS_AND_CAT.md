# Settings persistence and CAT behavior

The Mbed master branch uses the original EEPROM record layout and the legacy
0x5A save marker at address 1600. CRC metadata at 1152..1171 is ignored and
left untouched. CMSIS-LL retains its previous implementation until hardware
validation of this simplification.

Settings are captured in a stable RAM snapshot and written directly to EEPROM,
without read-back verification or CRC calculation. All 100 memory channels are
still saved because current memory edits are RAM-only until shutdown. The
existing I2C ACK checks, page-boundary handling and settings range validation
remain. Calibration at 1104..1133 is not modified.

Boot loads the legacy records if the marker is present. Failed reads use RAM
defaults without writing EEPROM; an explicit save retries the read check.
Shutdown still displays ERR and retains power if an actual EEPROM operation
reports failure. There is no longer detection of silent write corruption or
interrupted saves. Back up EEPROM before testing; older CRC-enforcing firmware
may reject records saved by this version because its metadata is stale.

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
These link production modules with mocked EEPROM/RF and exercise interrupted
saves at each operation and byte, ignored legacy metadata, settings range checks, failure
propagation, parser fuzzing, all implemented queries and RF/TUNE interlocks.
RF behavior, synthesizer settling, real CAT clients and EEPROM timing still need
connected-radio checks. No hardware flash is part of these changes.
