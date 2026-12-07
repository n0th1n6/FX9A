#!/usr/bin/env python3
"""Host-register tests of the optional raw CAT TX probe; no hardware access."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
program = r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#define FX9A_CAT_DIAGNOSTICS 1
#define USART_CR1_UE (1u << 13)
#define USART_CR1_TE (1u << 3)
#define USART_SR_TXE (1u << 7)
static struct { uint32_t CR, CFGR, APB2ENR; } rcc;
static struct { uint32_t MAPR; } afio;
static struct { uint32_t CRH, IDR; } gpio;
static struct { uint32_t SR, BRR, CR1, CR2, CR3, DR; } uart;
#define RCC (&rcc)
#define AFIO (&afio)
#define GPIOA (&gpio)
#define USART1 (&uart)
#include "cat_probe.h"
int main(void) {
    /* Current board clock: 16 MHz /2 *9, AHB /1 and APB2 /1. */
    const uint32_t pll = (2u<<2) | (1u<<16) | (1u<<17) | (7u<<18);
    assert(fx9a_cat_pclk2(pll, 16000000u, 8000000u) == 72000000u);
    assert(fx9a_cat_pclk2(pll | (4u<<11), 16000000u, 8000000u) == 36000000u);
    assert(fx9a_cat_pclk2(pll | (8u<<4) | (5u<<11), 16000000u, 8000000u) == 9000000u);
    assert(fx9a_cat_pclk2(2u, 16000000u, 8000000u) == 8000000u); /* SW requests PLL, SWS still HSI. */
    assert(fx9a_cat_pclk2(1u<<2, 16000000u, 8000000u) == 16000000u);
    assert(fx9a_cat_pclk2((2u<<2)|(14u<<18), 16000000u, 8000000u) == 64000000u);
    assert(fx9a_cat_pclk2((2u<<2)|(15u<<18), 16000000u, 8000000u) == 64000000u);
    assert(fx9a_cat_pclk2(3u<<2, 16000000u, 8000000u) == 0u);
    Fx9aCatProbe probe = {0};
    rcc.CFGR = pll; uart.BRR = 625; uart.CR1 = USART_CR1_UE | USART_CR1_TE;
    uart.SR = USART_SR_TXE; uart.DR = 0x99;
    fx9a_cat_probe_poll(&probe, 49); assert(!probe.sent && uart.DR == 0x99);
    fx9a_cat_probe_poll(&probe, 50); assert(probe.sent == 1 && uart.DR == 0x55);
    assert(probe.inferred_pclk2_hz == 72000000u && probe.inferred_baud == 115200u);
    fx9a_cat_probe_poll(&probe, 50); assert(probe.polls == 1);
    uart.SR = 0; uart.DR = 0x99;
    fx9a_cat_probe_poll(&probe, 100); assert(probe.sent == 1 && uart.DR == 0x99);
    uart.SR = USART_SR_TXE; uart.CR1 = USART_CR1_UE;
    fx9a_cat_probe_poll(&probe, 150); assert(probe.sent == 1);
    uart.CR1 |= USART_CR1_TE; rcc.CFGR = 0;
    fx9a_cat_probe_poll(&probe, 200); assert(probe.inferred_baud == 12800u && probe.sent == 2);
    uart.BRR = 0;
    fx9a_cat_probe_poll(&probe, 250); assert(probe.inferred_baud == 0);
    probe.last_tick = UINT32_MAX - 24u;
    fx9a_cat_probe_poll(&probe, 25u); assert(probe.sent == 4);
    puts("PASS: SWS clock decode, HSE/HSI/PLL/APB division, raw 0x55, TXE/enable gating, pacing and wrap");
}
'''
with tempfile.TemporaryDirectory(prefix='fx9a-cat-probe-') as folder:
    source = Path(folder) / 'probe.c'
    binary = Path(folder) / 'probe'
    source.write_text(program)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-I' + str(root/'RadioStation/BSP'),
                    str(source), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
