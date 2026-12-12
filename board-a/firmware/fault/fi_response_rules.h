#ifndef BOARD_A_FAULT_FI_RESPONSE_RULES_H
#define BOARD_A_FAULT_FI_RESPONSE_RULES_H

#include <stdint.h>

#define FI_RESPONSE_MAX_NODES 32u
#define FI_RESPONSE_MAX_WINDOW_MS 5000u
#define FI_RESPONSE_SENSE_VALID 0x01u
#define FI_RESPONSE_PA10_VALID 0x02u
#define FI_RESPONSE_KNOWN_VALID_MASK 0x03u

enum fi_response_node_kind
{
    FI_RESPONSE_SENSE_RANGE = 1,
    FI_RESPONSE_SENSE_DELTA = 2,
    FI_RESPONSE_PA10_LEVEL = 3,
    FI_RESPONSE_ELAPSED_RANGE = 4,
    FI_RESPONSE_SENSE_RUN = 5,
    FI_RESPONSE_AND = 6,
    FI_RESPONSE_OR = 7,
    FI_RESPONSE_NOT = 8
};

enum fi_response_result
{
    FI_RESPONSE_WAIT = 0,
    FI_RESPONSE_MATCH = 1,
    FI_RESPONSE_EXPIRED = 2,
    FI_RESPONSE_FAULT = 3
};

/* A single bounded postfix expression. SENSE_RANGE and SENSE_RUN use
   inclusive millivolt bounds 0..7200. SENSE_DELTA uses signed inclusive
   bounds -7200..7200 relative to the supplied SENSE baseline. The
   connected Board A caller captures this before output enable, so a long
   configured action delay can make it older than the programmed glitch.
   PA10_LEVEL uses lower=0 or 1 and upper=0. ELAPSED_RANGE uses inclusive
   millisecond bounds. SENSE_RUN additionally requires 2..5000 consecutive
   qualifying observations with a maximum gap of 1..5000 ms. Unused fields
   must be zero. Boolean operators use no fields. */
struct fi_response_node
{
    uint32_t kind;
    int32_t lower;
    int32_t upper;
    uint32_t run_length;
    uint32_t maximum_gap_ms;
};

/* The observation window is relative to the instant after an action has
   ended and Board A output has been confirmed off. The last matching
   sample is strictly before timeout_ms. */
struct fi_response_spec
{
    uint32_t node_count;
    uint32_t window_start_ms;
    uint32_t window_end_ms;
    uint32_t timeout_ms;
    struct fi_response_node nodes[FI_RESPONSE_MAX_NODES];
};

/* Supply a new sample ID and timestamp on every feed. A missing source has
   its validity bit clear and its value zero. Unknown input never becomes a
   successful negative through NOT. The integrator must fault a campaign on
   an ADC hardware error rather than treating it as a missing observation. */
struct fi_response_sample
{
    uint32_t sample_id;
    uint32_t now_ms;
    uint32_t valid_mask;
    uint32_t sense_mv;
    uint32_t pa10_high;
};

struct fi_response_baseline
{
    uint32_t sense_mv;
    uint32_t valid;
};

struct fi_response_state
{
    struct fi_response_spec spec;
    uint32_t start_ms;
    uint32_t previous_ms;
    uint32_t previous_sample_id;
    uint32_t samples_seen;
    uint32_t baseline_sense_mv;
    uint32_t baseline_valid;
    uint32_t have_previous;
    uint32_t run_seen[FI_RESPONSE_MAX_NODES];
    enum fi_response_result result;
};

int fi_response_rules_node_valid(const struct fi_response_node *node, uint32_t timeout_ms);
int fi_response_rules_valid(const struct fi_response_spec *spec);
/* Return one only when a valid expression cannot evaluate TRUE without a
   fresh external SENSE observation. PA10 is an interlock, not target
   evidence, and is rejected. This is an admission check for campaigns that
   interpret a MATCH as an observed target response. */
int fi_response_rules_external_sense_guarded(const struct fi_response_spec *spec);
/* Additional admission for a fixed-period caller, such as Board A's 1 ms
   loop. Every run node must fit in the active window. */
int fi_response_rules_valid_sampled(const struct fi_response_spec *spec, uint32_t sample_period_ms);
int fi_response_rules_arm(struct fi_response_state *state, const struct fi_response_spec *spec,
                          const struct fi_response_baseline *baseline, uint32_t now_ms);
enum fi_response_result fi_response_rules_feed(struct fi_response_state *state,
                                               const struct fi_response_sample *sample);

#endif
