#include "b_lease.h"
#include "b_mode.h"
#include "b_output.h"
#include "playback.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_finite_dac_s_playlist(void)
{
    struct playback_program program;
    struct playback_state state = {0};
    struct playback_segment segment = {0};
    struct b_source_lease lease = {0u, 0u, 0u};
    struct b_source_state source = {1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u};
    uint32_t disable = 0u;
    uint32_t dac_control = 1u;
    uint32_t gpio_mode = 0u;
    uint16_t code = 0u;
    uint32_t now;
    uint32_t writes_after_expiry = 0u;

    playback_init(&program);
    assert(b_source_is_passive(&source));
    assert(playback_table_begin(&program, 0u, 2u));
    assert(playback_table_set(&program, 0u, 0u, 0u));
    assert(playback_table_set(&program, 0u, 1u, 4095u));
    assert(playback_table_commit(&program, 0u, playback_table_crc(&program.banks[0].table)));
    assert(playback_program_begin(&program, 1u));
    segment.bank = 0u;
    segment.period_ms = 20u;
    segment.low = 128u;
    segment.high = 3967u;
    segment.interpolation = INTERPOLATE_LINEAR;
    segment.repetitions = 5u;
    segment.duration_ms = 100u;
    assert(playback_segment_set(&program, 0u, &segment));
    assert(playback_program_commit(&program));
    assert(program.duration_ms == 100u);
    assert(!playback_start(&program, &state, 0u, 99u));
    assert(playback_start(&program, &state, 0u, 100u));
    assert(b_lease_configure(&lease, 0u, 100u));
    for (now = 0u; now <= 100u; ++now)
    {
        /* Firmware closes the gate first. An exact boundary marks complete
           without writing another DAC sample. */
        if (b_lease_expire(&lease, now))
        {
            if (state.running && now >= program.duration_ms)
            {
                assert(!playback_step(&program, &state, now, &code));
            }
            b_output_cut(&disable, &dac_control, &gpio_mode, 0x100u, 1u);
        }
        if (state.running)
        {
            if (b_lease_live(&lease, now))
            {
                assert(playback_step(&program, &state, now, &code));
                assert(code >= 128u && code <= 3967u);
            }
            else
            {
                ++writes_after_expiry;
            }
        }
    }
    assert(writes_after_expiry == 0u);
    assert(state.complete && !state.cancelled && !state.running);
    assert(!lease.active);
    assert(disable == 0x100u && dac_control == 0u);
    assert(((gpio_mode >> 8u) & 3u) == 3u); /* PA4 analog/off */
}

static void test_table_change_invalidates_program(void)
{
    struct playback_program program;
    playback_init(&program);
    assert(playback_table_begin(&program, 0u, 2u));
    assert(playback_table_set(&program, 0u, 0u, 0u));
    assert(playback_table_set(&program, 0u, 1u, 4095u));
    assert(playback_table_commit(&program, 0u, playback_table_crc(&program.banks[0].table)));
    assert(playback_program_begin(&program, 1u));
    assert(!playback_program_commit(&program)); /* segment absent */
    assert(playback_table_set(&program, 0u, 1u, 2048u));
    assert(!program.banks[0].committed && !program.committed);
}

int main(void)
{
    test_finite_dac_s_playlist();
    test_table_change_invalidates_program();
    puts("connected B DAC S playlist: pass");
    return 0;
}
