# Zephyr-derived software I2C (Mbed port)

The FX-9A EEPROM remains on PE3 (SCL), PE4 (SDA), and PE2 (write protect).
These pins cannot use the STM32F103 hardware I2C peripheral. No rewiring or
Zephyr kernel is required.

The bit read/write and byte shifting routines are adapted from Zephyr v4.2.0,
[drivers/i2c/i2c_bitbang.c](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/drivers/i2c/i2c_bitbang.c)
(blob 8d34b0fac58e0f79a767eb33da0d161fd9b4a0d3), copyright Linaro Ltd. 2017,
Apache-2.0; see third_party/zephyr/LICENSE. This is not the complete upstream
message-transfer API. FX-9A uses its existing split byte/ACK API, a local
StdPeriph open-drain GPIO adapter, bounded clock-high polling, and a sticky bus error
reported to the EEPROM layer.

Timing uses the Cortex-M3 DWT cycle counter at the validated 72 MHz core
clock. Each bit uses at least 5 us high, 5 us low, and 1 us setup, yielding
a nominal maximum of about 91 kHz before GPIO/software overhead. If DWT
cannot be enabled, the existing slower delay routine is used. Actual
rise times, clock rate and startup latency need scope measurement.

Default build: ./tools/build_radio.py
Legacy fallback: ./tools/build_radio.py --legacy-i2c
Flash after successful tests: append --flash (keep EEPROM backups enabled).

Run on Mbed:
- python3 tools/test_i2c_bitbang.py
- python3 tools/test_transport.py
- python3 tools/test_settings_cat.py

Check the radio boots with existing settings, retains a changed frequency,
volume and memory channel, and shuts down without ERR. Record actual
startup duration and compare to the legacy build. DWT hardware timing and
electrical behavior are not validated by the simulated GPIO test.
The CMSIS-LL implementation has been reported working by the operator; this Mbed adaptation still requires hardware validation.
