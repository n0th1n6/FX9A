#ifndef FX9A_CAT_PROBE_H
#define FX9A_CAT_PROBE_H
#include <stdint.h>

/* STM32F103 high-density clock tree, decoded from SWS (actual source),
 * not SW (requested source). Pass the physical crystal frequency explicitly.
 * USART1 is on APB2; unlike timers its clock is not doubled by APB division.
 */
static inline uint32_t fx9a_cat_pclk2(uint32_t cfgr, uint32_t hse, uint32_t hsi)
{
    static const uint8_t ahb_shift[16] = {0,0,0,0,0,0,0,0,1,2,3,4,6,7,8,9};
    static const uint8_t apb_shift[8] = {0,0,0,0,1,2,3,4};
    uint32_t source = (cfgr >> 2) & 3u;
    uint32_t clock;
    if (source == 0u) clock = hsi;
    else if (source == 1u) clock = hse;
    else if (source == 2u) {
        uint32_t mul = ((cfgr >> 18) & 15u) + 2u;
        if (mul > 16u) mul = 16u;
        uint32_t input = (cfgr & (1u << 16)) ?
            hse / ((cfgr & (1u << 17)) ? 2u : 1u) : hsi / 2u;
        clock = input * mul;
    } else return 0u;
    return clock >> (ahb_shift[(cfgr >> 4) & 15u] + apb_shift[(cfgr >> 11) & 7u]);
}

#ifdef FX9A_CAT_DIAGNOSTICS
/* Debugger-visible snapshot. No DMA, parser, printf, waits or RX data reads.
 * This is an exclusive TX wire test, not a CAT-compatible operating mode.
 */
typedef struct {
    uint32_t last_tick, polls, sent;
    uint32_t rcc_cr, rcc_cfgr, apb2enr, afio_mapr, gpioa_crh, gpioa_idr;
    uint32_t usart_sr, brr, cr1, cr2, cr3;
    uint32_t inferred_pclk2_hz, inferred_baud;
} Fx9aCatProbe;

static inline void fx9a_cat_probe_poll(volatile Fx9aCatProbe *probe, uint32_t tick)
{
    if (tick - probe->last_tick < 50u) return;
    probe->last_tick = tick;
    ++probe->polls;
    probe->rcc_cr = RCC->CR;
    probe->rcc_cfgr = RCC->CFGR;
    probe->apb2enr = RCC->APB2ENR;
    probe->afio_mapr = AFIO->MAPR;
    probe->gpioa_crh = GPIOA->CRH;
    probe->gpioa_idr = GPIOA->IDR;
    probe->usart_sr = USART1->SR;
    probe->brr = USART1->BRR;
    probe->cr1 = USART1->CR1;
    probe->cr2 = USART1->CR2;
    probe->cr3 = USART1->CR3;
    probe->inferred_pclk2_hz = fx9a_cat_pclk2(probe->rcc_cfgr, 16000000u, 8000000u);
    probe->inferred_baud = probe->brr ? probe->inferred_pclk2_hz / probe->brr : 0u;
    if ((probe->cr1 & (USART_CR1_UE | USART_CR1_TE)) ==
        (USART_CR1_UE | USART_CR1_TE) && (probe->usart_sr & USART_SR_TXE)) {
        USART1->DR = 0x55u;
        ++probe->sent;
    }
}
#endif
#endif
