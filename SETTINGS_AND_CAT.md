# Settings persistence and CAT behavior

Both `master` (Mbed) and `cmsis-ll-port` use the same persisted radio record sizes,
offsets and mode values. Volume changes remain RAM-only until a successful
power-button shutdown. Cutting bench-PSU power does not save pending changes.

The settings store reads/writes all 100 memory channels, both VFO banks, current
band selections, RIT/XIT, filter, volume, attenuator, key speed and menu. A fixed snapshot is taken with a short interrupt-mask section; I2C transfers
run with the previous interrupt state restored. Each write is read back against
the intended snapshot bytes. The original save marker stays at 1600.
Calibration at 1104..1133 is independent and is never changed by a settings save.

A 20-byte metadata record at 1152..1171 contains two identifying signatures,
format version 1, an in-progress/complete flag, payload CRC32 and header CRC32.
The payload checksum covers the existing meaningful records in their defined
order; unused EEPROM gaps are excluded. A verified in-progress record precedes
every payload write, and the complete record follows all verified writes.
This detects incomplete saves; there is no second copy for automatic rollback.

Existing radios with no metadata load the legacy records with semantic bounds
checks. Boot never writes defaults to EEPROM automatically. If a read fails or
metadata/checksum is invalid, the radio uses safe RAM defaults and blocks normal
settings saves so the stored bytes remain available for recovery. An explicit
factory reset initializes and saves new defaults. After a boot-time read/check
failure, an explicit power-button save revalidates the stored data without
applying it over the current RAM settings. If the EEPROM is readable and valid
(or empty), saving resumes with the current edits. Corrupt data still requires
recovery or an explicit factory reset. When saving fails, shutdown shows `ERR`
and retains power so the failure can be diagnosed and pending edits retained.
CMSIS also displays `ERR n @hhhh` with the fault number and hexadecimal EEPROM
address, allowing the failure to be reported before a power cycle loses RAM.
Power-hold is released only after a successful save. Neither path adds periodic
saving or automatically overwrites failed records at boot.
Verify these display and power-hold behaviors on hardware before deployment.

Older firmware can read the unchanged legacy records. If older firmware saves
settings after metadata has been created, the checksum becomes stale: use an
explicit reset or restore a coherent EEPROM backup before returning to these
images. There is no automatic destructive migration.

Runtime diagnosis is available through `Settings_LastDiagnostic` in the debugger.
It distinguishes write failure, verification read failure, verification byte
mismatch, ordinary read failure, invalid metadata, and payload CRC mismatch.
`address` is the failing transfer start, or the exact mismatching byte for a
verification mismatch; `expected`/`actual` capture that byte mismatch. These
fields are RAM-only and reset at the next settings operation. CMSIS also exposes
`fx9a_i2c_nack_count` and `fx9a_i2c_last_nack_byte` to identify rejected bus bytes.
Returning to default settings alone does not distinguish an I2C read failure
from an unfinished record: both deliberately load safe RAM defaults.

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
saves at each operation and byte, metadata corruption, legacy settings, failure
propagation, parser fuzzing, all implemented queries and RF/TUNE interlocks.
RF behavior, synthesizer settling, real CAT clients and EEPROM timing still need
connected-radio checks. No hardware flash is part of these changes.
