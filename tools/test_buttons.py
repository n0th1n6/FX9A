#!/usr/bin/env python3
"""Exercise the production button scanner across delayed main-loop handling."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'cmsis_ll/app/bsp_key.c').read_text()

def function(name):
    match = re.search(r'(?:void|bool) ' + name + r'\([^)]*\)\s*\{', source)
    assert match, name
    end, depth = match.end(), 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[match.start():end]

program = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef enum { keyNull, keyShot, keyLong } KEY_State;
typedef struct { KEY_State state; uint8_t val; } KEY_AttrDef;
static KEY_AttrDef key, pending_key;
static volatile bool key_availlble;
static uint8_t kVal = 0xff, upCnt, physical = 0xff;
static uint16_t kTick;
static unsigned irq_mask;
#define __get_PRIMASK() irq_mask
#define __disable_irq() (irq_mask = 1)
#define __set_PRIMASK(value) (irq_mask = (value))
static uint8_t key_read(void) { return physical; }
void KEY_SoftwareSet(uint8_t, KEY_State);
''' + '\n'.join(function(n) for n in (
    'key_ispress', 'key_clear', 'key_calback', 'KEY_SoftwareSet')) + r'''
static void scan(uint8_t value, unsigned count) {
    physical = value;
    while (count--) key_calback();
}
static void reset(void) {
    key = pending_key = (KEY_AttrDef){0};
    key_availlble = false; kVal = 0xff; upCnt = 0; kTick = 0;
    physical = 0xff; irq_mask = 0;
}
int main(void) {
    KEY_AttrDef event;
    reset();
    scan(1, 201); /* One long press at the normal 5 ms cadence. */
    assert(key_availlble);
    scan(0xff, 20); /* Main loop is busy until after button release. */
    assert(key_ispress(&event));
    assert(event.val == 1 && event.state == keyLong);
    key_clear(); assert(!key_ispress(&event));
    scan(0xff, 20); assert(!key_ispress(&event));
    scan(1, 201); assert(key_ispress(&event) && event.state == keyLong);
    key_clear(); scan(1, 300); assert(!key_ispress(&event));
    reset(); scan(3, 17); scan(0xff, 20);
    assert(key_ispress(&event) && event.val == 3 && event.state == keyShot);
    /* Another scan must not overwrite an event awaiting consumption. */
    scan(4, 201);
    assert(key_ispress(&event) && event.val == 3 && event.state == keyShot);
    key_clear(); scan(0xff, 20);
    KEY_SoftwareSet(5, keyLong); scan(0xff, 20);
    assert(key_ispress(&event) && event.val == 5 && event.state == keyLong);
    KEY_SoftwareSet(6, keyShot);
    assert(key_ispress(&event) && event.val == 5 && event.state == keyLong);
    irq_mask = 1; assert(key_ispress(&event)); assert(irq_mask == 1);
    key_clear(); assert(irq_mask == 1);
    puts("PASS: long/short/software events survive release and delayed handling; held keys do not repeat; IRQ state preserved");
}
'''
with tempfile.TemporaryDirectory(prefix='fx9a-buttons-') as folder:
    path = Path(folder)
    (path / 'test.c').write_text(program)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra',
                    '-Werror', '-fsanitize=address,undefined', str(path / 'test.c'),
                    '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
