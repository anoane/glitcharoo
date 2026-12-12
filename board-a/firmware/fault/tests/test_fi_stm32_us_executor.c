#include "fi_stm32_us_executor.h"
#include "stm32g474xx.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

RCC_TypeDef fi_test_rcc;
TIM_TypeDef fi_test_tim3;

struct observations
{
    struct fi_event events[8];
    uint32_t count;
    uint32_t off_count;
    uint32_t fail_apply;
    uint32_t apply_delay_us;
};

static int record_event(void *context, const struct fi_event *event)
{
    struct observations *observed = (struct observations *)context;

    if (observed->fail_apply != 0u || observed->count >= 8u)
    {
        return 0;
    }
    observed->events[observed->count++] = *event;
    TIM3->CNT += observed->apply_delay_us;
    return 1;
}

static void safe_off(void *context)
{
    struct observations *observed = (struct observations *)context;
    observed->off_count++;
}

static struct fi_plan three_pulses(void)
{
    struct fi_plan plan;

    (void)memset(&plan, 0, sizeof plan);
    plan.version = FI_PLAN_VERSION;
    plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    plan.baseline = 2048;
    plan.offset_ns = -60000;
    plan.delay_ns = 351000u;
    plan.period_ns = 198000u;
    plan.interval_ns = 150000u;
    plan.count = 3u;
    plan.lease_ns = 100000000u;
    plan.point_count = 1u;
    plan.points[0].delta = -331;
    return plan;
}

static struct fi_capability capability(void)
{
    struct fi_capability cap;

    (void)memset(&cap, 0, sizeof cap);
    cap.mode = (uint32_t)FI_MODE_PWM_DUTY;
    cap.quantum_ns = 1000u;
    cap.min_dwell_ns = FI_STM32_US_MIN_DWELL_NS;
    cap.max_delay_ns = FI_STM32_US_MAX_SHOT_NS;
    cap.max_period_ns = FI_STM32_US_MAX_SHOT_NS;
    cap.max_count = FI_US_SCHEDULE_MAX_COUNT;
    cap.max_total_ns = FI_STM32_US_MAX_SHOT_NS;
    cap.value_min = 1;
    cap.value_max = 4094;
    cap.allow_negative_offset = 1u;
    return cap;
}

static struct fi_stm32_us_io callbacks(void)
{
    struct fi_stm32_us_io io;

    io.apply = record_event;
    io.safe_off = safe_off;
    return io;
}

static void reset_hardware(void)
{
    (void)memset(&fi_test_rcc, 0, sizeof fi_test_rcc);
    (void)memset(&fi_test_tim3, 0, sizeof fi_test_tim3);
}

static void raise_compare(struct fi_stm32_us_executor *executor, uint32_t tick_us)
{
    TIM3->CNT = tick_us;
    TIM3->SR = TIM_SR_CC1IF;
    fi_stm32_us_executor_irq(executor);
}

static void complete_example(void)
{
    static const uint32_t expected_us[6] = {291u, 489u, 639u, 837u, 987u, 1185u};
    struct fi_stm32_us_executor executor;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;
    uint32_t index;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    assert(TIM3->PSC == 169u && TIM3->ARR == 59999u && TIM3->CCR1 == 291u);
    assert(TIM3->DIER == (TIM_DIER_UIE | TIM_DIER_CC1IE));
    assert((TIM3->CR1 & TIM_CR1_CEN) != 0u);
    assert((TIM3->CR1 & TIM_CR1_URS) != 0u);
    assert((RCC->APB1ENR1 & RCC_APB1ENR1_TIM3EN) != 0u);
    for (index = 0u; index < 6u; ++index)
    {
        raise_compare(&executor, expected_us[index]);
        assert(observed.count == index + 1u);
        assert(observed.events[index].at_ns == expected_us[index] * 1000u);
        assert(observed.events[index].value == (index % 2u == 0u ? 1717 : 2048));
        if (index < 5u)
        {
            assert(TIM3->CCR1 == expected_us[index + 1u]);
        }
    }
    assert(executor.terminal == (uint32_t)FI_STM32_US_DONE);
    assert(executor.active == 0u && executor.applied == 6u && observed.off_count == 1u);
    assert(TIM3->CR1 == 0u && TIM3->DIER == 0u);
    assert(executor.fault_reason == (uint32_t)FI_STM32_US_FAULT_NONE);
}

static void ug_update_does_not_interrupt(void)
{
    struct fi_stm32_us_executor executor;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    assert((TIM3->EGR & TIM_EGR_UG) != 0u);
    /* Model a delayed update flag from UG: URS suppresses it at the hardware
       event source, even if software cleared SR before the event propagated. */
    if ((TIM3->CR1 & TIM_CR1_URS) == 0u)
    {
        TIM3->SR |= TIM_SR_UIF;
    }
    assert((TIM3->SR & TIM_SR_UIF) == 0u);
    raise_compare(&executor, 291u);
    assert(executor.active == 1u && executor.applied == 1u);
    assert(executor.fault_reason == (uint32_t)FI_STM32_US_FAULT_NONE);
    fi_stm32_us_executor_cancel(&executor);
}

static void guarded_failures(void)
{
    struct fi_stm32_us_executor executor;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    TIM3->CR1 = TIM_CR1_CEN;
    assert(!fi_stm32_us_executor_start(&executor));
    assert(TIM3->CR1 == TIM_CR1_CEN && observed.off_count == 1u);
    assert(executor.terminal == (uint32_t)FI_STM32_US_TIMER_FAULT);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    raise_compare(&executor, 302u);
    assert(executor.terminal == (uint32_t)FI_STM32_US_DEADLINE);
    assert(observed.count == 0u && observed.off_count == 1u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    TIM3->CNT = 100u;
    TIM3->SR = TIM_SR_UIF;
    fi_stm32_us_executor_irq(&executor);
    assert(executor.terminal == (uint32_t)FI_STM32_US_TIMER_FAULT);
    assert(observed.count == 0u && observed.off_count == 1u);
    assert(executor.fault_reason == (uint32_t)FI_STM32_US_FAULT_IRQ_FLAGS);
    assert(executor.fault_sr == TIM_SR_UIF && executor.fault_cnt_us == 100u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    observed.fail_apply = 1u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    raise_compare(&executor, 291u);
    assert(executor.terminal == (uint32_t)FI_STM32_US_OUTPUT_FAULT);
    assert(observed.count == 0u && observed.off_count == 1u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    observed.apply_delay_us = 195u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    raise_compare(&executor, 291u);
    assert(executor.terminal == (uint32_t)FI_STM32_US_DEADLINE);
    assert(observed.count == 1u && observed.off_count == 1u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start(&executor));
    fi_stm32_us_executor_cancel(&executor);
    assert(executor.terminal == (uint32_t)FI_STM32_US_CANCELLED);
    assert(observed.off_count == 1u && TIM3->CR1 == 0u);
    raise_compare(&executor, 291u);
    assert(observed.count == 0u);
}

static void rule_evidence(struct fi_trigger_rule_state *state,
                          struct fi_trigger_rule_sample *sample)
{
    (void)memset(state, 0, sizeof *state);
    (void)memset(sample, 0, sizeof *sample);
    state->spec.stage_count = 1u;
    state->stage_index = 1u;
    state->stage_reference_tick = 42u;
    state->previous_tick = 42u;
    state->previous_sample_id = 17u;
    state->have_previous = 1u;
    state->samples_seen = 1u;
    state->result = FI_TRIGGER_RULE_MATCH;
    sample->now_ticks = 42u;
    sample->sample_id = 17u;
}

static void rule_origin_and_exact_count(void)
{
    static const uint32_t expected_us[6] = {291u, 489u, 639u, 837u, 987u, 1185u};
    struct fi_stm32_us_executor executor;
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;
    uint32_t index;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    rule_evidence(&state, &sample);
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    assert(executor.rule_match_tick == 42u && executor.rule_match_sample_id == 17u);
    assert(TIM3->CNT == 0u && TIM3->CCR1 == 291u);
    for (index = 0u; index < 6u; ++index)
    {
        raise_compare(&executor, expected_us[index]);
    }
    assert(executor.terminal == (uint32_t)FI_STM32_US_DONE);
    assert(executor.applied == 6u && observed.count == 6u && observed.off_count == 1u);
    assert(TIM3->CR1 == 0u && TIM3->DIER == 0u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    for (index = 0u; index < 5u; ++index)
    {
        raise_compare(&executor, expected_us[index]);
    }
    executor.applied = 0u;
    raise_compare(&executor, expected_us[5]);
    assert(executor.terminal == (uint32_t)FI_STM32_US_TIMER_FAULT);
    assert(executor.fault_reason == (uint32_t)FI_STM32_US_FAULT_EVENT_COUNT);
    assert(executor.active == 0u && observed.off_count == 1u && TIM3->CR1 == 0u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    fi_stm32_us_executor_cancel(&executor);
    raise_compare(&executor, expected_us[0]);
    assert(executor.terminal == (uint32_t)FI_STM32_US_CANCELLED);
    assert(executor.active == 0u && observed.count == 0u && observed.off_count == 1u);
    assert(TIM3->CR1 == 0u && TIM3->DIER == 0u);
}

static void rule_rejection_gates_output(void)
{
    struct fi_stm32_us_executor executor;
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    rule_evidence(&state, &sample);
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    cap.allow_negative_offset = 0u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_CAPABILITY);
    assert(!fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    cap = capability();
    plan.delay_ns = 159000u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_RANGE);
    plan.delay_ns = 351000u;

    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(!fi_stm32_us_executor_start(&executor));
    assert(executor.terminal == (uint32_t)FI_STM32_US_TRIGGER_FAULT);
    assert(executor.fault_reason == (uint32_t)FI_STM32_US_FAULT_RULE_EVIDENCE);
    assert(observed.off_count == 1u && TIM3->CR1 == 0u);

    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    state.result = FI_TRIGGER_RULE_WAIT;
    assert(!fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    assert(observed.off_count == 1u && executor.active == 0u);

    (void)memset(&observed, 0, sizeof observed);
    rule_evidence(&state, &sample);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(!fi_stm32_us_executor_start_rule(&executor, &state, &sample, 43u));
    assert(observed.off_count == 1u && executor.active == 0u);

    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    sample.sample_id = 18u;
    assert(!fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    assert(observed.off_count == 1u && executor.active == 0u);

    (void)memset(&observed, 0, sizeof observed);
    rule_evidence(&state, &sample);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    state.stage_index = 0u;
    assert(!fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    assert(observed.off_count == 1u && executor.active == 0u);
}

static void rule_recent_rollover_and_expiry(void)
{
    struct fi_stm32_us_executor executor;
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;

    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    rule_evidence(&state, &sample);
    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    /* A 50 us handoff at 0.975 ms crosses SysTick. The old exact-tick
       entry point rejects it; the DWT-bounded entry point accepts it. */
    assert(fi_stm32_us_executor_start_rule_recent(&executor, &state, &sample, 43u, 8500u, 170u));
    assert(executor.active == 1u && TIM3->CNT == 0u && TIM3->CCR1 == 291u);
    fi_stm32_us_executor_cancel(&executor);
    assert(observed.off_count == 1u && TIM3->CR1 == 0u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(!fi_stm32_us_executor_start_rule_recent(&executor, &state, &sample, 43u, 42501u, 170u));
    assert(executor.terminal == (uint32_t)FI_STM32_US_TRIGGER_FAULT);
    assert(observed.off_count == 1u && executor.active == 0u && TIM3->CR1 == 0u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(!fi_stm32_us_executor_start_rule_recent(&executor, &state, &sample, 44u, 8500u, 170u));
    assert(observed.off_count == 1u && executor.active == 0u && TIM3->CR1 == 0u);

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    sample.sample_id++;
    assert(!fi_stm32_us_executor_start_rule_recent(&executor, &state, &sample, 43u, 8500u, 170u));
    assert(observed.off_count == 1u && executor.active == 0u && TIM3->CR1 == 0u);
}

static void rule_multi_point_shape(void)
{
    static const uint32_t expected_us[6] = {291u, 391u, 491u, 591u, 691u, 791u};
    static const int32_t expected_value[6] = {1717, 2148, 2048, 1717, 2148, 2048};
    struct fi_stm32_us_executor executor;
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;
    uint32_t index;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    rule_evidence(&state, &sample);
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    plan.count = 2u;
    plan.point_count = 2u;
    plan.period_ns = 200000u;
    plan.interval_ns = 100000u;
    plan.points[1].at_ns = 100000u;
    plan.points[1].delta = 100;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_start_rule(&executor, &state, &sample, 42u));
    for (index = 0u; index < 6u; ++index)
    {
        raise_compare(&executor, expected_us[index]);
        assert(observed.events[index].at_ns == expected_us[index] * 1000u);
        assert(observed.events[index].value == expected_value[index]);
        if (index < 5u)
        {
            assert(TIM3->CCR1 == expected_us[index + 1u]);
        }
    }
    assert(executor.terminal == (uint32_t)FI_STM32_US_DONE);
    assert(executor.applied == 6u && observed.count == 6u && observed.off_count == 1u);
}

static void plan_rejections(void)
{
    struct fi_stm32_us_executor executor;
    struct fi_plan plan = three_pulses();
    struct fi_capability cap = capability();
    struct fi_stm32_us_io io = callbacks();
    struct observations observed;

    reset_hardware();
    (void)memset(&executor, 0, sizeof executor);
    (void)memset(&observed, 0, sizeof observed);
    cap.allow_negative_offset = 0u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_CAPABILITY);
    assert(!fi_stm32_us_executor_start(&executor));
    cap = capability();
    plan.delay_ns = 0u;
    plan.offset_ns = 0;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_RANGE);
    plan.delay_ns = 99000u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_RANGE);
    plan.delay_ns = 100000u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    plan.offset_ns = -60000;
    plan.delay_ns = 159000u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_RANGE);
    plan.delay_ns = 160000u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    plan = three_pulses();
    plan.delay_ns = 58900000u;
    plan.offset_ns = 0;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) != FI_OK);
    plan = three_pulses();
    cap.min_dwell_ns = 10000u;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_CAPABILITY);
    cap = capability();
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 11000u, &io, &observed) ==
           FI_ERR_CAPABILITY);
    plan.trigger = (uint32_t)FI_TRIGGER_PWM_EDGE;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) ==
           FI_ERR_TRIGGER);
    plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    assert(fi_stm32_us_executor_prepare(&executor, &plan, &cap, 10000u, &io, &observed) == FI_OK);
    assert(fi_stm32_us_executor_prepare(&executor, NULL, &cap, 10000u, &io, &observed) ==
           FI_ERR_POINTER);
    assert(!fi_stm32_us_executor_start(&executor));
}

int main(void)
{
    complete_example();
    ug_update_does_not_interrupt();
    guarded_failures();
    rule_origin_and_exact_count();
    rule_rejection_gates_output();
    rule_recent_rollover_and_expiry();
    rule_multi_point_shape();
    plan_rejections();
    puts("TIM3 microsecond executor register tests passed");
    return 0;
}
