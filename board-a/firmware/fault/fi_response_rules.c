#include "fi_response_rules.h"

#include <stddef.h>
#include <stdint.h>

#define FI_RESPONSE_FALSE 0u
#define FI_RESPONSE_TRUE 1u
#define FI_RESPONSE_UNKNOWN 2u
#define FI_RESPONSE_HALF_RANGE 0x80000000u
#define FI_RESPONSE_PROOF_TRUE 1u
#define FI_RESPONSE_PROOF_FALSE 2u

struct fi_response_timing
{
    uint32_t elapsed;
    uint32_t time_gap;
    uint32_t id_gap;
};

int fi_response_rules_node_valid(const struct fi_response_node *node, uint32_t timeout_ms)
{
    if ((node == NULL) || (timeout_ms == 0u) || (timeout_ms > FI_RESPONSE_MAX_WINDOW_MS))
    {
        return 0;
    }
    if (node->kind == (uint32_t)FI_RESPONSE_SENSE_RANGE)
    {
        return (node->lower >= 0) && (node->lower <= node->upper) && (node->upper <= 7200) &&
               (node->run_length == 0u) && (node->maximum_gap_ms == 0u);
    }
    if (node->kind == (uint32_t)FI_RESPONSE_SENSE_DELTA)
    {
        return (node->lower >= -7200) && (node->lower <= node->upper) && (node->upper <= 7200) &&
               (node->run_length == 0u) && (node->maximum_gap_ms == 0u);
    }
    if (node->kind == (uint32_t)FI_RESPONSE_PA10_LEVEL)
    {
        return (node->lower == 0 || node->lower == 1) && (node->upper == 0) &&
               (node->run_length == 0u) && (node->maximum_gap_ms == 0u);
    }
    if (node->kind == (uint32_t)FI_RESPONSE_ELAPSED_RANGE)
    {
        return (node->lower >= 0) && (node->lower <= node->upper) &&
               ((uint32_t)node->upper < timeout_ms) && (node->run_length == 0u) &&
               (node->maximum_gap_ms == 0u);
    }
    if (node->kind == (uint32_t)FI_RESPONSE_SENSE_RUN)
    {
        return (node->lower >= 0) && (node->lower <= node->upper) && (node->upper <= 7200) &&
               (node->run_length >= 2u) && (node->run_length <= FI_RESPONSE_MAX_WINDOW_MS) &&
               (node->maximum_gap_ms >= 1u) && (node->maximum_gap_ms <= FI_RESPONSE_MAX_WINDOW_MS);
    }
    return (node->kind == (uint32_t)FI_RESPONSE_AND || node->kind == (uint32_t)FI_RESPONSE_OR ||
            node->kind == (uint32_t)FI_RESPONSE_NOT) &&
           (node->lower == 0) && (node->upper == 0) && (node->run_length == 0u) &&
           (node->maximum_gap_ms == 0u);
}

int fi_response_rules_valid(const struct fi_response_spec *spec)
{
    uint32_t index;
    uint32_t depth;
    const struct fi_response_node *node;

    if ((spec == NULL) || (spec->node_count == 0u) || (spec->node_count > FI_RESPONSE_MAX_NODES) ||
        (spec->timeout_ms == 0u) || (spec->timeout_ms > FI_RESPONSE_MAX_WINDOW_MS) ||
        (spec->window_start_ms > spec->window_end_ms) || (spec->window_end_ms >= spec->timeout_ms))
    {
        return 0;
    }
    depth = 0u;
    for (index = 0u; index < FI_RESPONSE_MAX_NODES; ++index)
    {
        node = &spec->nodes[index];
        if (index >= spec->node_count)
        {
            if ((node->kind != 0u) || (node->lower != 0) || (node->upper != 0) ||
                (node->run_length != 0u) || (node->maximum_gap_ms != 0u))
            {
                return 0;
            }
            continue;
        }
        if (fi_response_rules_node_valid(node, spec->timeout_ms) == 0)
        {
            return 0;
        }
        if ((node->kind == (uint32_t)FI_RESPONSE_AND) || (node->kind == (uint32_t)FI_RESPONSE_OR))
        {
            if (depth < 2u)
            {
                return 0;
            }
            depth -= 1u;
        }
        else if (node->kind == (uint32_t)FI_RESPONSE_NOT)
        {
            if (depth < 1u)
            {
                return 0;
            }
        }
        else
        {
            depth += 1u;
        }
    }
    return depth == 1u;
}

/* A set bit means every path yielding that Boolean value used fresh SENSE.
   For AND, TRUE needs both operands while FALSE can use either; for OR the
   converse holds. UNKNOWN is never a successful campaign result. */
int fi_response_rules_external_sense_guarded(const struct fi_response_spec *spec)
{
    uint32_t proof[FI_RESPONSE_MAX_NODES];
    uint32_t depth = 0u;
    uint32_t index;
    uint32_t left;
    uint32_t right;
    uint32_t kind;

    if (spec == NULL || spec->node_count > FI_RESPONSE_MAX_NODES ||
        fi_response_rules_valid(spec) == 0)
    {
        return 0;
    }
    for (index = 0u; index < spec->node_count; ++index)
    {
        kind = spec->nodes[index].kind;
        if (kind == (uint32_t)FI_RESPONSE_SENSE_RANGE ||
            kind == (uint32_t)FI_RESPONSE_SENSE_DELTA || kind == (uint32_t)FI_RESPONSE_SENSE_RUN)
        {
            if (depth >= FI_RESPONSE_MAX_NODES)
            {
                return 0;
            }
            proof[depth++] = FI_RESPONSE_PROOF_TRUE | FI_RESPONSE_PROOF_FALSE;
        }
        else if (kind == (uint32_t)FI_RESPONSE_ELAPSED_RANGE)
        {
            if (depth >= FI_RESPONSE_MAX_NODES)
            {
                return 0;
            }
            proof[depth++] = 0u;
        }
        else if (kind == (uint32_t)FI_RESPONSE_NOT)
        {
            if (depth < 1u)
            {
                return 0;
            }
            left = proof[depth - 1u];
            proof[depth - 1u] =
                ((left & FI_RESPONSE_PROOF_TRUE) != 0u ? FI_RESPONSE_PROOF_FALSE : 0u) |
                ((left & FI_RESPONSE_PROOF_FALSE) != 0u ? FI_RESPONSE_PROOF_TRUE : 0u);
        }
        else if (kind == (uint32_t)FI_RESPONSE_AND || kind == (uint32_t)FI_RESPONSE_OR)
        {
            if (depth < 2u)
            {
                return 0;
            }
            left = proof[depth - 2u];
            right = proof[depth - 1u];
            depth--;
            if (kind == (uint32_t)FI_RESPONSE_AND)
            {
                proof[depth - 1u] =
                    (((left | right) & FI_RESPONSE_PROOF_TRUE) != 0u ? FI_RESPONSE_PROOF_TRUE
                                                                     : 0u) |
                    (((left & right) & FI_RESPONSE_PROOF_FALSE) != 0u ? FI_RESPONSE_PROOF_FALSE
                                                                      : 0u);
            }
            else
            {
                proof[depth - 1u] =
                    (((left & right) & FI_RESPONSE_PROOF_TRUE) != 0u ? FI_RESPONSE_PROOF_TRUE
                                                                     : 0u) |
                    (((left | right) & FI_RESPONSE_PROOF_FALSE) != 0u ? FI_RESPONSE_PROOF_FALSE
                                                                      : 0u);
            }
        }
        else
        {
            /* PA10 is a safety interlock, never an external target reply. */
            return 0;
        }
    }
    return depth == 1u && (proof[0] & FI_RESPONSE_PROOF_TRUE) != 0u;
}

int fi_response_rules_valid_sampled(const struct fi_response_spec *spec, uint32_t sample_period_ms)
{
    uint32_t index;
    uint32_t available_ms;
    const struct fi_response_node *node;

    if ((fi_response_rules_valid(spec) == 0) || (sample_period_ms == 0u) ||
        (sample_period_ms > FI_RESPONSE_MAX_WINDOW_MS))
    {
        return 0;
    }
    available_ms = spec->window_end_ms - spec->window_start_ms;
    for (index = 0u; index < spec->node_count; ++index)
    {
        node = &spec->nodes[index];
        if ((node->kind == (uint32_t)FI_RESPONSE_SENSE_RUN) &&
            (((uint64_t)(node->run_length - 1u) * sample_period_ms) > available_ms ||
             node->maximum_gap_ms < sample_period_ms))
        {
            return 0;
        }
        if ((node->kind == (uint32_t)FI_RESPONSE_ELAPSED_RANGE) &&
            ((uint32_t)node->upper < spec->window_start_ms ||
             (uint32_t)node->lower > spec->window_end_ms))
        {
            return 0;
        }
    }
    return 1;
}

int fi_response_rules_arm(struct fi_response_state *state, const struct fi_response_spec *spec,
                          const struct fi_response_baseline *baseline, uint32_t now_ms)
{
    uint32_t index;

    if ((state == NULL) || (baseline == NULL) || (fi_response_rules_valid(spec) == 0) ||
        (baseline->valid > 1u) || (baseline->sense_mv > 7200u) ||
        ((baseline->valid == 0u) && (baseline->sense_mv != 0u)))
    {
        return 0;
    }
    state->spec = *spec;
    state->start_ms = now_ms;
    state->previous_ms = 0u;
    state->previous_sample_id = 0u;
    state->samples_seen = 0u;
    state->baseline_sense_mv = baseline->sense_mv;
    state->baseline_valid = baseline->valid;
    state->have_previous = 0u;
    for (index = 0u; index < FI_RESPONSE_MAX_NODES; ++index)
    {
        state->run_seen[index] = 0u;
    }
    state->result = FI_RESPONSE_WAIT;
    return 1;
}

static uint32_t fi_response_not(uint32_t value)
{
    if (value == FI_RESPONSE_UNKNOWN)
    {
        return FI_RESPONSE_UNKNOWN;
    }
    return value == FI_RESPONSE_TRUE ? FI_RESPONSE_FALSE : FI_RESPONSE_TRUE;
}

static uint32_t fi_response_and(uint32_t left, uint32_t right)
{
    if ((left == FI_RESPONSE_FALSE) || (right == FI_RESPONSE_FALSE))
    {
        return FI_RESPONSE_FALSE;
    }
    if ((left == FI_RESPONSE_UNKNOWN) || (right == FI_RESPONSE_UNKNOWN))
    {
        return FI_RESPONSE_UNKNOWN;
    }
    return FI_RESPONSE_TRUE;
}

static uint32_t fi_response_or(uint32_t left, uint32_t right)
{
    if ((left == FI_RESPONSE_TRUE) || (right == FI_RESPONSE_TRUE))
    {
        return FI_RESPONSE_TRUE;
    }
    if ((left == FI_RESPONSE_UNKNOWN) || (right == FI_RESPONSE_UNKNOWN))
    {
        return FI_RESPONSE_UNKNOWN;
    }
    return FI_RESPONSE_FALSE;
}

static uint32_t fi_response_run(struct fi_response_state *state, uint32_t index,
                                const struct fi_response_sample *sample, uint32_t time_gap,
                                uint32_t id_gap)
{
    const struct fi_response_node *node;
    uint32_t previous_seen;

    node = &state->spec.nodes[index];
    previous_seen = state->run_seen[index];
    if ((sample->valid_mask & FI_RESPONSE_SENSE_VALID) == 0u)
    {
        state->run_seen[index] = 0u;
        return FI_RESPONSE_UNKNOWN;
    }
    if (((int32_t)sample->sense_mv < node->lower) || ((int32_t)sample->sense_mv > node->upper))
    {
        state->run_seen[index] = 0u;
        return FI_RESPONSE_FALSE;
    }
    if ((previous_seen != 0u) && (id_gap == 1u) && (time_gap <= node->maximum_gap_ms))
    {
        if (previous_seen < node->run_length)
        {
            previous_seen += 1u;
        }
    }
    else
    {
        previous_seen = 1u;
    }
    state->run_seen[index] = previous_seen;
    return previous_seen >= node->run_length ? FI_RESPONSE_TRUE : FI_RESPONSE_UNKNOWN;
}

static uint32_t fi_response_leaf(struct fi_response_state *state, uint32_t index,
                                 const struct fi_response_sample *sample,
                                 const struct fi_response_timing *timing, int *valid)
{
    const struct fi_response_node *node;
    int32_t delta;

    node = &state->spec.nodes[index];
    if (node->kind == (uint32_t)FI_RESPONSE_SENSE_RANGE)
    {
        if ((sample->valid_mask & FI_RESPONSE_SENSE_VALID) == 0u)
        {
            return FI_RESPONSE_UNKNOWN;
        }
        return ((int32_t)sample->sense_mv >= node->lower) &&
                       ((int32_t)sample->sense_mv <= node->upper)
                   ? FI_RESPONSE_TRUE
                   : FI_RESPONSE_FALSE;
    }
    if (node->kind == (uint32_t)FI_RESPONSE_SENSE_DELTA)
    {
        if (((sample->valid_mask & FI_RESPONSE_SENSE_VALID) == 0u) || (state->baseline_valid == 0u))
        {
            return FI_RESPONSE_UNKNOWN;
        }
        delta = (int32_t)sample->sense_mv - (int32_t)state->baseline_sense_mv;
        return (delta >= node->lower) && (delta <= node->upper) ? FI_RESPONSE_TRUE
                                                                : FI_RESPONSE_FALSE;
    }
    if (node->kind == (uint32_t)FI_RESPONSE_PA10_LEVEL)
    {
        if ((sample->valid_mask & FI_RESPONSE_PA10_VALID) == 0u)
        {
            return FI_RESPONSE_UNKNOWN;
        }
        return (int32_t)sample->pa10_high == node->lower ? FI_RESPONSE_TRUE : FI_RESPONSE_FALSE;
    }
    if (node->kind == (uint32_t)FI_RESPONSE_ELAPSED_RANGE)
    {
        return ((int32_t)timing->elapsed >= node->lower) &&
                       ((int32_t)timing->elapsed <= node->upper)
                   ? FI_RESPONSE_TRUE
                   : FI_RESPONSE_FALSE;
    }
    if (node->kind == (uint32_t)FI_RESPONSE_SENSE_RUN)
    {
        return fi_response_run(state, index, sample, timing->time_gap, timing->id_gap);
    }
    *valid = 0;
    return FI_RESPONSE_UNKNOWN;
}

static int fi_response_sample_valid(const struct fi_response_sample *sample)
{
    if ((sample == NULL) || ((sample->valid_mask & ~FI_RESPONSE_KNOWN_VALID_MASK) != 0u) ||
        (((sample->valid_mask & FI_RESPONSE_SENSE_VALID) != 0u) && (sample->sense_mv > 7200u)) ||
        (((sample->valid_mask & FI_RESPONSE_SENSE_VALID) == 0u) && (sample->sense_mv != 0u)) ||
        (((sample->valid_mask & FI_RESPONSE_PA10_VALID) != 0u) && (sample->pa10_high > 1u)) ||
        (((sample->valid_mask & FI_RESPONSE_PA10_VALID) == 0u) && (sample->pa10_high != 0u)))
    {
        return 0;
    }
    return 1;
}

enum fi_response_result fi_response_rules_feed(struct fi_response_state *state,
                                               const struct fi_response_sample *sample)
{
    uint32_t stack[FI_RESPONSE_MAX_NODES];
    struct fi_response_timing timing;
    uint32_t index;
    uint32_t depth;
    uint32_t left;
    uint32_t right;
    int valid;
    const struct fi_response_node *node;

    if (state == NULL)
    {
        return FI_RESPONSE_FAULT;
    }
    if (state->result != FI_RESPONSE_WAIT)
    {
        return state->result;
    }
    if ((fi_response_sample_valid(sample) == 0) || (fi_response_rules_valid(&state->spec) == 0))
    {
        state->result = FI_RESPONSE_FAULT;
        return state->result;
    }
    timing.elapsed = (uint32_t)(sample->now_ms - state->start_ms);
    if (timing.elapsed >= FI_RESPONSE_HALF_RANGE)
    {
        state->result = FI_RESPONSE_FAULT;
        return state->result;
    }
    timing.time_gap = 0u;
    timing.id_gap = 0u;
    if (state->have_previous != 0u)
    {
        timing.time_gap = (uint32_t)(sample->now_ms - state->previous_ms);
        timing.id_gap = (uint32_t)(sample->sample_id - state->previous_sample_id);
        if ((timing.time_gap == 0u) || (timing.time_gap >= FI_RESPONSE_HALF_RANGE) ||
            (timing.id_gap == 0u) || (timing.id_gap >= FI_RESPONSE_HALF_RANGE))
        {
            state->result = FI_RESPONSE_FAULT;
            return state->result;
        }
    }
    state->previous_ms = sample->now_ms;
    state->previous_sample_id = sample->sample_id;
    state->have_previous = 1u;
    state->samples_seen += 1u;
    if ((timing.elapsed >= state->spec.timeout_ms) || (timing.elapsed > state->spec.window_end_ms))
    {
        state->result = FI_RESPONSE_EXPIRED;
        return state->result;
    }
    if (timing.elapsed < state->spec.window_start_ms)
    {
        return FI_RESPONSE_WAIT;
    }
    depth = 0u;
    valid = 1;
    for (index = 0u; index < state->spec.node_count; ++index)
    {
        node = &state->spec.nodes[index];
        if ((node->kind == (uint32_t)FI_RESPONSE_AND) || (node->kind == (uint32_t)FI_RESPONSE_OR))
        {
            if (depth < 2u)
            {
                state->result = FI_RESPONSE_FAULT;
                return state->result;
            }
            right = stack[depth - 1u];
            left = stack[depth - 2u];
            depth -= 1u;
            stack[depth - 1u] = node->kind == (uint32_t)FI_RESPONSE_AND
                                    ? fi_response_and(left, right)
                                    : fi_response_or(left, right);
        }
        else if (node->kind == (uint32_t)FI_RESPONSE_NOT)
        {
            if (depth == 0u)
            {
                state->result = FI_RESPONSE_FAULT;
                return state->result;
            }
            stack[depth - 1u] = fi_response_not(stack[depth - 1u]);
        }
        else
        {
            if (depth >= FI_RESPONSE_MAX_NODES)
            {
                state->result = FI_RESPONSE_FAULT;
                return state->result;
            }
            stack[depth] = fi_response_leaf(state, index, sample, &timing, &valid);
            if (valid == 0)
            {
                state->result = FI_RESPONSE_FAULT;
                return state->result;
            }
            depth += 1u;
        }
    }
    if (depth != 1u)
    {
        state->result = FI_RESPONSE_FAULT;
        return state->result;
    }
    if (stack[0] == FI_RESPONSE_TRUE)
    {
        state->result = FI_RESPONSE_MATCH;
    }
    return state->result;
}
