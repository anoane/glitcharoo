#ifndef BOARD_A_FAULT_FI_US_CAMPAIGN_H
#define BOARD_A_FAULT_FI_US_CAMPAIGN_H

#include "fi_stm32_us_executor.h"
#include "fi_campaign.h"
#include "fi_response_rules.h"

#include <stdint.h>

/* User values: baseline and signed delta in 12-bit duty codes; delay,
   width and gap in microseconds; count; lease in milliseconds. This is a
   RULE-triggered one-point development action, not a rail voltage. */
int fi_us_campaign_plan_from_values(const int32_t values[7], struct fi_plan *plan);

#define FI_US_CAMPAIGN_MAX_HANDOFF_US FI_STM32_US_MAX_RULE_HANDOFF_US

/* A bounded software RULE match to TIM3 handoff. Counter arithmetic is
   unsigned so a 32-bit cycle-counter wrap is handled. */
int fi_us_campaign_match_fresh(uint32_t match_tick, uint32_t current_tick, uint32_t match_cycle,
                               uint32_t current_cycle, uint32_t cycles_per_us);

/* US campaigns accept only a response rule that requires a real external
   SENSE observation. Never let an analog predicate replace that proof. */
int fi_us_campaign_response_allowed(int response_enabled, const struct fi_predicate *predicate,
                                    const struct fi_response_spec *spec);

/* The caller owns scratch and separately validates its HRTIM duty limits.
   A successful result admits the exact finite TIM3 event schedule. */
enum fi_result fi_us_campaign_candidate_check(struct fi_us_schedule *scratch,
                                              const struct fi_plan *plan,
                                              const struct fi_capability *capability);

#endif
