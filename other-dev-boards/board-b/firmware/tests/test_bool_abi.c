/* Compare the C89 one-byte bool and C11 _Bool layouts without hardware. */
#include "playback.h"
#include "acquisition.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct align_lab_table
{
    char first;
    struct lab_table value;
};
struct align_lab_gate
{
    char first;
    struct lab_gate value;
};
struct align_wave_bank
{
    char first;
    struct wave_bank value;
};
struct align_playback_segment
{
    char first;
    struct playback_segment value;
};
struct align_playback_program
{
    char first;
    struct playback_program value;
};
struct align_playback_state
{
    char first;
    struct playback_state value;
};

static uint32_t hash_bytes(uint32_t hash, const void *input, size_t length)
{
    const unsigned char *bytes = (const unsigned char *)input;
    size_t index;
    for (index = 0u; index < length; ++index)
    {
        hash ^= (uint32_t)bytes[index];
        hash *= 16777619u;
    }
    return hash;
}

int main(void)
{
    struct lab_table table;
    struct lab_gate gate;
    struct playback_program program;
    struct playback_state state;
    uint32_t hash = 2166136261u;

    (void)memset(&table, 0, sizeof table);
    (void)memset(&gate, 0, sizeof gate);
    (void)memset(&program, 0, sizeof program);
    (void)memset(&state, 0, sizeof state);
    table.values[0] = 0x1234u;
    table.written[0] = true;
    table.length = 4u;
    gate.mode = LAB_PWM;
    gate.armed = true;
    gate.limits_set = true;
    gate.rate = 1000u;
    program.banks[0].table = table;
    program.banks[0].committed = true;
    program.segments[0].written = true;
    program.count = 1u;
    program.committed = true;
    state.running = true;
    state.updates = 3u;

    hash = hash_bytes(hash, &table, sizeof table);
    hash = hash_bytes(hash, &gate, sizeof gate);
    hash = hash_bytes(hash, &program, sizeof program);
    hash = hash_bytes(hash, &state, sizeof state);
    (void)printf("bool %lu %u %u\n", (unsigned long)sizeof(bool), (unsigned)false, (unsigned)true);
    (void)printf("lab_table %lu %lu %lu %lu\n", (unsigned long)sizeof table,
                 (unsigned long)offsetof(struct align_lab_table, value),
                 (unsigned long)offsetof(struct lab_table, written),
                 (unsigned long)offsetof(struct lab_table, length));
    (void)printf("lab_gate %lu %lu %lu %lu\n", (unsigned long)sizeof gate,
                 (unsigned long)offsetof(struct align_lab_gate, value),
                 (unsigned long)offsetof(struct lab_gate, armed),
                 (unsigned long)offsetof(struct lab_gate, deadline));
    (void)printf("wave_bank %lu %lu %lu\n", (unsigned long)sizeof(struct wave_bank),
                 (unsigned long)offsetof(struct align_wave_bank, value),
                 (unsigned long)offsetof(struct wave_bank, checksum));
    (void)printf("playback_segment %lu %lu %lu\n", (unsigned long)sizeof(struct playback_segment),
                 (unsigned long)offsetof(struct align_playback_segment, value),
                 (unsigned long)offsetof(struct playback_segment, written));
    (void)printf("playback_program %lu %lu %lu %lu\n", (unsigned long)sizeof program,
                 (unsigned long)offsetof(struct align_playback_program, value),
                 (unsigned long)offsetof(struct playback_program, segments),
                 (unsigned long)offsetof(struct playback_program, committed));
    (void)printf("playback_state %lu %lu %lu\n", (unsigned long)sizeof state,
                 (unsigned long)offsetof(struct align_playback_state, value),
                 (unsigned long)offsetof(struct playback_state, running));
    (void)printf("canonical_struct_bytes_fnv32 %lu\n", (unsigned long)hash);
    return 0;
}
