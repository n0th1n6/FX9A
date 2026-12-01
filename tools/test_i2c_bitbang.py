#!/usr/bin/env python3
"""Exercise the Zephyr-derived bit primitives with simulated open-drain GPIO."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = ((root/'cmsis_ll/app/i2c.c' if (root/'cmsis_ll/CMakeLists.txt').is_file() else root/'RadioStation/BSP/i2c.c')).read_text()
core = source.split('static void bb_delay(unsigned us)', 1)[1].split('\n#else\n', 1)[0]

def function(name):
    m = re.search(r'(?:static )?(?:void|bool|uint8_t) ' + name + r'\([^)]*\)\s*\{', core)
    assert m, name
    end, depth = m.end(), 1
    while depth:
        depth += (core[end] == '{') - (core[end] == '}')
        end += 1
    return core[m.start():end]

program = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define I2C_SDA 16u
#define I2C_SCK 8u
#define ACK 0
#define NOACK 1
static struct { uint32_t IDR; } port;
#define I2C_PORT (&port)
static bool active, bus_fault;
static uint32_t fx9a_i2c_bus_fault_count, fx9a_i2c_nack_count;
static uint8_t fx9a_i2c_last_nack_byte, last_tx_byte;
static bool release_sda, slave_low, stuck_scl, write_protect;
static unsigned rising, starts, stops, delay_calls;
static bool bits[256], pull_low[256];
static void update_sda(void) {
    if (release_sda && !slave_low) port.IDR |= I2C_SDA;
    else port.IDR &= ~I2C_SDA;
}
static void SET_I2C_SDA_PIN(uint8_t bit) {
    bool old = (port.IDR & I2C_SDA) != 0;
    release_sda = bit != 0;
    update_sda();
    bool now = (port.IDR & I2C_SDA) != 0;
    if (port.IDR & I2C_SCK) {
        if (old && !now) ++starts;
        if (!old && now) ++stops;
    }
}
static void SET_I2C_SCK_PIN(uint8_t bit) {
    if (!bit || stuck_scl) {
        port.IDR &= ~I2C_SCK;
        slave_low = false;
    } else if (!(port.IDR & I2C_SCK)) {
        assert(rising < 256);
        bits[rising] = release_sda;
        slave_low = pull_low[rising++];
        port.IDR |= I2C_SCK;
    }
    update_sda();
}
static void SET_E2P_MODE(uint8_t bit) { write_protect = bit != 0; }
static void bb_delay(unsigned us) { assert(us > 0); ++delay_calls; }
''' + '\n'.join(function(n) for n in (
    'bb_sda','bb_scl','bb_write_bit','bb_read_bit','i2c_bus_ok',
    'i2c_start','i2c_stop','i2c_reset','i2c_ack','i2c_noack',
    'i2c_getack','i2c_tx','i2c_rx')) + r'''
static void reset_fixture(void) {
    active = bus_fault = stuck_scl = slave_low = false;
    release_sda = true;
    port.IDR = I2C_SDA | I2C_SCK;
    rising = starts = stops = delay_calls = 0;
    fx9a_i2c_bus_fault_count = fx9a_i2c_nack_count = 0;
    memset(bits, 0, sizeof bits); memset(pull_low, 0, sizeof pull_low);
}
static unsigned byte_at(unsigned at) {
    unsigned b = 0;
    for (unsigned i = 0; i < 8; ++i) b = (b << 1) | bits[at+i];
    return b;
}
int main(void) {
    reset_fixture();
    i2c_start(); i2c_tx(0xa0);
    pull_low[8] = true;
    assert(i2c_getack() == ACK && byte_at(0) == 0xa0);
    i2c_start(); i2c_tx(0xa1);
    pull_low[18] = true;
    assert(i2c_getack() == ACK && byte_at(10) == 0xa1);
    for (unsigned i = 0; i < 8; ++i) pull_low[19+i] = !(0x5a & (0x80u >> i));
    assert(i2c_rx() == 0x5a);
    i2c_noack(); i2c_stop();
    assert(bits[27] && starts == 2 && stops == 1 && rising == 29);
    assert(i2c_bus_ok() && (port.IDR & (I2C_SDA | I2C_SCK)) == (I2C_SDA | I2C_SCK));
    reset_fixture();
    i2c_start(); i2c_tx(0xa6);
    assert(i2c_getack() == NOACK && fx9a_i2c_nack_count == 1);
    assert(fx9a_i2c_last_nack_byte == 0xa6);
    i2c_stop();
    assert(i2c_bus_ok());
    reset_fixture();
    i2c_start(); i2c_ack();
    assert(!bits[0]);
    i2c_stop();
    reset_fixture();
    stuck_scl = true; port.IDR &= ~I2C_SCK;
    i2c_start(); i2c_tx(0xa0);
    assert(i2c_getack() == NOACK && !i2c_bus_ok());
    i2c_stop();
    assert(fx9a_i2c_bus_fault_count == 1 && delay_calls < 2000);
    stuck_scl = false;
    i2c_reset();
    assert(i2c_bus_ok() && !write_protect);
    puts("PASS: software I2C GPIO waveform, repeated START, ACK/NACK, timeout and recovery");
}
'''
with tempfile.TemporaryDirectory(prefix='fx9a-i2c-') as directory:
    path = Path(directory)/'test.c'
    binary = Path(directory)/'test'
    path.write_text(program)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                    str(path), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
