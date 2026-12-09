#!/usr/bin/env python3
"""Inject optical VFO edges during IRQ handling and coarse-step alignment."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
native = (root / 'cmsis_ll/CMakeLists.txt').is_file()
app = root / ('cmsis_ll/app' if native else 'RadioStation/BSP')
headers = root / ('cmsis_ll/board' if native else 'RadioStation/BSP')
key = (app / 'bsp_key.c').read_text(encoding='latin1')
vfo = (app / ('frequency_state.c' if native else 'radio_vfo.c')).read_text(encoding='latin1')
state = (app / 'radio_state.c').read_text(encoding='latin1')


def function(text, name):
    m = re.search(r'(?:static )?(?:void|bool|int32_t) ' + name + r'\([^)]*\)\s*\{', text)
    assert m, name
    end, depth = m.end(), 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[m.start():end]


alignment = (function(vfo, 'Frequency_AlignCoarse') if 'void Frequency_AlignCoarse(' in vfo else
             'void Frequency_AlignCoarse(void) { FREQ.val /= 100; inject_edge(); FREQ.val *= 100; }')
program = r'''
#include <assert.h>
#include "bsp_board.h"
#include "bsp_encoder.h"
#include "vfo_accel.h"
#ifdef FX9A_VFO_ACCEL
static Fx9aVfoAccel optical_accel;
#endif
static uint32_t fx9a_ticks_10ms;
#define frequency_step original_frequency_step
#include "bsp_frequency.h"
#undef frequency_step
#include "tuning_policy.h"
FREQ_AttrDef FREQ;
VFO_SaveDef VFO;
RADIO_AttrDef RADIO;
ATT_AttrDef ATT;
DispRefreshMgr DRMgr;
AdjustItemMgr AIMgr;
MENU_AttrDef MENU;
static struct { uint32_t IDR; } gpio;
static struct { uint32_t PR, IMR; } exti_regs;
#define EXTI (&exti_regs)
#define EXTI_Line2 4u
#define KEY_23456R1A1BK2A2B_PORT (&gpio)
#define R1A 4u
#define R1B 8u
static EncoderState optical_encoder;
#define SET 1
static bool inject_during_step, inject_during_align;
static unsigned irq_mask, direction_samples;
static unsigned next_phase;
static void set_phase(unsigned phase) {
    unsigned previous = gpio.IDR;
    gpio.IDR = ((phase & 2u) ? R1A : 0u) | ((phase & 1u) ? R1B : 0u);
    EXTI->PR |= previous ^ gpio.IDR;
}
static uint32_t __get_PRIMASK(void) { return irq_mask; }
static void __disable_irq(void) { irq_mask = 1; }
static void dispatch(void);
static void inject_edge(void) { set_phase(next_phase); if (!irq_mask) dispatch(); }
static void __set_PRIMASK(uint32_t mask) {
    if (inject_during_align) { inject_during_align = false; inject_edge(); }
    irq_mask = mask;
    if (!mask) dispatch();
}
static int EXTI_GetITStatus(unsigned line) { return !!(EXTI->PR & EXTI->IMR & line); }
static void EXTI_ClearITPendingBit(unsigned line) { EXTI->PR &= ~line; }
static void LL_EXTI_ClearFlag_0_31(unsigned line) { EXTI->PR &= ~line; }
static int GPIO_ReadInputDataBit(void *port, unsigned pin)
{ (void)port; ++direction_samples; return !!(gpio.IDR & pin); }
void MENU_SetUp(uint8_t position) { (void)position; }
void MENU_SetDown(uint8_t position) { (void)position; }
static uint32_t frequency_step(uint32_t frequency, int32_t step, uint32_t lower, uint32_t upper) {
    if (inject_during_step) {
        inject_during_step = false;
        set_phase(next_phase); /* Another edge arrives during IRQ work. */
    }
    return original_frequency_step(frequency, step, lower, upper);
}
''' + re.search(r'uint32_t BAUD\[.*?\n};', state, re.S).group() + '\n' + '\n'.join(
    function(vfo, name) for name in ('ContinuousTuning_Enabled', 'VFO_Save', 'Frequency_Set', 'Frequency_Tune')) + '\n' + \
    (function(key, 'optical_accel_reset') if 'static void optical_accel_reset(' in key else '') + '\n' + function(key, 'optical_frequency_step') + '\n' + '\n'.join(function(key, n) for n in (('optical_apply_step', 'optical_irq', 'EXTI2_IRQHandler', 'EXTI3_IRQHandler', 'OpticalTuning_Service') if native else ('optical_apply_step', 'optical_irq', 'EXTI2_IRQHandler', 'EXTI3_IRQHandler'))) + '\n' + alignment + r'''
static void dispatch(void) {
    unsigned budget = 8;
    while (EXTI->PR & EXTI->IMR & 12u) {
        assert(budget--);
        if (EXTI->PR & 4u) EXTI2_IRQHandler();
        else EXTI3_IRQHandler();
    }
}
static void sample(unsigned phase) { set_phase(phase); dispatch(); }
static unsigned cycle_ticks = 10;
static void cycle(bool down) {
    fx9a_ticks_10ms += cycle_ticks;
    sample(down ? 1u : 2u); sample(0); sample(down ? 2u : 1u); sample(3);
}
int main(void) {
    FREQ.item = VFOItem | VFOAItem;
    FREQ.numOfbaud = 3;
    MENU.null = CONT_TUNE_ON;
    EXTI->IMR = 12u;
    gpio.IDR = R1A | R1B;
    encoder_init(&optical_encoder, 3);
    FREQ.val = 705000;
    for (unsigned i = 0; i < 1000; ++i) cycle(false);
    assert(FREQ.val == 706000u);
    for (unsigned i = 0; i < 1000; ++i) cycle(true);
    assert(FREQ.val == 705000u);
    /* Retraced edges and two-bit jumps never emit a reverse count. */
    sample(2); sample(3); sample(2); sample(0); sample(2); sample(0); sample(1); sample(3);
    assert(FREQ.val == 705001u);
    sample(2); sample(1); sample(3);
    assert(FREQ.val == 705001u);
    cycle(true); assert(FREQ.val == 705000u);
    /* An edge arriving during the completed step remains pending. */
    next_phase = 2; inject_during_step = true; cycle(false);
    assert(FREQ.val == 705001u && optical_encoder.previous == 2);
    fx9a_ticks_10ms += 10;
    sample(0); sample(1); sample(3);
    assert(FREQ.val == 705002u);
    /* Complete a cycle while coarse alignment masks interrupts. */
    sample(2); sample(0); sample(1);
    FREQ.item |= TSItem;
    FREQ.val = 705037;
    next_phase = 3; inject_during_align = true;
    Frequency_AlignCoarse();
    assert(FREQ.val == 705100u && !irq_mask);
    irq_mask = 1; FREQ.val = 705037;
    Frequency_AlignCoarse();
    assert(FREQ.val == 705000u && irq_mask == 1);
    __set_PRIMASK(0);
    ATT.val = 1; cycle(false);
    assert(FREQ.val == 705000u && !EXTI->PR);
    ATT.val = 0; cycle(true);
    assert(FREQ.val == 704900u);
#ifdef FX9A_VFO_ACCEL
    FREQ.item &= ~TSItem;
    FREQ.val = 705000u;
    fx9a_vfo_accel_reset(&optical_accel);
    cycle_ticks = 1;
    cycle(false); assert(FREQ.val == 705001u);
    cycle(false); assert(FREQ.val == 705002u);
    cycle(false); assert(FREQ.val == 705003u);
    /* Wait for the physical action's frequency refresh before adding another. */
    OpticalTuning_Service(); assert(FREQ.val == 705003u);
    /* Service at most one extra 10 Hz action per tick. */
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 705004u);
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 705004u);
    ++fx9a_ticks_10ms;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 705005u);
    cycle(true); assert(FREQ.val == 705004u);
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 705004u);
    cycle(true); cycle(true); assert(FREQ.val == 705002u);
    sample(0); sample(3); /* Invalid phases discard queued repeats. */
    ++fx9a_ticks_10ms;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 705002u);
    cycle(true); cycle(true); cycle(true);
    ATT.val = 1; DRMgr.item = 0; OpticalTuning_Service();
    ATT.val = 0; ++fx9a_ticks_10ms;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 704999u);
    cycle(true); cycle(true);
    AIMgr.item = MENUSETItem; DRMgr.item = 0; OpticalTuning_Service();
    AIMgr.item = 0; ++fx9a_ticks_10ms;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 704997u);
    cycle(true); cycle(true);
    FREQ.item |= RITItem; DRMgr.item = 0; OpticalTuning_Service();
    FREQ.item &= ~RITItem; ++fx9a_ticks_10ms;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 704995u);
    cycle(true); cycle(true);
    FREQ.item |= TSItem; DRMgr.item = 0; OpticalTuning_Service();
    FREQ.item &= ~TSItem; ++fx9a_ticks_10ms;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 704993u);
    /* Never drain multiple missed ticks in one main-loop pass. */
    cycle(true); cycle(true);
    fx9a_ticks_10ms += 10;
    DRMgr.item = 0; OpticalTuning_Service(); assert(FREQ.val == 704991u);
#endif
    puts("PASS: optical quadrature directions, bounce, invalid jumps, IRQ retention, lock and TS alignment");
}
'''
with tempfile.TemporaryDirectory(prefix='fx9a-vfo-irq-') as folder:
    temp = Path(folder)
    for directory in (root / 'RadioStation/BSP', headers):
        for path in directory.glob('*.h'):
            text = path.read_text(encoding='latin1')
            if path.name == 'bsp_board.h':
                for include in ('stm32f10x_conf.h', 'stm32f1xx.h', 'bsp_delay.h'):
                    text = text.replace('#include "' + include + '"', '')
            (temp / path.name).write_text(text)
    source, binary = temp / 'test.c', temp / 'test'
    source.write_text(program)
    for acceleration in (False, True) if native else (False,):
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-Wno-unused-function', '-fsanitize=address,undefined', '-fshort-enums',
                    '-I' + str(temp), *(['-DFX9A_VFO_ACCEL=1'] if acceleration else []),
                    str(source), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
