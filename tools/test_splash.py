#!/usr/bin/env python3
"""Exercise production splash rendering, timing and dismissal on the host."""
from pathlib import Path
import os, subprocess, tempfile
root = Path(__file__).resolve().parents[1]
bsp = root/'RadioStation/BSP'
with tempfile.TemporaryDirectory(prefix='fx9a-splash-') as d:
    t = Path(d)
    for name in ('splash_screen.c', 'splash_screen.h', 'splash_bitmap.h'):
        (t/name).write_bytes((bsp/name).read_bytes())
    (t/'bsp_board.h').write_text('''#include <stdint.h>
#include <stdbool.h>
typedef struct { uint16_t null1; } Menu;
extern Menu MENU;
extern struct Refresh { unsigned item; } DRMgr;
#define ALLItem 1u
''')
    (t/'bsp_oled_api.h').write_text('''#include <stdint.h>
#define Shift 0x1c
void Set_Column_Address(unsigned char, unsigned char);
void Set_Row_Address(unsigned char, unsigned char);
void Set_Write_RAM(void);
void spi_write_data(uint8_t);
void oled_display_on(void);
void oled_set_screen(uint8_t);
void oled_init_disp(void);
''')
    (t/'test.c').write_text('''#include <assert.h>
#include <stdio.h>
#include "bsp_board.h"
#include "splash_screen.h"
#include "splash_bitmap.h"
Menu MENU;
struct Refresh DRMgr;
uint32_t splash_test_cycles;
static unsigned bytes, clears, scaffolds, on;
void Set_Column_Address(unsigned char a, unsigned char b) { assert(a==0x1c && b==0x5b); }
void Set_Row_Address(unsigned char a, unsigned char b) { assert(a==0 && b==63); }
void Set_Write_RAM(void) {}
void spi_write_data(uint8_t value) {
 unsigned bit=(bytes%4)*2, source=splash_bitmap[bytes/4];
 unsigned expected=((source & (0x80>>bit)) ? 0xf0:0) | ((source & (0x40>>bit)) ? 0xf:0);
 assert(value==expected); ++bytes;
}
void oled_display_on(void) { ++on; }
void oled_set_screen(uint8_t v) { assert(!v); ++clears; }
void oled_init_disp(void) { ++scaffolds; }
int main(void) {
 MENU.null1=SPLASH_OFF; Splash_Begin(); Splash_Poll();
 assert(!Splash_Active() && !bytes && !clears && !on);
 for (unsigned setting=0; setting<65536; ++setting) {
   MENU.null1=setting; assert(Splash_Enabled()==(setting!=SPLASH_OFF));
 }
 MENU.null1=SPLASH_ON; splash_test_cycles=0xfffffff0u;
 Splash_Begin(); assert(Splash_Active() && bytes==8192 && on==1);
 splash_test_cycles+=72000000u; Splash_Poll(); assert(Splash_Active() && !clears);
 splash_test_cycles+=287999999u; Splash_Poll(); assert(Splash_Active() && !clears);
 ++splash_test_cycles; Splash_Poll();
 assert(!Splash_Active() && clears==1 && scaffolds==1 && DRMgr.item==ALLItem);
 Splash_Cancel(); assert(clears==1);
 bytes=0; Splash_Begin(); Splash_Cancel(); assert(!Splash_Active() && clears==2);
 puts("PASS: splash OFF fast path, defaults, exact pixel stream, five-second deadline, rollover, cancellation");
}
''')
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-DFX9A_SPLASH_TEST', '-fsanitize=address,undefined', '-I', str(t),
                    str(t/'splash_screen.c'), str(t/'test.c'), '-o', str(t/'test')], check=True)
    subprocess.run([str(t/'test')], check=True)
# Check startup integration in either architecture, including ongoing services.
app = root/('cmsis_ll/app' if (root/'cmsis_ll/CMakeLists.txt').exists() else 'RadioStation/BSP')
board = (app/'bsp_board.c').read_text(encoding='latin1')
assert board.index('Splash_Begin();') < board.index('  adc_init();')
assert board.index('  power_on();') < board.index('Splash_Begin();')
assert board.index('ResetToDefault();' if 'ResetToDefault();' in board else 'RadioState_ResetDefaults();') < board.index('Splash_Begin();')
task = board[board.index('void board_task()'):]
for service in ('Splash_Poll();', 'RF_SwrService();', 'RadioControls_Task();' if app == bsp else 'key_task();', 'RadioCAT_Task();', 'RadioUI_Refresh();' if app == bsp else 'board_refresh_manager();'):
    assert service in task
assert 'if (Splash_Active()) return;' in (app/'radio_ui.c').read_text(encoding='latin1')
for filename, token in ((app/'radio_controls.c', 'Splash_Cancel();'),
                        (app/'radio_rf.c', 'Splash_Cancel();'),
                        (bsp/'bsp_kenwood.c', 'Splash_Cancel();')):
    assert token in filename.read_text(encoding='latin1')
print('PASS: initialization overlap, power latch, reset ordering, RF/CAT/key service integration')
