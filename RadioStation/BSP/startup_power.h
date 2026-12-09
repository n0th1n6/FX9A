#ifndef FX9A_STARTUP_POWER_H
#define FX9A_STARTUP_POWER_H
#include <stdbool.h>
#include <stdint.h>
/* Power-on hold is not a shutdown request. Arm after 40 ms of release
 * at the existing 5 ms key-scan cadence; other keys/PTT remain available. */
typedef struct { uint8_t released; bool armed; } Fx9aStartupPower;
static inline bool fx9a_power_key_pressed(Fx9aStartupPower *state, bool pressed)
{
    if (!state->armed) {
        if (pressed) state->released = 0;
        else if (++state->released >= 8u) state->armed = true;
        return false;
    }
    return pressed;
}
#endif
