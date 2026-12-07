#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "vfo_accel.h"

int main(void)
{
    Fx9aVfoAccel state = {0};
    assert(fx9a_vfo_accel_step(&state, 100u, 1, false) == 1);
    assert(fx9a_vfo_accel_step(&state, 104u, 1, false) == 1);
    assert(!state.pending);
    assert(fx9a_vfo_accel_step(&state, 107u, 1, false) == 1);
    assert(state.pending == 1);
    assert(fx9a_vfo_accel_repeat(&state, 107u) == 0);
    assert(fx9a_vfo_accel_repeat(&state, 108u) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 108u) == 0);
    assert(fx9a_vfo_accel_step(&state, 108u, 1, false) == 1);
    assert(fx9a_vfo_accel_step(&state, 109u, 1, false) == 1);
    assert(state.pending == 3);
    for (unsigned i = 0; i < 1000; ++i)
        assert(fx9a_vfo_accel_step(&state, 109u, 1, false) == 1);
    assert(state.pending == 3); /* No runaway backlog. */
    assert(fx9a_vfo_accel_repeat(&state, 109u) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 109u) == 0);
    assert(fx9a_vfo_accel_repeat(&state, 110u) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 111u) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 112u) == 0);
    /* Reversing flushes positive work and starts with one negative 10 Hz step. */
    assert(fx9a_vfo_accel_step(&state, 112u, 1, false) == 1);
    assert(fx9a_vfo_accel_step(&state, 113u, -1, false) == -1);
    assert(fx9a_vfo_accel_repeat(&state, 114u) == 0);
    assert(fx9a_vfo_accel_step(&state, 114u, -1, false) == -1);
    assert(fx9a_vfo_accel_step(&state, 115u, -1, false) == -1);
    assert(state.pending == 3);
    assert(fx9a_vfo_accel_step(&state, 118u, -1, false) == -1);
    assert(state.pending == 1); /* Slowing reduces the queue immediately. */
    assert(fx9a_vfo_accel_repeat(&state, 119u) == -1);
    assert(fx9a_vfo_accel_step(&state, 119u, -1, false) == -1);
    assert(fx9a_vfo_accel_repeat(&state, 123u) == 0); /* Stale work expires. */
    assert(!state.pending);
    assert(fx9a_vfo_accel_step(&state, 124u, -1, true) == -100);
    assert(fx9a_vfo_accel_step(&state, 125u, -1, true) == -100);
    assert(fx9a_vfo_accel_repeat(&state, 126u) == 0);
    assert(fx9a_vfo_accel_step(&state, 126u, -1, false) == -1);
    assert(fx9a_vfo_accel_step(&state, 127u, -1, false) == -1);
    fx9a_vfo_accel_reset(&state);
    assert(!state.pending);
    assert(fx9a_vfo_accel_step(&state, 127u, -1, false) == -1);
    assert(fx9a_vfo_accel_step(&state, 128u, 0, false) == 0);
    assert(state.last_tick == 127u);
    fx9a_vfo_accel_reset(&state);
    assert(fx9a_vfo_accel_step(&state, UINT32_MAX - 1u, 1, false) == 1);
    assert(fx9a_vfo_accel_step(&state, UINT32_MAX, 1, false) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 0u) == 1);
    assert(fx9a_vfo_accel_step(&state, 0u, 1, false) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 1u) == 1);
    assert(fx9a_vfo_accel_repeat(&state, 10u) == 0);
    puts("PASS: fixed 10 Hz steps, paced repeats, queue cap, reversal, slowdown, TS and clock wrap");
    return 0;
}
