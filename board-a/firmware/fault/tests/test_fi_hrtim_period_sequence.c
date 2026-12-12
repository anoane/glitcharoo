#include "fi_hrtim_period_sequence.h"

#include "../../control/duty.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_hrtim_period_plan test_plan(void)
{
    struct fi_hrtim_period_plan plan;

    (void)memset(&plan, 0, sizeof(plan));
    plan.carrier_period = 8059u;
    plan.compare_limit_low = 96u;
    plan.compare_limit_high = 7963u;
    plan.minimum_code = 128u;
    plan.maximum_code = 3967u;
    plan.background_code = 1800u;
    plan.post_code = 1800u;
    plan.lease_periods = 9u;
    plan.step_count = 3u;
    plan.steps[0].start_period = 0u;
    plan.steps[0].end_period = 2u;
    plan.steps[0].duty_code = 1800u;
    plan.steps[1].start_period = 2u;
    plan.steps[1].end_period = 5u;
    plan.steps[1].duty_code = 2000u;
    plan.steps[2].start_period = 5u;
    plan.steps[2].end_period = 8u;
    plan.steps[2].duty_code = 1900u;
    return plan;
}

static void test_mapping(void)
{
    struct fi_hrtim_period_plan plan;
    uint32_t compare;
    uint32_t expected;

    plan = test_plan();
    assert(fi_hrtim_period_compare(&plan, 1800u, &compare) == 1);
    expected = (1800u * 8059u + 2047u) / 4095u;
    assert(compare == expected);
    assert(fi_hrtim_period_compare(&plan, 4095u, &compare) == 0);
    assert(fi_hrtim_period_compare(&plan, 0u, &compare) == 0);
    plan.carrier_period = 255u;
    assert(fi_hrtim_period_compare(&plan, 1800u, &compare) == 0);
    plan.carrier_period = 65504u;
    assert(fi_hrtim_period_compare(&plan, 1800u, &compare) == 0);
    plan = test_plan();
    plan.compare_limit_low = 5000u;
    plan.compare_limit_high = 4000u;
    assert(fi_hrtim_period_compare(&plan, 1800u, &compare) == 0);
    plan = test_plan();
    assert(fi_hrtim_period_compare(&plan, 1800u, NULL) == 0);
    assert(fi_hrtim_period_compare(NULL, 1800u, &compare) == 0);
}

static void test_mapping_matches_connected_board_a(void)
{
    static const uint32_t periods[] = {256u, 8059u, 65503u};
    struct fi_hrtim_period_plan plan;
    uint32_t period_index;
    uint32_t code;
    uint32_t new_compare;
    uint32_t existing_compare;
    int new_valid;
    int existing_valid;

    plan = test_plan();
    for (period_index = 0u; period_index < 3u; ++period_index)
    {
        plan.carrier_period = periods[period_index];
        plan.compare_limit_high = plan.carrier_period - 96u;
        for (code = 0u; code <= 4095u; ++code)
        {
            new_valid = fi_hrtim_period_compare(&plan, code, &new_compare);
            existing_valid =
                connected_duty_compare(code, plan.carrier_period, plan.compare_limit_low,
                                       plan.compare_limit_high, &existing_compare);
            assert(new_valid == existing_valid);
            if (new_valid != 0)
            {
                assert(new_compare == existing_compare);
            }
        }
    }
}

static void test_exact_boundaries(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_transition transition;
    uint32_t due;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(sequence.state == FI_HRTIM_PERIOD_READY);
    assert(fi_hrtim_period_sequence_next_due(&sequence, &due) == 0);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    assert(transition.at_period == 0u);
    assert(transition.duty_code == 1800u);
    assert(transition.disable_output == 0u);
    assert(fi_hrtim_period_sequence_next_due(&sequence, &due) == 1 && due == 2u);
    assert(fi_hrtim_period_sequence_poll(&sequence, 1u, &transition) == FI_HRTIM_PERIOD_WAIT);
    assert(transition.disable_output == 0u && transition.compare == 0u);
    assert(fi_hrtim_period_sequence_poll(&sequence, 2u, &transition) == FI_HRTIM_PERIOD_TRANSITION);
    assert(transition.at_period == 2u && transition.duty_code == 2000u);
    assert(fi_hrtim_period_sequence_next_due(&sequence, &due) == 1 && due == 5u);
    assert(fi_hrtim_period_sequence_poll(&sequence, 5u, &transition) == FI_HRTIM_PERIOD_TRANSITION);
    assert(transition.at_period == 5u && transition.duty_code == 1900u);
    assert(fi_hrtim_period_sequence_poll(&sequence, 8u, &transition) == FI_HRTIM_PERIOD_FINISHED);
    assert(transition.at_period == 8u && transition.duty_code == 1800u);
    assert(transition.disable_output == 1u);
    assert(sequence.state == FI_HRTIM_PERIOD_DONE);
    assert(fi_hrtim_period_sequence_next_due(&sequence, &due) == 0);
    assert(fi_hrtim_period_sequence_poll(&sequence, 8u, &transition) == FI_HRTIM_PERIOD_REFUSED);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_REFUSED);
}

static void test_missed_boundary_and_cancel(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_transition transition;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    assert(fi_hrtim_period_sequence_poll(&sequence, 3u, &transition) == FI_HRTIM_PERIOD_MISSED);
    assert(sequence.state == FI_HRTIM_PERIOD_FAULT);
    assert(transition.disable_output == 1u);
    assert(fi_hrtim_period_sequence_cancel(&sequence, 3u, &transition) == FI_HRTIM_PERIOD_REFUSED);

    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    assert(fi_hrtim_period_sequence_poll(&sequence, 1u, &transition) == FI_HRTIM_PERIOD_WAIT);
    assert(fi_hrtim_period_sequence_cancel(&sequence, 1u, &transition) == FI_HRTIM_PERIOD_STOPPED);
    assert(transition.disable_output == 1u && sequence.state == FI_HRTIM_PERIOD_CANCELLED);

    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_cancel(&sequence, 0u, &transition) == FI_HRTIM_PERIOD_STOPPED);
    assert(transition.disable_output == 1u);
}

static void test_plan_rejections(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_transition transition;

    (void)memset(&sequence, 0, sizeof(sequence));
    plan = test_plan();
    plan.steps[1].start_period = 3u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    plan = test_plan();
    plan.steps[1].duty_code = plan.steps[0].duty_code;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    plan = test_plan();
    plan.steps[2].end_period = plan.lease_periods;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    plan = test_plan();
    plan.steps[2].duty_code = 4095u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    plan = test_plan();
    plan.lease_periods = 100000000u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    plan = test_plan();
    plan.carrier_period = 65504u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    plan = test_plan();
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
    assert(sequence.state == FI_HRTIM_PERIOD_ACTIVE);
    assert(fi_hrtim_period_sequence_poll(&sequence, 9u, &transition) == FI_HRTIM_PERIOD_MISSED);
    assert(transition.disable_output == 1u);
}

static void test_nominal_clock_lease_limit(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    uint64_t maximum_counts;
    uint32_t maximum_periods;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    maximum_counts = ((uint64_t)30000u) * 5440u * 1000u;
    maximum_periods = (uint32_t)(maximum_counts / plan.carrier_period);
    plan.lease_periods = maximum_periods;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    plan.lease_periods = maximum_periods + 1u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 0);
}

static void test_missing_transition_sinks_fault_active_sequence(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_transition transition;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    assert(fi_hrtim_period_sequence_poll(&sequence, 1u, NULL) == FI_HRTIM_PERIOD_MISSED);
    assert(sequence.state == FI_HRTIM_PERIOD_FAULT);

    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    assert(fi_hrtim_period_sequence_cancel(&sequence, 1u, NULL) == FI_HRTIM_PERIOD_MISSED);
    assert(sequence.state == FI_HRTIM_PERIOD_FAULT);
}

static void test_corrupt_step_index_faults_before_read(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_transition transition;
    uint32_t due_period;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_sequence_start(&sequence, &transition) == FI_HRTIM_PERIOD_STARTED);
    sequence.next_step = FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS;
    assert(fi_hrtim_period_sequence_next_due(&sequence, &due_period) == 0);
    assert(fi_hrtim_period_sequence_poll(&sequence, 1u, &transition) == FI_HRTIM_PERIOD_MISSED);
    assert(sequence.state == FI_HRTIM_PERIOD_FAULT);
    assert(transition.disable_output == 1u);
}

int main(void)
{
    test_mapping();
    test_mapping_matches_connected_board_a();
    test_exact_boundaries();
    test_missed_boundary_and_cancel();
    test_plan_rejections();
    test_nominal_clock_lease_limit();
    test_missing_transition_sinks_fault_active_sequence();
    test_corrupt_step_index_faults_before_read();
    puts("fi_hrtim_period_sequence C89 tests passed");
    return 0;
}
