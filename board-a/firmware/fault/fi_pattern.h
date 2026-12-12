#ifndef BOARD_A_FAULT_FI_PATTERN_H
#define BOARD_A_FAULT_FI_PATTERN_H

#include <stdint.h>

#define FI_PATTERN_MAX_STEPS 16u
#define FI_PATTERN_MAX_CANDIDATES 16u
#define FI_PATTERN_MAX_GAP_NS 1000000000u

enum fi_pattern_status
{
    FI_PATTERN_NO_MATCH = 0,
    FI_PATTERN_MATCH = 1,
    FI_PATTERN_INVALID = -1,
    FI_PATTERN_OVERRUN = -2
};

struct fi_pattern_step
{
    uint32_t mask;
    uint32_t value;
    uint32_t min_gap_ns;
    uint32_t max_gap_ns;
};

struct fi_pattern_spec
{
    uint32_t count;
    struct fi_pattern_step steps[FI_PATTERN_MAX_STEPS];
};

struct fi_pattern_event
{
    uint64_t timestamp_ns;
    uint32_t bits;
};

struct fi_pattern_candidate
{
    uint32_t next_step;
    uint64_t previous_ns;
};

struct fi_pattern_matcher
{
    struct fi_pattern_spec spec;
    struct fi_pattern_candidate candidates[FI_PATTERN_MAX_CANDIDATES];
    uint32_t candidate_count;
    uint32_t overrun;
    uint32_t has_timestamp;
    uint64_t last_timestamp_ns;
};

/* Each feed is one captured transition with a digital snapshot. Nonmatching
   transitions break a candidate. Overlapping prefixes remain independent. */
enum fi_pattern_status fi_pattern_init(struct fi_pattern_matcher *matcher,
                                       const struct fi_pattern_spec *spec);
enum fi_pattern_status fi_pattern_feed(struct fi_pattern_matcher *matcher,
                                       const struct fi_pattern_event *event);
void fi_pattern_lost(struct fi_pattern_matcher *matcher);
void fi_pattern_clear(struct fi_pattern_matcher *matcher);

#endif
