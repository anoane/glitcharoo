#include "duty.h"
#include "playback.h"
#include "protocol.h"
#include "session.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    struct playback_program program;
    struct playback_segment segment = {0};
    struct playback_state state = {0};
    struct connected_start_guard guard = {false, false, false, true, true, false, false};
    uint32_t values[9] = {0u};
    uint32_t crc;
    uint32_t compare;
    uint32_t checksum;
    uint16_t code = 0u;
    char crc_text[11];
    char begin[] = "WAVE_TABLE_BEGIN";
    char zero[] = "0";
    char one[] = "1";
    char two[] = "2";
    char forty[] = "40";
    char low[] = "128";
    char high[] = "3967";
    char bad_crc[] = "4294967296";
    char *table_begin[] = {begin, zero, two};
    char *table_commit[] = {begin, zero, crc_text};
    char *program_segment[] = {begin, zero, zero, forty, low, high, zero, one, one, forty};

    playback_init(&program);
    assert(!connected_parse_args(table_begin, 2, 1, values, 2));
    assert(connected_parse_args(table_begin, 3, 1, values, 2));
    assert(playback_table_begin(&program, values[0], values[1]));
    assert(playback_table_set(&program, 0u, 0u, 0u));
    assert(playback_table_set(&program, 0u, 1u, 4095u));

    crc = playback_table_crc(&program.banks[0].table);
    assert(connected_format_u32(crc, crc_text) != 0u);
    table_commit[2] = bad_crc;
    assert(!connected_parse_args(table_commit, 3, 1, values, 2));
    table_commit[2] = crc_text;
    assert(connected_parse_args(table_commit, 3, 1, values, 2));
    assert(values[1] == crc);
    assert(!playback_table_commit(&program, values[0], crc ^ 1u));
    assert(playback_table_commit(&program, values[0], values[1]));

    assert(playback_program_begin(&program, 1u));
    assert(!connected_parse_args(program_segment, 9, 1, values, 9));
    assert(connected_parse_args(program_segment, 10, 1, values, 9));
    segment.bank = values[1];
    segment.period_ms = values[2];
    segment.low = values[3];
    segment.high = values[4];
    segment.phase = values[5];
    segment.interpolation = values[6];
    segment.repetitions = values[7];
    segment.duration_ms = values[8];
    assert(playback_segment_set(&program, values[0], &segment));
    assert(playback_program_commit(&program));
    assert(connected_program_limits(&program, 8059u, 96u, 7963u));
    assert(!connected_program_limits(&program, 8059u, 96u, 7700u));

    assert(connected_format_u32(program.checksum, crc_text) != 0u);
    assert(connected_parse_u32(crc_text, &checksum));
    assert(checksum == program.checksum);

    assert(connected_start_allowed(&guard, false));
    assert(connected_lease_fits_new(100u, program.duration_ms));
    guard.fault_latched = true;
    assert(!connected_start_allowed(&guard, false));
    guard.fault_latched = false;
    guard.interlock_open = true;
    assert(!connected_start_allowed(&guard, false));
    assert(connected_unwired_start_allowed(&guard));
    guard.state_protection_enabled = false;
    assert(!connected_unwired_start_allowed(&guard));
    guard.state_protection_enabled = true;
    guard.interlock_open = false;

    assert(playback_start(&program, &state, UINT32_MAX - 20u, 100u));
    assert(playback_step(&program, &state, UINT32_MAX - 20u, &code));
    assert(connected_duty_compare(code, 8059u, 96u, 7963u, &compare));
    assert(playback_step(&program, &state, 0u, &code));
    assert(state.elapsed_ms == 21u);
    playback_cancel(&state);
    playback_cancel(&state);
    assert(!state.running && state.cancelled);
    assert(!playback_step(&program, &state, 1u, &code));

    segment.duration_ms = 1u;
    assert(playback_segment_set(&program, 0u, &segment));
    assert(playback_program_commit(&program));
    assert(playback_start(&program, &state, 100u, 100u));
    assert(playback_step(&program, &state, 100u, &code));
    assert(!playback_step(&program, &state, 101u, &code));
    assert(!state.running && state.complete && !state.cancelled);

    puts("connected V6.1 core flow tests passed");
    return 0;
}
