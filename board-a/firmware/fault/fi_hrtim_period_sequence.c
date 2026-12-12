/* Method credit: kate-land/ga100vfi, commit b71e3990cc652a07cdbb5c6d1192e3e8116692d2.
 * This Board A C89 period/compare core is rewritten for STM32G474 HRTIM.
 * MIT permission notice: ../../../third_party/attribution/kate-land-ga100vfi.LICENSE.
 */
#include "fi_hrtim_period_sequence.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS == 32u, "step bound changed");
_Static_assert(FI_HRTIM_PERIOD_SEQUENCE_MARGIN == 96u, "edge margin changed");
#endif

#define FI_HRTIM_PERIOD_RESOLUTION_MHZ 5440u

int fi_hrtim_period_compare(const struct fi_hrtim_period_plan *plan, uint32_t duty_code,
                            uint32_t *compare)
{
    uint32_t low;
    uint32_t high;
    uint32_t value;

    if ((plan == NULL) || (compare == NULL) || (duty_code > FI_HRTIM_PERIOD_SEQUENCE_CODE_MAX) ||
        (plan->carrier_period < FI_HRTIM_PERIOD_SEQUENCE_MIN_PER) ||
        (plan->carrier_period > FI_HRTIM_PERIOD_SEQUENCE_MAX_PER))
    {
        return 0;
    }
    low = plan->compare_limit_low > FI_HRTIM_PERIOD_SEQUENCE_MARGIN
              ? plan->compare_limit_low
              : FI_HRTIM_PERIOD_SEQUENCE_MARGIN;
    high = plan->compare_limit_high < plan->carrier_period - FI_HRTIM_PERIOD_SEQUENCE_MARGIN
               ? plan->compare_limit_high
               : plan->carrier_period - FI_HRTIM_PERIOD_SEQUENCE_MARGIN;
    if (low > high)
    {
        return 0;
    }
    /* 4095 * 65503 + 2047 < UINT32_MAX. Match control/duty.c exactly. */
    value = (duty_code * plan->carrier_period + (FI_HRTIM_PERIOD_SEQUENCE_CODE_MAX / 2u)) /
            FI_HRTIM_PERIOD_SEQUENCE_CODE_MAX;
    if ((value < low) || (value > high))
    {
        return 0;
    }
    *compare = value;
    return 1;
}

int fi_hrtim_period_sequence_prepare(struct fi_hrtim_period_sequence *sequence,
                                     const struct fi_hrtim_period_plan *plan)
{
    uint32_t index;
    uint32_t previous_end;
    uint32_t previous_code;
    uint32_t compares[FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS];
    uint32_t post_compare;
    uint32_t unused_compare;
    uint64_t lease_counts;
    uint64_t maximum_counts;

    if ((sequence == NULL) || (plan == NULL) || (sequence->state == FI_HRTIM_PERIOD_ACTIVE))
    {
        return 0;
    }
    sequence->state = FI_HRTIM_PERIOD_EMPTY;
    if ((plan->carrier_period < FI_HRTIM_PERIOD_SEQUENCE_MIN_PER) ||
        (plan->carrier_period > FI_HRTIM_PERIOD_SEQUENCE_MAX_PER) || (plan->step_count == 0u) ||
        (plan->step_count > FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS) || (plan->minimum_code == 0u) ||
        (plan->maximum_code >= FI_HRTIM_PERIOD_SEQUENCE_CODE_MAX) ||
        (plan->minimum_code > plan->maximum_code) || (plan->background_code < plan->minimum_code) ||
        (plan->background_code > plan->maximum_code) || (plan->post_code < plan->minimum_code) ||
        (plan->post_code > plan->maximum_code) || (plan->lease_periods == 0u) ||
        (fi_hrtim_period_compare(plan, plan->background_code, &unused_compare) == 0) ||
        (fi_hrtim_period_compare(plan, plan->post_code, &post_compare) == 0))
    {
        return 0;
    }
    lease_counts = ((uint64_t)plan->lease_periods) * plan->carrier_period;
    maximum_counts =
        ((uint64_t)FI_HRTIM_PERIOD_SEQUENCE_MAX_LEASE_MS) * FI_HRTIM_PERIOD_RESOLUTION_MHZ * 1000u;
    if (lease_counts > maximum_counts)
    {
        return 0;
    }
    previous_end = 0u;
    previous_code = FI_HRTIM_PERIOD_SEQUENCE_CODE_MAX + 1u;
    for (index = 0u; index < plan->step_count; ++index)
    {
        const struct fi_hrtim_period_step *step;

        step = &plan->steps[index];
        if ((step->start_period != previous_end) || (step->end_period <= step->start_period) ||
            (step->end_period >= plan->lease_periods) || (step->duty_code < plan->minimum_code) ||
            (step->duty_code > plan->maximum_code) || (step->duty_code == previous_code) ||
            (fi_hrtim_period_compare(plan, step->duty_code, &compares[index]) == 0))
        {
            return 0;
        }
        previous_end = step->end_period;
        previous_code = step->duty_code;
    }
    sequence->plan = *plan;
    for (index = 0u; index < plan->step_count; ++index)
    {
        sequence->step_compares[index] = compares[index];
    }
    sequence->post_compare = post_compare;
    sequence->next_step = 0u;
    sequence->last_observed_period = 0u;
    sequence->state = FI_HRTIM_PERIOD_READY;
    return 1;
}

static void fi_hrtim_period_transition_clear(struct fi_hrtim_period_transition *transition)
{
    transition->at_period = 0u;
    transition->duty_code = 0u;
    transition->compare = 0u;
    transition->disable_output = 0u;
}

static void fi_hrtim_period_transition_terminal(struct fi_hrtim_period_sequence *sequence,
                                                uint32_t at_period,
                                                struct fi_hrtim_period_transition *transition)
{
    transition->at_period = at_period;
    transition->duty_code = sequence->plan.post_code;
    transition->compare = sequence->post_compare;
    transition->disable_output = 1u;
}

enum fi_hrtim_period_sequence_result
fi_hrtim_period_sequence_start(struct fi_hrtim_period_sequence *sequence,
                               struct fi_hrtim_period_transition *transition)
{
    if ((sequence == NULL) || (transition == NULL) || (sequence->state != FI_HRTIM_PERIOD_READY))
    {
        return FI_HRTIM_PERIOD_REFUSED;
    }
    transition->at_period = 0u;
    transition->duty_code = sequence->plan.steps[0].duty_code;
    transition->compare = sequence->step_compares[0];
    transition->disable_output = 0u;
    sequence->next_step = 0u;
    sequence->last_observed_period = 0u;
    sequence->state = FI_HRTIM_PERIOD_ACTIVE;
    return FI_HRTIM_PERIOD_STARTED;
}

int fi_hrtim_period_sequence_next_due(const struct fi_hrtim_period_sequence *sequence,
                                      uint32_t *due_period)
{
    if ((sequence == NULL) || (due_period == NULL) || (sequence->state != FI_HRTIM_PERIOD_ACTIVE) ||
        (sequence->plan.step_count == 0u) ||
        (sequence->plan.step_count > FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS) ||
        (sequence->next_step >= sequence->plan.step_count))
    {
        return 0;
    }
    *due_period = sequence->plan.steps[sequence->next_step].end_period;
    return 1;
}

enum fi_hrtim_period_sequence_result
fi_hrtim_period_sequence_poll(struct fi_hrtim_period_sequence *sequence, uint32_t observed_period,
                              struct fi_hrtim_period_transition *transition)
{
    uint32_t due_period;

    if ((sequence == NULL) || (sequence->state != FI_HRTIM_PERIOD_ACTIVE))
    {
        return FI_HRTIM_PERIOD_REFUSED;
    }
    if (transition == NULL)
    {
        sequence->state = FI_HRTIM_PERIOD_FAULT;
        return FI_HRTIM_PERIOD_MISSED;
    }
    fi_hrtim_period_transition_clear(transition);
    if ((sequence->plan.step_count == 0u) ||
        (sequence->plan.step_count > FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS) ||
        (sequence->next_step >= sequence->plan.step_count))
    {
        sequence->state = FI_HRTIM_PERIOD_FAULT;
        fi_hrtim_period_transition_terminal(sequence, observed_period, transition);
        return FI_HRTIM_PERIOD_MISSED;
    }
    due_period = sequence->plan.steps[sequence->next_step].end_period;
    if ((observed_period < sequence->last_observed_period) ||
        (observed_period >= sequence->plan.lease_periods) || (observed_period > due_period))
    {
        sequence->state = FI_HRTIM_PERIOD_FAULT;
        fi_hrtim_period_transition_terminal(sequence, observed_period, transition);
        return FI_HRTIM_PERIOD_MISSED;
    }
    sequence->last_observed_period = observed_period;
    if (observed_period < due_period)
    {
        return FI_HRTIM_PERIOD_WAIT;
    }
    sequence->next_step++;
    if (sequence->next_step == sequence->plan.step_count)
    {
        sequence->state = FI_HRTIM_PERIOD_DONE;
        fi_hrtim_period_transition_terminal(sequence, due_period, transition);
        return FI_HRTIM_PERIOD_FINISHED;
    }
    transition->at_period = due_period;
    transition->duty_code = sequence->plan.steps[sequence->next_step].duty_code;
    transition->compare = sequence->step_compares[sequence->next_step];
    transition->disable_output = 0u;
    return FI_HRTIM_PERIOD_TRANSITION;
}

enum fi_hrtim_period_sequence_result
fi_hrtim_period_sequence_cancel(struct fi_hrtim_period_sequence *sequence, uint32_t observed_period,
                                struct fi_hrtim_period_transition *transition)
{
    if ((sequence == NULL) ||
        ((sequence->state != FI_HRTIM_PERIOD_READY) && (sequence->state != FI_HRTIM_PERIOD_ACTIVE)))
    {
        return FI_HRTIM_PERIOD_REFUSED;
    }
    if (transition == NULL)
    {
        sequence->state = FI_HRTIM_PERIOD_FAULT;
        return FI_HRTIM_PERIOD_MISSED;
    }
    if ((observed_period < sequence->last_observed_period) ||
        (observed_period >= sequence->plan.lease_periods))
    {
        sequence->state = FI_HRTIM_PERIOD_FAULT;
        fi_hrtim_period_transition_terminal(sequence, observed_period, transition);
        return FI_HRTIM_PERIOD_MISSED;
    }
    sequence->state = FI_HRTIM_PERIOD_CANCELLED;
    fi_hrtim_period_transition_terminal(sequence, observed_period, transition);
    return FI_HRTIM_PERIOD_STOPPED;
}
