#ifndef BOARD_A_FAULT_FI_TRIGGER_RULES_H
#define BOARD_A_FAULT_FI_TRIGGER_RULES_H

#include <stdint.h>

#define FI_TRIGGER_RULE_MAX_NODES 32u
#define FI_TRIGGER_RULE_MAX_STAGES 8u
#define FI_TRIGGER_RULE_MAX_SPAN_TICKS 0x7fffffffu

#define FI_TRIGGER_RULE_PWM_VALID 0x01u
#define FI_TRIGGER_RULE_SENSE_VALID 0x02u
#define FI_TRIGGER_RULE_EVENTS_VALID 0x04u
#define FI_TRIGGER_RULE_KNOWN_VALID_MASK 0x07u

enum fi_trigger_rule_kind
{
    FI_TRIGGER_RULE_PWM_RANGE = 1,
    FI_TRIGGER_RULE_SENSE_RANGE = 2,
    FI_TRIGGER_RULE_EVENT_MASK = 3,
    FI_TRIGGER_RULE_ELAPSED_RANGE = 4,
    FI_TRIGGER_RULE_AND = 5,
    FI_TRIGGER_RULE_OR = 6,
    FI_TRIGGER_RULE_NOT = 7,
    FI_TRIGGER_RULE_SENSE_RISE = 8,
    FI_TRIGGER_RULE_SENSE_FALL = 9,
    FI_TRIGGER_RULE_PWM_HIGH_RUN = 10,
    FI_TRIGGER_RULE_SENSE_RUN = 11,
    FI_TRIGGER_RULE_PWM_HIGH_RISE = 12,
    FI_TRIGGER_RULE_PWM_HIGH_FALL = 13,
    FI_TRIGGER_RULE_PWM_PERIOD_RISE = 14,
    FI_TRIGGER_RULE_PWM_PERIOD_FALL = 15,
    FI_TRIGGER_RULE_PWM_DUTY_RANGE = 16,
    FI_TRIGGER_RULE_PWM_DUTY_RUN = 17
};

enum fi_trigger_rule_result
{
    FI_TRIGGER_RULE_WAIT = 0,
    FI_TRIGGER_RULE_MATCH = 1,
    FI_TRIGGER_RULE_EXPIRED = 2,
    FI_TRIGGER_RULE_FAULT = 3
};

/* A stage is a bounded postfix expression. PWM high and period bounds refer
   to the same complete input cycle. Zero/zero period bounds mean high-only.
   For EVENT_MASK, lower is the bit mask and upper the required masked value.
   For ELAPSED_RANGE, lower/upper are ticks since the program was armed.
   SENSE_RISE/FALL use lower/upper for positive millivolt delta and
   auxiliary_lower/upper for elapsed ticks between two consecutive fresh
   SENSE conversions. Interleaved PWM-only feeds do not break the pair.
   PWM_HIGH/PERIOD_RISE/FALL use the same fields for a positive TIM2-count
   delta and elapsed ticks between two fresh PWM observations.
   PWM_HIGH_RUN and SENSE_RUN use lower/upper for an inclusive observation
   range, auxiliary_lower for the required consecutive observation count
   (2..5000), and auxiliary_upper for the maximum tick gap between them.
   PWM_DUTY_RANGE uses an inclusive duty-ratio range in basis points
   (0..10000), computed from the high and period of one complete PWM cycle.
   PWM_DUTY_RUN uses the same ratio range and the RUN count/gap fields.
   Each run observation must be fresh. Missing observations or a sample-ID gap
   reset the run; until the required number of fresh observations have been
   seen, its Boolean value is UNKNOWN, including under NOT.
   Their max_age_ticks must be zero.
   Unused node fields must be zero. */
struct fi_trigger_rule_node
{
    uint32_t kind;
    uint32_t lower;
    uint32_t upper;
    uint32_t auxiliary_lower;
    uint32_t auxiliary_upper;
    uint32_t max_age_ticks;
};

/* Each stage owns a consecutive slice of nodes. Stage zero measures delay
   from arm; later stages measure delay from the previous matched stage. */
struct fi_trigger_rule_stage
{
    uint32_t first_node;
    uint32_t node_count;
    uint32_t minimum_delay_ticks;
    uint32_t maximum_delay_ticks;
};

struct fi_trigger_rule_spec
{
    uint32_t node_count;
    uint32_t stage_count;
    struct fi_trigger_rule_node nodes[FI_TRIGGER_RULE_MAX_NODES];
    struct fi_trigger_rule_stage stages[FI_TRIGGER_RULE_MAX_STAGES];
};

/* The integrator chooses the tick unit and supplies a new sample_id for every
   observation. Valid flags and age fields describe actual fresh observations;
   absent or stale values evaluate UNKNOWN, including under NOT. A duration
   or sample-id jump of 2^31 or more is a fail-closed fault. */
struct fi_trigger_rule_sample
{
    uint32_t sample_id;
    uint32_t now_ticks;
    uint32_t valid_mask;
    uint32_t pwm_high_ticks;
    uint32_t pwm_period_ticks;
    uint32_t pwm_age_ticks;
    uint32_t sense_mv;
    uint32_t sense_age_ticks;
    uint32_t event_bits;
    uint32_t event_age_ticks;
};

struct fi_trigger_rule_state
{
    struct fi_trigger_rule_spec spec;
    uint32_t arm_tick;
    uint32_t stage_reference_tick;
    uint32_t previous_tick;
    uint32_t previous_sample_id;
    uint32_t stage_index;
    uint32_t samples_seen;
    uint32_t have_previous;
    uint32_t previous_sense_mv;
    uint32_t previous_sense_tick;
    uint32_t have_previous_sense;
    uint32_t previous_pwm_high_ticks;
    uint32_t previous_pwm_period_ticks;
    uint32_t previous_pwm_tick;
    uint32_t have_previous_pwm;
    uint32_t run_seen[FI_TRIGGER_RULE_MAX_NODES];
    uint32_t run_matched[FI_TRIGGER_RULE_MAX_NODES];
    uint32_t run_last_tick[FI_TRIGGER_RULE_MAX_NODES];
    enum fi_trigger_rule_result result;
};

int fi_trigger_rules_valid(const struct fi_trigger_rule_spec *spec);
/* Admission for a caller that feeds at most once per sample_period_ticks.
   A match must occur strictly before outer_timeout_ticks. This checks only
   timing reachability; the caller must still supply matching observations. */
int fi_trigger_rules_valid_sampled(const struct fi_trigger_rule_spec *spec,
                                   uint32_t sample_period_ticks, uint32_t outer_timeout_ticks);
int fi_trigger_rules_arm(struct fi_trigger_rule_state *state,
                         const struct fi_trigger_rule_spec *spec, uint32_t now_ticks);
enum fi_trigger_rule_result fi_trigger_rules_feed(struct fi_trigger_rule_state *state,
                                                  const struct fi_trigger_rule_sample *sample);

#endif
