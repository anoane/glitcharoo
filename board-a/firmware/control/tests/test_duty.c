#include "duty.h"

#include "playback.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void check_compare_bounds(void)
{
    uint32_t compare = 0u;

    assert(!connected_duty_compare(2048u, 8059u, 96u, 7963u, NULL));
    assert(!connected_duty_compare(4096u, 8059u, 96u, 7963u, &compare));
    assert(!connected_duty_compare(2048u, 255u, 96u, 159u, &compare));
    assert(!connected_duty_compare(2048u, 0xffe0u, 96u, 65000u, &compare));
    assert(!connected_duty_compare(2048u, 8059u, 4100u, 4000u, &compare));

    assert(connected_duty_compare(2048u, 8059u, 96u, 7963u, &compare));
    assert(compare == 4030u);
    assert(connected_duty_compare(128u, 8059u, 96u, 7963u, &compare));
    assert(compare == 252u);
    assert(connected_duty_compare(3967u, 8059u, 96u, 7963u, &compare));
    assert(compare == 7807u);

    assert(!connected_duty_compare(0u, 8059u, 96u, 7963u, &compare));
    assert(!connected_duty_compare(4095u, 8059u, 96u, 7963u, &compare));
    assert(!connected_duty_compare(128u, 256u, 96u, 160u, &compare));
    assert(connected_duty_compare(3967u, 0xffdfu, 96u, 0xffdfu, &compare));
    assert(compare < 0xffdfu - 96u);
}

static void check_program_limits(void)
{
    struct playback_program program;
    struct playback_segment segment = {0};
    struct playback_state state = {0};
    uint32_t crc;
    uint32_t compare;
    uint32_t start = UINT32_MAX - 20u;
    uint16_t code = 0u;

    playback_init(&program);
    assert(!connected_program_limits(&program, 8059u, 96u, 7963u));
    assert(playback_table_begin(&program, 0u, 2u));
    assert(playback_table_set(&program, 0u, 0u, 0u));
    assert(playback_table_set(&program, 0u, 1u, 4095u));
    crc = playback_table_crc(&program.banks[0].table);
    assert(!playback_table_commit(&program, 0u, crc ^ 1u));
    assert(playback_table_commit(&program, 0u, crc));
    assert(playback_program_begin(&program, 1u));
    segment.bank = 0u;
    segment.period_ms = 40u;
    segment.low = 128u;
    segment.high = 3967u;
    segment.phase = 0u;
    segment.interpolation = INTERPOLATE_LINEAR;
    segment.repetitions = 1u;
    segment.duration_ms = 40u;
    assert(playback_segment_set(&program, 0u, &segment));
    assert(playback_program_commit(&program));
    assert(connected_program_limits(&program, 8059u, 96u, 7963u));
    assert(!connected_program_limits(&program, 8059u, 300u, 7963u));
    assert(!connected_program_limits(&program, 8059u, 96u, 7700u));
    assert(!connected_program_limits(&program, 256u, 96u, 160u));
    assert(connected_program_limits(&program, 0xffdfu, 96u, 0xffdfu));

    assert(!playback_start(&program, &state, start, 39u));
    assert(playback_start(&program, &state, start, 40u));
    assert(playback_step(&program, &state, start, &code));
    assert(connected_duty_compare(code, 8059u, 96u, 7963u, &compare));
    assert(playback_step(&program, &state, 0u, &code));
    assert(state.elapsed_ms == 21u);
    playback_cancel(&state);
    assert(!state.running && state.cancelled && !state.complete);
    assert(!playback_step(&program, &state, 1u, &code));

    assert(playback_start(&program, &state, start, 40u));
    assert(!playback_step(&program, &state, 19u, &code));
    assert(!state.running && state.complete && !state.cancelled);

    program.segments[0].written = false;
    assert(!connected_program_limits(&program, 8059u, 96u, 7963u));
}

int main(void)
{
    check_compare_bounds();
    check_program_limits();
    puts("connected V6.1 HRTIM duty mapping tests passed");
    return 0;
}
