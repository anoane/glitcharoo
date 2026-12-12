#ifndef PLAYBACK_V61_H
#define PLAYBACK_V61_H
#include "lab.h"
#define PLAYBACK_TABLES 4u
#define PLAYBACK_SEGMENTS 8u
#define PLAYBACK_MAX_REPEATS 1500u
enum interpolation
{
    INTERPOLATE_HOLD,
    INTERPOLATE_LINEAR,
    INTERPOLATE_NEAREST
};
struct wave_bank
{
    struct lab_table table;
    bool committed;
    uint32_t checksum;
};
struct playback_segment
{
    uint32_t bank, period_ms, low, high, phase, interpolation, repetitions, duration_ms;
    bool written;
};
struct playback_program
{
    struct wave_bank banks[PLAYBACK_TABLES];
    struct playback_segment segments[PLAYBACK_SEGMENTS];
    uint32_t count, duration_ms, checksum;
    bool committed;
};
struct playback_state
{
    uint32_t start_ms, elapsed_ms, segment, sample_index, updates;
    bool running, complete, cancelled;
};
void playback_init(struct playback_program *p);
bool playback_table_begin(struct playback_program *p, uint32_t bank, uint32_t length);
bool playback_table_set(struct playback_program *p, uint32_t bank, uint32_t index, uint32_t value);
bool playback_table_commit(struct playback_program *p, uint32_t bank, uint32_t expected_crc);
uint32_t playback_table_crc(const struct lab_table *t);
bool playback_program_begin(struct playback_program *p, uint32_t count);
bool playback_segment_set(struct playback_program *p, uint32_t index,
                          const struct playback_segment *s);
bool playback_program_commit(struct playback_program *p);
bool playback_start(const struct playback_program *p, struct playback_state *s, uint32_t now,
                    uint32_t lease_remaining);
void playback_cancel(struct playback_state *s);
bool playback_step(const struct playback_program *p, struct playback_state *s, uint32_t now,
                   uint16_t *value);
#endif
