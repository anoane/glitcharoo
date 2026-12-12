#include "fi_trigger_rules.h"

#include <stddef.h>
#include <stdint.h>

#define FI_RULE_FALSE 0u
#define FI_RULE_TRUE 1u
#define FI_RULE_UNKNOWN 2u

struct fi_rule_eval_context
{
    uint32_t arm_elapsed;
    uint32_t node_index;
    uint32_t id_step;
};

static int fi_rule_node_zero(const struct fi_trigger_rule_node *node)
{
    return node->kind == 0u && node->lower == 0u && node->upper == 0u &&
           node->auxiliary_lower == 0u && node->auxiliary_upper == 0u && node->max_age_ticks == 0u;
}

static int fi_rule_stage_zero(const struct fi_trigger_rule_stage *stage)
{
    return stage->first_node == 0u && stage->node_count == 0u && stage->minimum_delay_ticks == 0u &&
           stage->maximum_delay_ticks == 0u;
}

static int fi_rule_node_valid(const struct fi_trigger_rule_node *node)
{
    if (node->max_age_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS)
    {
        return 0;
    }
    switch (node->kind)
    {
        case FI_TRIGGER_RULE_PWM_RANGE:
            return node->lower >= 1u && node->lower <= node->upper && node->upper <= 2046u &&
                   ((node->auxiliary_lower == 0u && node->auxiliary_upper == 0u) ||
                    (node->auxiliary_lower >= 8u &&
                     node->auxiliary_lower <= node->auxiliary_upper &&
                     node->auxiliary_upper <= 2046u && node->lower < node->auxiliary_upper));
        case FI_TRIGGER_RULE_PWM_DUTY_RANGE:
            return node->lower <= node->upper && node->upper <= 10000u &&
                   node->auxiliary_lower == 0u && node->auxiliary_upper == 0u;
        case FI_TRIGGER_RULE_SENSE_RANGE:
            return node->lower <= node->upper && node->upper <= 7200u &&
                   node->auxiliary_lower == 0u && node->auxiliary_upper == 0u;
        case FI_TRIGGER_RULE_EVENT_MASK:
            return node->lower != 0u && (node->upper & ~node->lower) == 0u &&
                   node->auxiliary_lower == 0u && node->auxiliary_upper == 0u;
        case FI_TRIGGER_RULE_ELAPSED_RANGE:
            return node->lower <= node->upper && node->upper <= FI_TRIGGER_RULE_MAX_SPAN_TICKS &&
                   node->auxiliary_lower == 0u && node->auxiliary_upper == 0u &&
                   node->max_age_ticks == 0u;
        case FI_TRIGGER_RULE_SENSE_RISE:
        case FI_TRIGGER_RULE_SENSE_FALL:
            return node->lower >= 1u && node->lower <= node->upper && node->upper <= 7200u &&
                   node->auxiliary_lower >= 1u && node->auxiliary_lower <= node->auxiliary_upper &&
                   node->auxiliary_upper <= FI_TRIGGER_RULE_MAX_SPAN_TICKS &&
                   node->max_age_ticks == 0u;
        case FI_TRIGGER_RULE_PWM_HIGH_RUN:
            return node->lower >= 1u && node->lower <= node->upper && node->upper <= 2045u &&
                   node->auxiliary_lower >= 2u && node->auxiliary_lower <= 5000u &&
                   node->auxiliary_upper >= 1u &&
                   node->auxiliary_upper <= FI_TRIGGER_RULE_MAX_SPAN_TICKS &&
                   node->max_age_ticks == 0u;
        case FI_TRIGGER_RULE_SENSE_RUN:
            return node->lower <= node->upper && node->upper <= 7200u &&
                   node->auxiliary_lower >= 2u && node->auxiliary_lower <= 5000u &&
                   node->auxiliary_upper >= 1u &&
                   node->auxiliary_upper <= FI_TRIGGER_RULE_MAX_SPAN_TICKS &&
                   node->max_age_ticks == 0u;
        case FI_TRIGGER_RULE_PWM_DUTY_RUN:
            return node->lower <= node->upper && node->upper <= 10000u &&
                   node->auxiliary_lower >= 2u && node->auxiliary_lower <= 5000u &&
                   node->auxiliary_upper >= 1u &&
                   node->auxiliary_upper <= FI_TRIGGER_RULE_MAX_SPAN_TICKS &&
                   node->max_age_ticks == 0u;
        case FI_TRIGGER_RULE_PWM_HIGH_RISE:
        case FI_TRIGGER_RULE_PWM_HIGH_FALL:
        case FI_TRIGGER_RULE_PWM_PERIOD_RISE:
        case FI_TRIGGER_RULE_PWM_PERIOD_FALL:
            return node->lower >= 1u && node->lower <= node->upper && node->upper <= 2046u &&
                   node->auxiliary_lower >= 1u && node->auxiliary_lower <= node->auxiliary_upper &&
                   node->auxiliary_upper <= FI_TRIGGER_RULE_MAX_SPAN_TICKS &&
                   node->max_age_ticks == 0u;
        case FI_TRIGGER_RULE_AND:
        case FI_TRIGGER_RULE_OR:
        case FI_TRIGGER_RULE_NOT:
            return node->lower == 0u && node->upper == 0u && node->auxiliary_lower == 0u &&
                   node->auxiliary_upper == 0u && node->max_age_ticks == 0u;
        default:
            return 0;
    }
}

int fi_trigger_rules_valid(const struct fi_trigger_rule_spec *spec)
{
    uint32_t stage_index;
    uint32_t node_index;
    uint32_t next_node;
    uint32_t depth;
    const struct fi_trigger_rule_stage *stage;
    const struct fi_trigger_rule_node *node;

    if (spec == NULL || spec->node_count == 0u || spec->node_count > FI_TRIGGER_RULE_MAX_NODES ||
        spec->stage_count == 0u || spec->stage_count > FI_TRIGGER_RULE_MAX_STAGES)
    {
        return 0;
    }
    next_node = 0u;
    for (stage_index = 0u; stage_index < spec->stage_count; ++stage_index)
    {
        stage = &spec->stages[stage_index];
        if (stage->first_node != next_node || stage->node_count == 0u ||
            stage->node_count > spec->node_count - next_node ||
            stage->minimum_delay_ticks > stage->maximum_delay_ticks ||
            stage->maximum_delay_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS)
        {
            return 0;
        }
        depth = 0u;
        for (node_index = next_node; node_index < next_node + stage->node_count; ++node_index)
        {
            node = &spec->nodes[node_index];
            if (fi_rule_node_valid(node) == 0)
            {
                return 0;
            }
            if (node->kind == FI_TRIGGER_RULE_NOT)
            {
                if (depth < 1u)
                {
                    return 0;
                }
            }
            else if (node->kind == FI_TRIGGER_RULE_AND || node->kind == FI_TRIGGER_RULE_OR)
            {
                if (depth < 2u)
                {
                    return 0;
                }
                --depth;
            }
            else
            {
                ++depth;
            }
        }
        if (depth != 1u)
        {
            return 0;
        }
        next_node += stage->node_count;
    }
    if (next_node != spec->node_count)
    {
        return 0;
    }
    for (node_index = spec->node_count; node_index < FI_TRIGGER_RULE_MAX_NODES; ++node_index)
    {
        if (fi_rule_node_zero(&spec->nodes[node_index]) == 0)
        {
            return 0;
        }
    }
    for (stage_index = spec->stage_count; stage_index < FI_TRIGGER_RULE_MAX_STAGES; ++stage_index)
    {
        if (fi_rule_stage_zero(&spec->stages[stage_index]) == 0)
        {
            return 0;
        }
    }
    return 1;
}

/* Earliest time at which this postfix expression can provide a known TRUE.
   A run needs N fresh evaluations. OR may use its faster branch; AND and
   NOT cannot infer a missing run from an UNKNOWN prefix. */
static uint32_t fi_rule_stage_latency(const struct fi_trigger_rule_spec *spec,
                                      const struct fi_trigger_rule_stage *stage,
                                      uint32_t sample_period_ticks)
{
    uint32_t stack[FI_TRIGGER_RULE_MAX_NODES];
    uint32_t depth;
    uint32_t index;
    uint32_t finish;
    uint32_t latency;
    const struct fi_trigger_rule_node *node;

    if (spec == NULL || stage == NULL || sample_period_ticks == 0u || stage->node_count == 0u ||
        stage->node_count > FI_TRIGGER_RULE_MAX_NODES ||
        stage->first_node > FI_TRIGGER_RULE_MAX_NODES - stage->node_count ||
        stage->first_node + stage->node_count > spec->node_count)
    {
        return UINT32_MAX;
    }
    finish = stage->first_node + stage->node_count;
    depth = 0u;
    for (index = stage->first_node; index < finish; ++index)
    {
        node = &spec->nodes[index];
        if (node->kind == FI_TRIGGER_RULE_NOT)
        {
            if (depth < 1u)
            {
                return UINT32_MAX;
            }
            continue;
        }
        if (node->kind == FI_TRIGGER_RULE_AND)
        {
            if (depth < 2u)
            {
                return UINT32_MAX;
            }
            if (stack[depth - 1u] > stack[depth - 2u])
            {
                stack[depth - 2u] = stack[depth - 1u];
            }
            --depth;
            continue;
        }
        if (node->kind == FI_TRIGGER_RULE_OR)
        {
            if (depth < 2u)
            {
                return UINT32_MAX;
            }
            if (stack[depth - 1u] < stack[depth - 2u])
            {
                stack[depth - 2u] = stack[depth - 1u];
            }
            --depth;
            continue;
        }
        latency = 0u;
        if (node->kind == FI_TRIGGER_RULE_PWM_HIGH_RUN || node->kind == FI_TRIGGER_RULE_SENSE_RUN ||
            node->kind == FI_TRIGGER_RULE_PWM_DUTY_RUN)
        {
            if (node->auxiliary_upper < sample_period_ticks ||
                node->auxiliary_lower - 1u > FI_TRIGGER_RULE_MAX_SPAN_TICKS / sample_period_ticks)
            {
                latency = UINT32_MAX;
            }
            else
            {
                latency = (node->auxiliary_lower - 1u) * sample_period_ticks;
            }
        }
        else if (stage->first_node == 0u && stage->minimum_delay_ticks == 0u &&
                 (node->kind == FI_TRIGGER_RULE_SENSE_RISE ||
                  node->kind == FI_TRIGGER_RULE_SENSE_FALL ||
                  node->kind == FI_TRIGGER_RULE_PWM_HIGH_RISE ||
                  node->kind == FI_TRIGGER_RULE_PWM_HIGH_FALL ||
                  node->kind == FI_TRIGGER_RULE_PWM_PERIOD_RISE ||
                  node->kind == FI_TRIGGER_RULE_PWM_PERIOD_FALL))
        {
            /* Arm clears edge history, so a first-stage edge cannot be
               known on the initial evaluator feed. */
            latency = sample_period_ticks;
        }
        if (depth >= FI_TRIGGER_RULE_MAX_NODES)
        {
            return UINT32_MAX;
        }
        stack[depth] = latency;
        ++depth;
    }
    return depth == 1u ? stack[0] : UINT32_MAX;
}

int fi_trigger_rules_valid_sampled(const struct fi_trigger_rule_spec *spec,
                                   uint32_t sample_period_ticks, uint32_t outer_timeout_ticks)
{
    uint32_t stage_index;
    uint32_t earliest;
    uint32_t remainder;
    uint32_t latency;
    uint32_t total_earliest;
    const struct fi_trigger_rule_stage *stage;

    if (fi_trigger_rules_valid(spec) == 0 || sample_period_ticks == 0u ||
        sample_period_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS || outer_timeout_ticks == 0u ||
        outer_timeout_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS)
    {
        return 0;
    }
    total_earliest = 0u;
    for (stage_index = 0u; stage_index < spec->stage_count; ++stage_index)
    {
        stage = &spec->stages[stage_index];
        earliest = stage->minimum_delay_ticks;
        if (stage_index != 0u && earliest == 0u)
        {
            earliest = sample_period_ticks;
        }
        remainder = earliest % sample_period_ticks;
        if (remainder != 0u)
        {
            earliest += sample_period_ticks - remainder;
        }
        latency = fi_rule_stage_latency(spec, stage, sample_period_ticks);
        if (latency == UINT32_MAX || earliest > FI_TRIGGER_RULE_MAX_SPAN_TICKS - latency)
        {
            return 0;
        }
        earliest += latency;
        if (earliest > stage->maximum_delay_ticks ||
            earliest >= outer_timeout_ticks - total_earliest)
        {
            return 0;
        }
        total_earliest += earliest;
    }
    return 1;
}

int fi_trigger_rules_arm(struct fi_trigger_rule_state *state,
                         const struct fi_trigger_rule_spec *spec, uint32_t now_ticks)
{
    uint32_t index;

    if (state == NULL || fi_trigger_rules_valid(spec) == 0)
    {
        return 0;
    }
    state->spec = *spec;
    state->arm_tick = now_ticks;
    state->stage_reference_tick = now_ticks;
    state->previous_tick = now_ticks;
    state->previous_sample_id = 0u;
    state->stage_index = 0u;
    state->samples_seen = 0u;
    state->have_previous = 0u;
    state->previous_sense_mv = 0u;
    state->previous_sense_tick = 0u;
    state->have_previous_sense = 0u;
    state->previous_pwm_high_ticks = 0u;
    state->previous_pwm_period_ticks = 0u;
    state->previous_pwm_tick = 0u;
    state->have_previous_pwm = 0u;
    for (index = 0u; index < FI_TRIGGER_RULE_MAX_NODES; ++index)
    {
        state->run_seen[index] = 0u;
        state->run_matched[index] = 0u;
        state->run_last_tick[index] = 0u;
    }
    state->result = FI_TRIGGER_RULE_WAIT;
    return 1;
}

static uint32_t fi_rule_not(uint32_t value)
{
    return value == FI_RULE_UNKNOWN ? FI_RULE_UNKNOWN : 1u - value;
}

static uint32_t fi_rule_and(uint32_t left, uint32_t right)
{
    if (left == FI_RULE_FALSE || right == FI_RULE_FALSE)
    {
        return FI_RULE_FALSE;
    }
    if (left == FI_RULE_UNKNOWN || right == FI_RULE_UNKNOWN)
    {
        return FI_RULE_UNKNOWN;
    }
    return FI_RULE_TRUE;
}

static uint32_t fi_rule_or(uint32_t left, uint32_t right)
{
    if (left == FI_RULE_TRUE || right == FI_RULE_TRUE)
    {
        return FI_RULE_TRUE;
    }
    if (left == FI_RULE_UNKNOWN || right == FI_RULE_UNKNOWN)
    {
        return FI_RULE_UNKNOWN;
    }
    return FI_RULE_FALSE;
}

static int fi_rule_sample_valid(const struct fi_trigger_rule_sample *sample)
{
    if ((sample->valid_mask & ~FI_TRIGGER_RULE_KNOWN_VALID_MASK) != 0u)
    {
        return 0;
    }
    if ((sample->valid_mask & FI_TRIGGER_RULE_PWM_VALID) != 0u &&
        (sample->pwm_period_ticks < 8u || sample->pwm_period_ticks > 2046u ||
         sample->pwm_high_ticks == 0u || sample->pwm_high_ticks >= sample->pwm_period_ticks ||
         sample->pwm_age_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS))
    {
        return 0;
    }
    if ((sample->valid_mask & FI_TRIGGER_RULE_SENSE_VALID) != 0u &&
        (sample->sense_mv > 7200u || sample->sense_age_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS))
    {
        return 0;
    }
    if ((sample->valid_mask & FI_TRIGGER_RULE_EVENTS_VALID) != 0u &&
        sample->event_age_ticks > FI_TRIGGER_RULE_MAX_SPAN_TICKS)
    {
        return 0;
    }
    return 1;
}

/* Both products use 64-bit arithmetic before multiplication. The PWM sample
   validator also bounds high and period to 2046 TIM2 counts. */
static uint32_t fi_rule_pwm_duty_in_range(const struct fi_trigger_rule_node *node,
                                          const struct fi_trigger_rule_sample *sample)
{
    uint64_t scaled_high;
    uint64_t scaled_lower;
    uint64_t scaled_upper;

    scaled_high = (uint64_t)sample->pwm_high_ticks * (uint64_t)10000u;
    scaled_lower = (uint64_t)sample->pwm_period_ticks * (uint64_t)node->lower;
    scaled_upper = (uint64_t)sample->pwm_period_ticks * (uint64_t)node->upper;
    return scaled_high >= scaled_lower && scaled_high <= scaled_upper;
}

static uint32_t fi_rule_run_value(struct fi_trigger_rule_state *state,
                                  const struct fi_trigger_rule_node *node,
                                  const struct fi_trigger_rule_sample *sample,
                                  const struct fi_rule_eval_context *context)
{
    uint32_t mask;
    uint32_t age;
    uint32_t value;
    uint32_t elapsed;
    uint32_t required;

    if (node->kind == FI_TRIGGER_RULE_PWM_HIGH_RUN || node->kind == FI_TRIGGER_RULE_PWM_DUTY_RUN)
    {
        mask = FI_TRIGGER_RULE_PWM_VALID;
        age = sample->pwm_age_ticks;
        value = sample->pwm_high_ticks;
    }
    else
    {
        mask = FI_TRIGGER_RULE_SENSE_VALID;
        age = sample->sense_age_ticks;
        value = sample->sense_mv;
    }
    if ((sample->valid_mask & mask) == 0u || age != 0u)
    {
        state->run_seen[context->node_index] = 0u;
        state->run_matched[context->node_index] = 0u;
        return FI_RULE_UNKNOWN;
    }
    required = node->auxiliary_lower;
    if (state->run_seen[context->node_index] != 0u)
    {
        elapsed = sample->now_ticks - state->run_last_tick[context->node_index];
        if (context->id_step != 1u || elapsed == 0u || elapsed > node->auxiliary_upper)
        {
            state->run_seen[context->node_index] = 0u;
            state->run_matched[context->node_index] = 0u;
        }
    }
    if (state->run_seen[context->node_index] < required)
    {
        ++state->run_seen[context->node_index];
    }
    if ((node->kind == FI_TRIGGER_RULE_PWM_DUTY_RUN &&
         fi_rule_pwm_duty_in_range(node, sample) != 0u) ||
        (node->kind != FI_TRIGGER_RULE_PWM_DUTY_RUN && value >= node->lower &&
         value <= node->upper))
    {
        if (state->run_matched[context->node_index] < required)
        {
            ++state->run_matched[context->node_index];
        }
    }
    else
    {
        state->run_matched[context->node_index] = 0u;
    }
    state->run_last_tick[context->node_index] = sample->now_ticks;
    if (state->run_seen[context->node_index] < required)
    {
        return FI_RULE_UNKNOWN;
    }
    return state->run_matched[context->node_index] == required ? FI_RULE_TRUE : FI_RULE_FALSE;
}

static uint32_t fi_rule_leaf_value(struct fi_trigger_rule_state *state,
                                   const struct fi_trigger_rule_node *node,
                                   const struct fi_trigger_rule_sample *sample,
                                   const struct fi_rule_eval_context *context)
{
    uint32_t delta;
    uint32_t elapsed;

    switch (node->kind)
    {
        case FI_TRIGGER_RULE_PWM_RANGE:
            if ((sample->valid_mask & FI_TRIGGER_RULE_PWM_VALID) == 0u ||
                sample->pwm_age_ticks > node->max_age_ticks)
            {
                return FI_RULE_UNKNOWN;
            }
            return sample->pwm_high_ticks >= node->lower && sample->pwm_high_ticks <= node->upper &&
                           (node->auxiliary_lower == 0u ||
                            (sample->pwm_period_ticks >= node->auxiliary_lower &&
                             sample->pwm_period_ticks <= node->auxiliary_upper))
                       ? FI_RULE_TRUE
                       : FI_RULE_FALSE;
        case FI_TRIGGER_RULE_PWM_DUTY_RANGE:
            if ((sample->valid_mask & FI_TRIGGER_RULE_PWM_VALID) == 0u ||
                sample->pwm_age_ticks > node->max_age_ticks)
            {
                return FI_RULE_UNKNOWN;
            }
            return fi_rule_pwm_duty_in_range(node, sample) != 0u ? FI_RULE_TRUE : FI_RULE_FALSE;
        case FI_TRIGGER_RULE_SENSE_RANGE:
            if ((sample->valid_mask & FI_TRIGGER_RULE_SENSE_VALID) == 0u ||
                sample->sense_age_ticks > node->max_age_ticks)
            {
                return FI_RULE_UNKNOWN;
            }
            return sample->sense_mv >= node->lower && sample->sense_mv <= node->upper
                       ? FI_RULE_TRUE
                       : FI_RULE_FALSE;
        case FI_TRIGGER_RULE_EVENT_MASK:
            if ((sample->valid_mask & FI_TRIGGER_RULE_EVENTS_VALID) == 0u ||
                sample->event_age_ticks > node->max_age_ticks)
            {
                return FI_RULE_UNKNOWN;
            }
            return (sample->event_bits & node->lower) == node->upper ? FI_RULE_TRUE : FI_RULE_FALSE;
        case FI_TRIGGER_RULE_ELAPSED_RANGE:
            return context->arm_elapsed >= node->lower && context->arm_elapsed <= node->upper
                       ? FI_RULE_TRUE
                       : FI_RULE_FALSE;
        case FI_TRIGGER_RULE_SENSE_RISE:
        case FI_TRIGGER_RULE_SENSE_FALL:
            if ((sample->valid_mask & FI_TRIGGER_RULE_SENSE_VALID) == 0u ||
                sample->sense_age_ticks != 0u || state->have_previous_sense == 0u)
            {
                return FI_RULE_UNKNOWN;
            }
            elapsed = sample->now_ticks - state->previous_sense_tick;
            if (elapsed == 0u || elapsed > FI_TRIGGER_RULE_MAX_SPAN_TICKS)
            {
                return FI_RULE_UNKNOWN;
            }
            if (elapsed > node->auxiliary_upper)
            {
                return FI_RULE_UNKNOWN;
            }
            if (elapsed < node->auxiliary_lower)
            {
                return FI_RULE_FALSE;
            }
            if (node->kind == FI_TRIGGER_RULE_SENSE_RISE)
            {
                if (sample->sense_mv <= state->previous_sense_mv)
                {
                    return FI_RULE_FALSE;
                }
                delta = sample->sense_mv - state->previous_sense_mv;
            }
            else
            {
                if (sample->sense_mv >= state->previous_sense_mv)
                {
                    return FI_RULE_FALSE;
                }
                delta = state->previous_sense_mv - sample->sense_mv;
            }
            return delta >= node->lower && delta <= node->upper ? FI_RULE_TRUE : FI_RULE_FALSE;
        case FI_TRIGGER_RULE_PWM_HIGH_RUN:
        case FI_TRIGGER_RULE_SENSE_RUN:
        case FI_TRIGGER_RULE_PWM_DUTY_RUN:
            return fi_rule_run_value(state, node, sample, context);
        case FI_TRIGGER_RULE_PWM_HIGH_RISE:
        case FI_TRIGGER_RULE_PWM_HIGH_FALL:
        case FI_TRIGGER_RULE_PWM_PERIOD_RISE:
        case FI_TRIGGER_RULE_PWM_PERIOD_FALL:
            if ((sample->valid_mask & FI_TRIGGER_RULE_PWM_VALID) == 0u ||
                sample->pwm_age_ticks != 0u || state->have_previous_pwm == 0u)
            {
                return FI_RULE_UNKNOWN;
            }
            elapsed = sample->now_ticks - state->previous_pwm_tick;
            if (elapsed == 0u || elapsed > node->auxiliary_upper ||
                elapsed > FI_TRIGGER_RULE_MAX_SPAN_TICKS)
            {
                return FI_RULE_UNKNOWN;
            }
            if (elapsed < node->auxiliary_lower)
            {
                return FI_RULE_FALSE;
            }
            if (node->kind == FI_TRIGGER_RULE_PWM_HIGH_RISE)
            {
                if (sample->pwm_high_ticks <= state->previous_pwm_high_ticks)
                {
                    return FI_RULE_FALSE;
                }
                delta = sample->pwm_high_ticks - state->previous_pwm_high_ticks;
            }
            else if (node->kind == FI_TRIGGER_RULE_PWM_HIGH_FALL)
            {
                if (sample->pwm_high_ticks >= state->previous_pwm_high_ticks)
                {
                    return FI_RULE_FALSE;
                }
                delta = state->previous_pwm_high_ticks - sample->pwm_high_ticks;
            }
            else if (node->kind == FI_TRIGGER_RULE_PWM_PERIOD_RISE)
            {
                if (sample->pwm_period_ticks <= state->previous_pwm_period_ticks)
                {
                    return FI_RULE_FALSE;
                }
                delta = sample->pwm_period_ticks - state->previous_pwm_period_ticks;
            }
            else
            {
                if (sample->pwm_period_ticks >= state->previous_pwm_period_ticks)
                {
                    return FI_RULE_FALSE;
                }
                delta = state->previous_pwm_period_ticks - sample->pwm_period_ticks;
            }
            return delta >= node->lower && delta <= node->upper ? FI_RULE_TRUE : FI_RULE_FALSE;
        default:
            return FI_RULE_UNKNOWN;
    }
}

static int fi_rule_evaluate(struct fi_trigger_rule_state *state,
                            const struct fi_trigger_rule_sample *sample, uint32_t id_step,
                            uint32_t *result)
{
    uint32_t stack[FI_TRIGGER_RULE_MAX_NODES];
    struct fi_rule_eval_context context;
    uint32_t depth;
    uint32_t index;
    uint32_t finish;
    const struct fi_trigger_rule_stage *stage;
    const struct fi_trigger_rule_node *node;

    stage = &state->spec.stages[state->stage_index];
    if (stage->node_count == 0u || stage->node_count > FI_TRIGGER_RULE_MAX_NODES ||
        stage->first_node > FI_TRIGGER_RULE_MAX_NODES - stage->node_count)
    {
        return 0;
    }
    finish = stage->first_node + stage->node_count;
    context.arm_elapsed = sample->now_ticks - state->arm_tick;
    context.id_step = id_step;
    depth = 0u;
    for (index = stage->first_node; index < finish; ++index)
    {
        node = &state->spec.nodes[index];
        if (node->kind == FI_TRIGGER_RULE_NOT)
        {
            if (depth < 1u)
            {
                return 0;
            }
            stack[depth - 1u] = fi_rule_not(stack[depth - 1u]);
        }
        else if (node->kind == FI_TRIGGER_RULE_AND)
        {
            if (depth < 2u)
            {
                return 0;
            }
            stack[depth - 2u] = fi_rule_and(stack[depth - 2u], stack[depth - 1u]);
            --depth;
        }
        else if (node->kind == FI_TRIGGER_RULE_OR)
        {
            if (depth < 2u)
            {
                return 0;
            }
            stack[depth - 2u] = fi_rule_or(stack[depth - 2u], stack[depth - 1u]);
            --depth;
        }
        else if (((node->kind >= FI_TRIGGER_RULE_PWM_RANGE &&
                   node->kind <= FI_TRIGGER_RULE_ELAPSED_RANGE) ||
                  node->kind == FI_TRIGGER_RULE_SENSE_RISE ||
                  node->kind == FI_TRIGGER_RULE_SENSE_FALL ||
                  (node->kind >= FI_TRIGGER_RULE_PWM_HIGH_RUN &&
                   node->kind <= FI_TRIGGER_RULE_PWM_DUTY_RUN)) &&
                 depth < FI_TRIGGER_RULE_MAX_NODES)
        {
            context.node_index = index;
            stack[depth] = fi_rule_leaf_value(state, node, sample, &context);
            ++depth;
        }
        else
        {
            return 0;
        }
    }
    if (depth != 1u)
    {
        return 0;
    }
    *result = stack[0];
    return 1;
}

static void fi_rule_update_sense_history(struct fi_trigger_rule_state *state,
                                         const struct fi_trigger_rule_sample *sample)
{
    if ((sample->valid_mask & FI_TRIGGER_RULE_SENSE_VALID) == 0u)
    {
        return;
    }
    if (sample->sense_age_ticks != 0u)
    {
        state->have_previous_sense = 0u;
        return;
    }
    state->previous_sense_mv = sample->sense_mv;
    state->previous_sense_tick = sample->now_ticks;
    state->have_previous_sense = 1u;
}

static void fi_rule_update_pwm_history(struct fi_trigger_rule_state *state,
                                       const struct fi_trigger_rule_sample *sample)
{
    if ((sample->valid_mask & FI_TRIGGER_RULE_PWM_VALID) == 0u)
    {
        return;
    }
    if (sample->pwm_age_ticks != 0u)
    {
        state->have_previous_pwm = 0u;
        return;
    }
    state->previous_pwm_high_ticks = sample->pwm_high_ticks;
    state->previous_pwm_period_ticks = sample->pwm_period_ticks;
    state->previous_pwm_tick = sample->now_ticks;
    state->have_previous_pwm = 1u;
}

static void fi_rule_update_histories(struct fi_trigger_rule_state *state,
                                     const struct fi_trigger_rule_sample *sample)
{
    fi_rule_update_sense_history(state, sample);
    fi_rule_update_pwm_history(state, sample);
}

enum fi_trigger_rule_result fi_trigger_rules_feed(struct fi_trigger_rule_state *state,
                                                  const struct fi_trigger_rule_sample *sample)
{
    uint32_t since_last;
    uint32_t id_step;
    uint32_t since_arm;
    uint32_t since_stage;
    uint32_t evaluation;
    const struct fi_trigger_rule_stage *stage;

    if (state == NULL || sample == NULL)
    {
        return FI_TRIGGER_RULE_FAULT;
    }
    if (state->result != FI_TRIGGER_RULE_WAIT)
    {
        return state->result;
    }
    if (state->stage_index >= state->spec.stage_count ||
        state->spec.stage_count > FI_TRIGGER_RULE_MAX_STAGES || fi_rule_sample_valid(sample) == 0 ||
        state->samples_seen == UINT32_MAX)
    {
        state->result = FI_TRIGGER_RULE_FAULT;
        return state->result;
    }
    since_arm = sample->now_ticks - state->arm_tick;
    since_last = sample->now_ticks - state->previous_tick;
    id_step = sample->sample_id - state->previous_sample_id;
    if (since_arm > FI_TRIGGER_RULE_MAX_SPAN_TICKS || since_last > FI_TRIGGER_RULE_MAX_SPAN_TICKS ||
        (state->have_previous != 0u && (id_step == 0u || id_step > FI_TRIGGER_RULE_MAX_SPAN_TICKS)))
    {
        state->result = FI_TRIGGER_RULE_FAULT;
        return state->result;
    }
    state->previous_tick = sample->now_ticks;
    state->previous_sample_id = sample->sample_id;
    state->have_previous = 1u;
    ++state->samples_seen;

    stage = &state->spec.stages[state->stage_index];
    since_stage = sample->now_ticks - state->stage_reference_tick;
    if (since_stage > stage->maximum_delay_ticks)
    {
        state->result = FI_TRIGGER_RULE_EXPIRED;
        return state->result;
    }
    if (since_stage < stage->minimum_delay_ticks)
    {
        fi_rule_update_histories(state, sample);
        return FI_TRIGGER_RULE_WAIT;
    }
    if (fi_rule_evaluate(state, sample, id_step, &evaluation) == 0)
    {
        state->result = FI_TRIGGER_RULE_FAULT;
        return state->result;
    }
    fi_rule_update_histories(state, sample);
    if (evaluation == FI_RULE_TRUE)
    {
        ++state->stage_index;
        state->stage_reference_tick = sample->now_ticks;
        if (state->stage_index == state->spec.stage_count)
        {
            state->result = FI_TRIGGER_RULE_MATCH;
        }
    }
    return state->result;
}
