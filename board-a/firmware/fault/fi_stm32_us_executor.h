#ifndef BOARD_A_FAULT_FI_STM32_US_EXECUTOR_H
#define BOARD_A_FAULT_FI_STM32_US_EXECUTOR_H

#include "fi_us_schedule.h"
#include "fi_trigger_rules.h"

#include <stdint.h>

/* TIM3 has a 16-bit counter. The first development profile deliberately
   ends before its first 60 ms update, so no software overflow extension is
   needed and that update is an additional serviced-IRQ cutoff. */
#define FI_STM32_US_TIMER_PERIOD_US 60000u
#define FI_STM32_US_MAX_SHOT_NS 59000000u
#define FI_STM32_US_MIN_FIRST_NS 100000u
#define FI_STM32_US_MIN_DWELL_NS 20000u
#define FI_STM32_US_MAX_LATENESS_NS 10000u
#define FI_STM32_US_ARM_LEAD_US 5u
#define FI_STM32_US_MAX_RULE_HANDOFF_US 250u

enum fi_stm32_us_terminal
{
    FI_STM32_US_NONE = 0,
    FI_STM32_US_DONE = 1,
    FI_STM32_US_CANCELLED = 2,
    FI_STM32_US_DEADLINE = 3,
    FI_STM32_US_TIMER_FAULT = 4,
    FI_STM32_US_OUTPUT_FAULT = 5,
    FI_STM32_US_TRIGGER_FAULT = 6
};

enum fi_stm32_us_fault_reason
{
    FI_STM32_US_FAULT_NONE = 0,
    FI_STM32_US_FAULT_START_GUARD = 1,
    FI_STM32_US_FAULT_IRQ_FLAGS = 2,
    FI_STM32_US_FAULT_SCHEDULE_MISSED = 3,
    FI_STM32_US_FAULT_SCHEDULE_STATE = 4,
    FI_STM32_US_FAULT_OUTPUT_GUARD = 5,
    FI_STM32_US_FAULT_NO_NEXT = 6,
    FI_STM32_US_FAULT_NEXT_TOO_CLOSE = 7,
    FI_STM32_US_FAULT_RULE_EVIDENCE = 8,
    FI_STM32_US_FAULT_EVENT_COUNT = 9
};

struct fi_stm32_us_io
{
    int (*apply)(void *context, const struct fi_event *event);
    void (*safe_off)(void *context);
};

struct fi_stm32_us_executor
{
    struct fi_us_schedule schedule;
    struct fi_stm32_us_io io;
    void *context;
    volatile uint32_t active;
    volatile uint32_t terminal;
    volatile uint32_t applied;
    volatile uint32_t fault_reason;
    volatile uint32_t fault_sr;
    volatile uint32_t fault_cnt_us;
    volatile uint32_t rule_match_tick;
    volatile uint32_t rule_match_sample_id;
};

/* Prepare admits TIMER and RULE PWM-duty plans. RULE preparation alone does
   not authorize output; only a matching rule state can start its timer. */
enum fi_result fi_stm32_us_executor_prepare(struct fi_stm32_us_executor *executor,
                                            const struct fi_plan *plan,
                                            const struct fi_capability *capability,
                                            uint32_t max_lateness_ns,
                                            const struct fi_stm32_us_io *io, void *context);
/* TIMER plans start here. RULE plans must use start_rule instead. Deadlines
   are relative to the TIM3 start, never to an electrical input edge. The
   caller first enables baseline PWM through the Board A hardware guard and
   masks TIM3_IRQn until the start function has returned. */
int fi_stm32_us_executor_start(struct fi_stm32_us_executor *executor);
/* Call immediately after fi_trigger_rules_feed returned MATCH, in the same
   control-loop tick. current_tick must come from the platform clock, not
   from matched_sample. The final stage, sample ID and timestamp must match
   the rule state. A failed rule guard gates off through safe_off. No event
   can precede this software start: the first deadline is >= 100 us. */
int fi_stm32_us_executor_start_rule(struct fi_stm32_us_executor *executor,
                                    const struct fi_trigger_rule_state *rule_state,
                                    const struct fi_trigger_rule_sample *matched_sample,
                                    uint32_t current_tick);
/* A caller with a running cycle counter may permit one SysTick rollover.
   elapsed_cycles is the unsigned counter difference since the same RULE
   match, and must be at most 250 us. The caller must check that counter is
   enabled and supply its actual cycles_per_us. TIM3 start remains the action
   origin; this does not timestamp an external edge. */
int fi_stm32_us_executor_start_rule_recent(struct fi_stm32_us_executor *executor,
                                           const struct fi_trigger_rule_state *rule_state,
                                           const struct fi_trigger_rule_sample *matched_sample,
                                           uint32_t current_tick, uint32_t elapsed_cycles,
                                           uint32_t cycles_per_us);
void fi_stm32_us_executor_irq(struct fi_stm32_us_executor *executor);
void fi_stm32_us_executor_cancel(struct fi_stm32_us_executor *executor);

#endif
