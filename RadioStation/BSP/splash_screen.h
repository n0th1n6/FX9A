#ifndef FX9A_SPLASH_SCREEN_H
#define FX9A_SPLASH_SCREEN_H
#include <stdbool.h>
#include <stdint.h>
#include "splash_text.h"
#define SPLASH_OFF 0x5300u
#define SPLASH_ON  0x5301u
bool Splash_Enabled(void);
void Splash_Begin(void);
void Splash_Poll(void);
void Splash_Cancel(void);
bool Splash_Active(void);
#endif
