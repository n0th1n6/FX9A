#ifndef FX9A_SPLASH_RENDER_H
#define FX9A_SPLASH_RENDER_H
#include "splash_text.h"
#include "splash_font.h"
static inline unsigned fx9a_splash_text_length(const char text[7])
{
    unsigned length=6;
    while (length && text[length-1]==' ') --length;
    return length;
}
static inline bool fx9a_splash_pixel(const char text[7], unsigned length,
                                    unsigned x, unsigned y)
{
    if (!length || y < 8 || y >= 56) return false;
    unsigned width=length*36u-4u, left=(256u-width)/2u;
    if (x < left || x >= left+width) return false;
    unsigned cell=(x-left)/36u, column=(x-left)%36u;
    if (column >= 32) return false;
    unsigned glyph=fx9a_splash_char_index(text[cell]);
    return (splash_font[glyph][(y-8)*4u+column/8u] & (0x80u>>(column%8u))) != 0;
}
#endif
