#include "bsp_board.h"
#include "bsp_oled_api.h"
#include "splash_screen.h"
#include "splash_render.h"

/* DWT is independent of TIM2, which starts after board_init. Preserve its
 * counter and other users' configuration. 72 MHz is common to both ports. */
#ifndef FX9A_SPLASH_TEST
#define REG32(a) (*(volatile uint32_t *)(a))
static void clock_enable(void)
{
    REG32(0xe000edfcUL) |= 1u << 24;
    REG32(0xe0001000UL) |= 1u;
}
static uint32_t cycles(void) { return REG32(0xe0001004UL); }
#else
extern uint32_t splash_test_cycles;
static void clock_enable(void) {}
static uint32_t cycles(void) { return splash_test_cycles; }
#endif
static bool active;
static uint32_t started;

bool Splash_Enabled(void) { return fx9a_splash_enabled(MENU.null1); }
bool Splash_Active(void) { return active; }

void Splash_Begin(void)
{
    active = false;
    if (!Splash_Enabled()) return;
    clock_enable();
    Set_Column_Address(Shift, Shift + 63u);
    Set_Row_Address(0, 63);
    Set_Write_RAM();
    char text[7];
    fx9a_splash_text_decode(MENU.null1, MENU.null2, text);
    unsigned length=fx9a_splash_text_length(text);
    /* Render directly from flash glyphs; only seven text bytes on stack. */
    for (unsigned y=0; y<64; ++y) {
        for (unsigned x=0; x<256; x+=2) {
            spi_write_data((fx9a_splash_pixel(text,length,x,y) ? 0xf0u : 0u) |
                           (fx9a_splash_pixel(text,length,x+1,y) ? 0x0fu : 0u));
        }
    }
    oled_display_on();
    started = cycles();
    active = true;
}

void Splash_Cancel(void)
{
    if (!active) return;
    active = false;
    oled_set_screen(0);
    oled_init_disp();
    DRMgr.item |= ALLItem;
}

void Splash_Poll(void)
{
    /* Unsigned subtraction handles the 32-bit cycle counter rollover. */
    if (active && (uint32_t)(cycles() - started) >= 360000000u)
        Splash_Cancel();
}
