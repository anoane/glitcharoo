#include "playback.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    struct playback_program p;
    playback_init(&p);
    struct playback_state state = {0};
    uint16_t value;
    assert(!playback_start(&p, &state, 0, 30000));
    assert(!playback_table_begin(&p, 4, 2));
    assert(playback_table_begin(&p, 0, 4));
    assert(playback_table_set(&p, 0, 0, 0));
    assert(playback_table_set(&p, 0, 1, 4095));
    assert(playback_table_set(&p, 0, 2, 4095));
    assert(!playback_table_commit(&p, 0, 0));
    assert(playback_table_set(&p, 0, 3, 0));
    uint32_t crc = playback_table_crc(&p.banks[0].table);
    assert(!playback_table_commit(&p, 0, crc ^ 1u));
    assert(playback_table_commit(&p, 0, crc));
    assert(playback_program_begin(&p, 2));
    struct playback_segment seg = {.bank = 0,
                                   .period_ms = 40,
                                   .low = 128,
                                   .high = 3967,
                                   .phase = 0,
                                   .interpolation = INTERPOLATE_LINEAR,
                                   .repetitions = 2,
                                   .duration_ms = 80};
    assert(playback_segment_set(&p, 0, &seg));
    assert(!playback_program_commit(&p));
    seg.interpolation = INTERPOLATE_HOLD;
    seg.duration_ms = 40;
    seg.repetitions = 1;
    assert(playback_segment_set(&p, 1, &seg));
    assert(playback_program_commit(&p));
    assert(p.duration_ms == 120);
    assert(!playback_start(&p, &state, UINT32_MAX - 10, 119));
    assert(playback_start(&p, &state, UINT32_MAX - 10, 120));
    assert(playback_step(&p, &state, UINT32_MAX - 10, &value) && value == 128);
    assert(playback_step(&p, &state, UINT32_MAX - 5, &value) && value >= 2046 && value <= 2048);
    assert(playback_step(&p, &state, UINT32_MAX, &value) && value == 3967);
    assert(playback_step(&p, &state, 69, &value) && state.segment == 1 && value == 128);
    assert(playback_step(&p, &state, 74, &value) && value == 128);
    assert(!playback_step(&p, &state, 109, &value) && state.complete && !state.cancelled);
    assert(playback_start(&p, &state, 0, 120));
    playback_cancel(&state);
    assert(state.cancelled && !state.running && !state.complete);
    assert(playback_table_set(&p, 0, 0, 1));
    assert(!p.committed);
    assert(!playback_start(&p, &state, 0, 30000));
    assert(!playback_segment_set(&p, 0, &seg));
    assert(playback_table_commit(&p, 0, playback_table_crc(&p.banks[0].table)));
    assert(playback_program_begin(&p, 1));
    seg.duration_ms = 30001;
    assert(!playback_segment_set(&p, 0, &seg));
    seg.duration_ms = 1;
    seg.period_ms = 19;
    assert(!playback_segment_set(&p, 0, &seg));
    puts("V6.1 playback tests passed: interpolation, playlist boundaries, wrap, finite lease, CRC "
         "and cancellation");
    return 0;
}
