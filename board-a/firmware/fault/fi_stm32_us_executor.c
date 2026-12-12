#include "fi_stm32_us_executor.h"

#include "stm32g474xx.h"

#include <stddef.h>
#include <stdint.h>

#define FI_STM32_US_PRESCALER 169u

static void fi_stm32_us_stop_timer(void)
{
    TIM3->DIER = 0u;
    TIM3->CR1 = 0u;
    TIM3->SR = 0u;
}

static void fi_stm32_us_finish(struct fi_stm32_us_executor *executor,
                               enum fi_stm32_us_terminal terminal)
{
    /* Disconnect the managed output before any state or timer cleanup. */
    executor->io.safe_off(executor->context);
    fi_stm32_us_stop_timer();
    executor->active = 0u;
    executor->terminal = (uint32_t)terminal;
}

enum fi_result fi_stm32_us_executor_prepare(struct fi_stm32_us_executor *executor,
                                            const struct fi_plan *plan,
                                            const struct fi_capability *capability,
                                            uint32_t max_lateness_ns,
                                            const struct fi_stm32_us_io *io, void *context)
{
    enum fi_result result;
    uint32_t first_due_ns;

    if (executor == NULL)
    {
        return FI_ERR_POINTER;
    }
    if (executor->active != 0u)
    {
        return FI_ERR_CAPABILITY;
    }
    executor->schedule.state = (uint32_t)FI_US_SCHEDULE_EMPTY;
    executor->io.apply = NULL;
    executor->io.safe_off = NULL;
    executor->context = NULL;
    executor->terminal = (uint32_t)FI_STM32_US_NONE;
    executor->applied = 0u;
    executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_NONE;
    executor->fault_sr = 0u;
    executor->fault_cnt_us = 0u;
    executor->rule_match_tick = 0u;
    executor->rule_match_sample_id = 0u;
    if (plan == NULL || capability == NULL || io == NULL || io->apply == NULL ||
        io->safe_off == NULL)
    {
        return FI_ERR_POINTER;
    }
    if (plan->trigger != (uint32_t)FI_TRIGGER_TIMER && plan->trigger != (uint32_t)FI_TRIGGER_RULE)
    {
        return FI_ERR_TRIGGER;
    }
    if (capability->min_dwell_ns < FI_STM32_US_MIN_DWELL_NS ||
        max_lateness_ns > FI_STM32_US_MAX_LATENESS_NS)
    {
        return FI_ERR_CAPABILITY;
    }
    result = fi_us_schedule_prepare(&executor->schedule, plan, capability, max_lateness_ns);
    if (result != FI_OK)
    {
        return result;
    }
    first_due_ns = executor->schedule.pending.at_ns;
    if (executor->schedule.cursor.end_ns > FI_STM32_US_MAX_SHOT_NS ||
        first_due_ns < FI_STM32_US_MIN_FIRST_NS)
    {
        executor->schedule.state = (uint32_t)FI_US_SCHEDULE_EMPTY;
        return FI_ERR_RANGE;
    }
    executor->io = *io;
    executor->context = context;
    return FI_OK;
}

static int fi_stm32_us_start_prepared(struct fi_stm32_us_executor *executor)
{
    uint32_t first_due_ns;

    if ((RCC->CFGR & RCC_CFGR_PPRE1) != 0u || (TIM3->CR1 & TIM_CR1_CEN) != 0u ||
        !fi_us_schedule_begin(&executor->schedule) ||
        !fi_us_schedule_due_ns(&executor->schedule, &first_due_ns) ||
        first_due_ns < FI_STM32_US_MIN_FIRST_NS ||
        executor->schedule.cursor.end_ns > FI_STM32_US_MAX_SHOT_NS)
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_START_GUARD;
        executor->fault_sr = TIM3->SR;
        executor->fault_cnt_us = TIM3->CNT;
        executor->io.safe_off(executor->context);
        executor->schedule.state = (uint32_t)FI_US_SCHEDULE_FAILED;
        executor->terminal = (uint32_t)FI_STM32_US_TIMER_FAULT;
        return 0;
    }
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM3EN;
    (void)RCC->APB1ENR1;
    /* UG loads PSC and ARR. URS must already be set when UG is written:
       otherwise its delayed UIF can cause a false first timer-fault IRQ. */
    TIM3->CR1 = TIM_CR1_URS;
    TIM3->DIER = 0u;
    TIM3->PSC = FI_STM32_US_PRESCALER;
    TIM3->ARR = FI_STM32_US_TIMER_PERIOD_US - 1u;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->SR = 0u;
    TIM3->CNT = 0u;
    TIM3->CCR1 = first_due_ns / FI_US_SCHEDULE_QUANTUM_NS;
    executor->active = 1u;
    executor->terminal = (uint32_t)FI_STM32_US_NONE;
    TIM3->DIER = TIM_DIER_UIE | TIM_DIER_CC1IE;
    TIM3->CR1 = TIM_CR1_URS | TIM_CR1_CEN;
    return 1;
}

static int fi_stm32_us_rule_guard_failure(struct fi_stm32_us_executor *executor)
{
    if (executor == NULL || executor->io.safe_off == NULL)
    {
        return 0;
    }
    executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_RULE_EVIDENCE;
    executor->fault_sr = TIM3->SR;
    executor->fault_cnt_us = TIM3->CNT;
    executor->io.safe_off(executor->context);
    if (executor->active != 0u)
    {
        fi_stm32_us_stop_timer();
    }
    executor->active = 0u;
    executor->schedule.state = (uint32_t)FI_US_SCHEDULE_FAILED;
    executor->terminal = (uint32_t)FI_STM32_US_TRIGGER_FAULT;
    return 0;
}

int fi_stm32_us_executor_start(struct fi_stm32_us_executor *executor)
{
    if (executor == NULL || executor->schedule.state != (uint32_t)FI_US_SCHEDULE_READY ||
        executor->io.safe_off == NULL || executor->io.apply == NULL)
    {
        return 0;
    }
    if (executor->schedule.cursor.plan.trigger != (uint32_t)FI_TRIGGER_TIMER)
    {
        return fi_stm32_us_rule_guard_failure(executor);
    }
    return fi_stm32_us_start_prepared(executor);
}

int fi_stm32_us_executor_start_rule(struct fi_stm32_us_executor *executor,
                                    const struct fi_trigger_rule_state *rule_state,
                                    const struct fi_trigger_rule_sample *matched_sample,
                                    uint32_t current_tick)
{
    if (executor == NULL || executor->schedule.state != (uint32_t)FI_US_SCHEDULE_READY ||
        executor->io.safe_off == NULL || executor->io.apply == NULL ||
        executor->schedule.cursor.plan.trigger != (uint32_t)FI_TRIGGER_RULE || rule_state == NULL ||
        matched_sample == NULL || rule_state->result != FI_TRIGGER_RULE_MATCH ||
        rule_state->have_previous != 1u || rule_state->samples_seen == 0u ||
        rule_state->spec.stage_count == 0u ||
        rule_state->spec.stage_count > FI_TRIGGER_RULE_MAX_STAGES ||
        rule_state->stage_index != rule_state->spec.stage_count ||
        rule_state->previous_tick != current_tick ||
        rule_state->stage_reference_tick != current_tick ||
        matched_sample->now_ticks != current_tick ||
        rule_state->previous_sample_id != matched_sample->sample_id)
    {
        return fi_stm32_us_rule_guard_failure(executor);
    }
    if (fi_stm32_us_start_prepared(executor) == 0)
    {
        return 0;
    }
    executor->rule_match_tick = current_tick;
    executor->rule_match_sample_id = matched_sample->sample_id;
    return 1;
}

int fi_stm32_us_executor_start_rule_recent(struct fi_stm32_us_executor *executor,
                                           const struct fi_trigger_rule_state *rule_state,
                                           const struct fi_trigger_rule_sample *matched_sample,
                                           uint32_t current_tick, uint32_t elapsed_cycles,
                                           uint32_t cycles_per_us)
{
    if (matched_sample == NULL || cycles_per_us == 0u ||
        cycles_per_us > UINT32_MAX / FI_STM32_US_MAX_RULE_HANDOFF_US ||
        (uint32_t)(current_tick - matched_sample->now_ticks) > 1u ||
        elapsed_cycles > FI_STM32_US_MAX_RULE_HANDOFF_US * cycles_per_us)
    {
        return fi_stm32_us_rule_guard_failure(executor);
    }
    /* The existing exact-tick path verifies all structural RULE evidence.
       Its tick argument is the validated match tick, while the independent
       cycle-age bound above proves a fresh handoff across one SysTick. */
    return fi_stm32_us_executor_start_rule(executor, rule_state, matched_sample,
                                           matched_sample->now_ticks);
}

void fi_stm32_us_executor_irq(struct fi_stm32_us_executor *executor)
{
    struct fi_event event;
    enum fi_us_schedule_step step;
    uint32_t status;
    uint32_t now_us;
    uint32_t due_ns;
    uint32_t due_us;

    status = TIM3->SR;
    TIM3->SR = 0u;
    if (executor == NULL || executor->active == 0u)
    {
        fi_stm32_us_stop_timer();
        return;
    }
    if ((status & TIM_SR_UIF) != 0u || (status & TIM_SR_CC1IF) == 0u)
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_IRQ_FLAGS;
        executor->fault_sr = status;
        executor->fault_cnt_us = TIM3->CNT;
        fi_stm32_us_finish(executor, FI_STM32_US_TIMER_FAULT);
        return;
    }
    now_us = TIM3->CNT;
    step = fi_us_schedule_poll(&executor->schedule, now_us * FI_US_SCHEDULE_QUANTUM_NS, &event);
    if (step == FI_US_SCHEDULE_MISSED)
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_SCHEDULE_MISSED;
        executor->fault_sr = status;
        executor->fault_cnt_us = now_us;
        fi_stm32_us_finish(executor, FI_STM32_US_DEADLINE);
        return;
    }
    if (step != FI_US_SCHEDULE_EVENT && step != FI_US_SCHEDULE_DONE)
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_SCHEDULE_STATE;
        executor->fault_sr = status;
        executor->fault_cnt_us = now_us;
        fi_stm32_us_finish(executor, FI_STM32_US_TIMER_FAULT);
        return;
    }
    if (executor->io.apply(executor->context, &event) == 0)
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_OUTPUT_GUARD;
        executor->fault_sr = status;
        executor->fault_cnt_us = now_us;
        fi_stm32_us_finish(executor, FI_STM32_US_OUTPUT_FAULT);
        return;
    }
    executor->applied++;
    if (step == FI_US_SCHEDULE_DONE)
    {
        uint32_t expected;

        expected = (executor->schedule.cursor.plan.point_count + 1u) *
                   executor->schedule.cursor.plan.count;
        if (executor->applied != expected || executor->schedule.emitted != expected)
        {
            executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_EVENT_COUNT;
            executor->fault_sr = status;
            executor->fault_cnt_us = now_us;
            fi_stm32_us_finish(executor, FI_STM32_US_TIMER_FAULT);
            return;
        }
        fi_stm32_us_finish(executor, FI_STM32_US_DONE);
        return;
    }
    if (!fi_us_schedule_due_ns(&executor->schedule, &due_ns))
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_NO_NEXT;
        executor->fault_sr = status;
        executor->fault_cnt_us = now_us;
        fi_stm32_us_finish(executor, FI_STM32_US_TIMER_FAULT);
        return;
    }
    due_us = due_ns / FI_US_SCHEDULE_QUANTUM_NS;
    now_us = TIM3->CNT;
    if (due_us <= now_us + FI_STM32_US_ARM_LEAD_US || (TIM3->SR & TIM_SR_UIF) != 0u)
    {
        executor->fault_reason = (uint32_t)FI_STM32_US_FAULT_NEXT_TOO_CLOSE;
        executor->fault_sr = TIM3->SR;
        executor->fault_cnt_us = now_us;
        fi_stm32_us_finish(executor, FI_STM32_US_DEADLINE);
        return;
    }
    TIM3->CCR1 = due_us;
}

void fi_stm32_us_executor_cancel(struct fi_stm32_us_executor *executor)
{
    if (executor != NULL && executor->active != 0u)
    {
        fi_stm32_us_finish(executor, FI_STM32_US_CANCELLED);
        fi_us_schedule_cancel(&executor->schedule);
    }
}
