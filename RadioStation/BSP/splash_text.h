#ifndef FX9A_SPLASH_TEXT_H
#define FX9A_SPLASH_TEXT_H
#include <stdbool.h>
#include <stdint.h>
#define SPLASH_TEXT_LENGTH 6u
#define SPLASH_TEXT_RADIX 37u
#define SPLASH_TEXT_LIMIT 2565726409u /* 37^6 fits the reserved uint32_t. */
#define SPLASH_TEXT_OFF 0x5400u
#define SPLASH_TEXT_ON  0x5401u
#define SPLASH_TEXT_ALPHABET " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
static inline bool fx9a_splash_text_configured(uint16_t setting, uint32_t code)
{
    return (setting == SPLASH_TEXT_ON || setting == SPLASH_TEXT_OFF) &&
           code < SPLASH_TEXT_LIMIT;
}
static inline bool fx9a_splash_enabled(uint16_t setting)
{
    return setting != 0x5300u && setting != SPLASH_TEXT_OFF;
}
static inline unsigned fx9a_splash_char_index(char c)
{
    if (c >= 'A' && c <= 'Z') return 1u + (unsigned)(c-'A');
    if (c >= '0' && c <= '9') return 27u + (unsigned)(c-'0');
    return 0;
}
static inline void fx9a_splash_text_decode(uint16_t setting, uint32_t code, char text[7])
{
    static const char alphabet[] = SPLASH_TEXT_ALPHABET;
    static const char fallback[] = "4G1ZYS";
    if (!fx9a_splash_text_configured(setting, code)) {
        for (unsigned i=0; i<7; ++i) text[i] = fallback[i];
        return;
    }
    for (unsigned i=0; i<6; ++i) {
        text[i] = alphabet[code % SPLASH_TEXT_RADIX];
        code /= SPLASH_TEXT_RADIX;
    }
    text[6] = 0;
}
static inline uint32_t fx9a_splash_text_encode(const char text[6])
{
    uint32_t code=0, factor=1;
    for (unsigned i=0; i<6; ++i) {
        code += fx9a_splash_char_index(text[i]) * factor;
        factor *= SPLASH_TEXT_RADIX;
    }
    return code;
}
static inline uint32_t fx9a_splash_text_edit(uint16_t setting, uint32_t code,
                                           unsigned position, int direction)
{
    static const char alphabet[] = SPLASH_TEXT_ALPHABET;
    char text[7];
    fx9a_splash_text_decode(setting, code, text);
    if (position < 6) {
        unsigned index = fx9a_splash_char_index(text[position]);
        text[position] = direction == 0 ? ' ' :
            alphabet[(index + (direction > 0 ? 1u : 36u)) % 37u];
    }
    return fx9a_splash_text_encode(text);
}
#endif
