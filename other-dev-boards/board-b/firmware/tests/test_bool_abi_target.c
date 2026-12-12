/* Compile the same wire/state layout assertions for C89 and C11 on ARM. */
#include "playback.h"
#include "acquisition.h"

#include <stddef.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#define ABI_CHECK(name, condition) _Static_assert((condition), #name)
#else
#define ABI_CHECK(name, condition) typedef char name[(condition) ? 1 : -1]
#endif

struct align_lab_table_target
{
    char first;
    struct lab_table value;
};
struct align_lab_gate_target
{
    char first;
    struct lab_gate value;
};
struct align_wave_bank_target
{
    char first;
    struct wave_bank value;
};
struct align_playback_segment_target
{
    char first;
    struct playback_segment value;
};
struct align_playback_program_target
{
    char first;
    struct playback_program value;
};
struct align_playback_state_target
{
    char first;
    struct playback_state value;
};

ABI_CHECK(bool_width, sizeof(bool) == 1u);
ABI_CHECK(lab_table_size, sizeof(struct lab_table) == 196u);
ABI_CHECK(lab_table_alignment, offsetof(struct align_lab_table_target, value) == 4u);
ABI_CHECK(lab_table_written_offset, offsetof(struct lab_table, written) == 128u);
ABI_CHECK(lab_table_length_offset, offsetof(struct lab_table, length) == 192u);
ABI_CHECK(lab_gate_size, sizeof(struct lab_gate) == 36u);
ABI_CHECK(lab_gate_alignment, offsetof(struct align_lab_gate_target, value) == 4u);
ABI_CHECK(lab_gate_armed_offset, offsetof(struct lab_gate, armed) == 8u);
ABI_CHECK(lab_gate_deadline_offset, offsetof(struct lab_gate, deadline) == 12u);
ABI_CHECK(wave_bank_size, sizeof(struct wave_bank) == 204u);
ABI_CHECK(wave_bank_alignment, offsetof(struct align_wave_bank_target, value) == 4u);
ABI_CHECK(wave_bank_checksum_offset, offsetof(struct wave_bank, checksum) == 200u);
ABI_CHECK(playback_segment_size, sizeof(struct playback_segment) == 36u);
ABI_CHECK(playback_segment_alignment, offsetof(struct align_playback_segment_target, value) == 4u);
ABI_CHECK(playback_segment_written_offset, offsetof(struct playback_segment, written) == 32u);
ABI_CHECK(playback_program_size, sizeof(struct playback_program) == 1120u);
ABI_CHECK(playback_program_alignment, offsetof(struct align_playback_program_target, value) == 4u);
ABI_CHECK(playback_program_segments_offset, offsetof(struct playback_program, segments) == 816u);
ABI_CHECK(playback_program_committed_offset, offsetof(struct playback_program, committed) == 1116u);
ABI_CHECK(playback_state_size, sizeof(struct playback_state) == 24u);
ABI_CHECK(playback_state_alignment, offsetof(struct align_playback_state_target, value) == 4u);
ABI_CHECK(playback_state_running_offset, offsetof(struct playback_state, running) == 20u);
