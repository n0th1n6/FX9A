#!/usr/bin/env python3
"""Check boot power-hold rejection and release-before-shutdown arming."""
from pathlib import Path
import os, subprocess, tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='fx9a-startup-power-') as folder:
    path = Path(folder)
    (path/'test.c').write_text('''#include <assert.h>
#include <stdio.h>
#include "startup_power.h"
int main(void) {
 Fx9aStartupPower state = {0};
 /* Held through and beyond the entire five-second splash. */
 for (unsigned i=0;i<2000;++i) assert(!fx9a_power_key_pressed(&state,true));
 assert(!state.armed);
 for (unsigned i=0;i<7;++i) assert(!fx9a_power_key_pressed(&state,false));
 assert(!state.armed);
 assert(!fx9a_power_key_pressed(&state,true)); /* Bounce restarts release. */
 for (unsigned i=0;i<8;++i) assert(!fx9a_power_key_pressed(&state,false));
 assert(state.armed);
 assert(fx9a_power_key_pressed(&state,true));
 assert(!fx9a_power_key_pressed(&state,false));
 assert(fx9a_power_key_pressed(&state,true));
 state=(Fx9aStartupPower){0};
 for (unsigned i=0;i<8;++i) assert(!fx9a_power_key_pressed(&state,false));
 assert(state.armed && fx9a_power_key_pressed(&state,true));
 puts("PASS: boot power hold ignored, stable release arms normal power control, bounce and reset");
}
''')
    subprocess.run([os.environ.get('CC','cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-I', str(root/'RadioStation/BSP'),
                    str(path/'test.c'), '-o', str(path/'test')], check=True)
    subprocess.run([str(path/'test')], check=True)
app = root/('cmsis_ll/app' if (root/'cmsis_ll/CMakeLists.txt').is_file() else 'RadioStation/BSP')
assert 'fx9a_power_key_pressed(&startup_power, !(port & K1))' in (app/'bsp_key.c').read_text(encoding='latin1')
