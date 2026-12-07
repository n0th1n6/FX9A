#ifndef FX9A_VFO_ACCEL_H
#define FX9A_VFO_ACCEL_H
#include <stdint.h>
#include <stdbool.h>

/* All fine-tuning actions remain one 10 Hz unit. Velocity schedules a few
 * additional actions for the main loop, at most one per 10 ms clock tick.
 * TS remains an explicit 1 kHz action, without automatic repeats.
 */
typedef struct {
    uint32_t last_tick;
    uint32_t repeat_tick;
    int8_t direction;
    uint8_t fast_intervals;
    uint8_t pending;
    bool coarse;
    bool initialized;
} Fx9aVfoAccel;

static inline void fx9a_vfo_accel_reset(Fx9aVfoAccel *state)
{
    state->initialized = false;
    state->fast_intervals = 0;
    state->pending = 0;
}

static inline int32_t fx9a_vfo_accel_step(Fx9aVfoAccel *state,
                                        uint32_t tick, int8_t direction,
                                        bool coarse)
{
    if (direction == 0) return 0;
    uint32_t delta = tick - state->last_tick;
    bool restart = !state->initialized || direction != state->direction ||
                   coarse != state->coarse;
    state->initialized = true;
    state->last_tick = tick;
    state->direction = direction;
    state->coarse = coarse;
    uint8_t repeats = 0;
    if (restart || coarse || delta > 3u) {
        state->fast_intervals = 0;
        state->pending = 0;
    } else if (delta <= 1u) {
        if (state->fast_intervals < 2u) ++state->fast_intervals;
        repeats = state->fast_intervals >= 2u ? 3u : 1u;
    } else {
        state->fast_intervals = 0;
        repeats = 1u;
        /* Slowing down also reduces any outstanding repeat burst. */
        if (state->pending > 1u) state->pending = 1u;
    }
    if (repeats) {
        if (!state->pending) state->repeat_tick = tick;
        unsigned pending = state->pending + repeats;
        state->pending = pending > repeats ? repeats : (uint8_t)pending;
    }
    int32_t step = coarse ? 100 : 1;
    return direction > 0 ? step : -step;
}

static inline int32_t fx9a_vfo_accel_repeat(Fx9aVfoAccel *state, uint32_t tick)
{
    if (!state->initialized || state->coarse || !state->pending) return 0;
    /* Drop stale work rather than catching up after a blocked main loop. */
    if (tick - state->last_tick > 3u) {
        fx9a_vfo_accel_reset(state);
        return 0;
    }
    if (tick == state->repeat_tick) return 0;
    state->repeat_tick = tick;
    --state->pending;
    return state->direction > 0 ? 1 : -1;
}
#endif
