#include "b_target_sim.h"

#include <assert.h>
#include <stddef.h>

static struct b_target_sim_config config(void)
{
    struct b_target_sim_config value;

    value.period_min_ticks = 250u;
    value.period_max_ticks = 255u;
    value.high_min_ticks = 140u;
    value.high_max_ticks = 150u;
    value.match_periods = 3u;
    value.release_periods = 2u;
    value.success_attempt = 2u;
    value.baseline_mv = 1000u;
    value.response_mv = 1500u;
    return value;
}

int main(void)
{
    struct b_target_sim state;
    struct b_target_sim_config plan = config();
    const struct b_target_sim_attempt *first;
    const struct b_target_sim_attempt *second;

    assert(!b_target_sim_config_valid(NULL));
    assert(b_target_sim_init(&state, &plan));
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 252u, 130u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_ATTEMPT);
    assert(state.attempts == 1u);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 5000u, 100u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 5000u, 100u) == B_TARGET_SIM_WAIT);
    assert(state.in_window == 0u);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_SUCCESS);
    assert(state.attempts == 2u && state.success == 1u);
    first = b_target_sim_get_attempt(&state, 0u);
    second = b_target_sim_get_attempt(&state, 1u);
    assert(first != NULL && second != NULL);
    assert(first->count == 3u && first->period_min_ticks == 252u &&
           first->period_max_ticks == 252u && first->period_sum_ticks == 756u);
    assert(first->high_min_ticks == 145u && first->high_max_ticks == 145u &&
           first->high_sum_ticks == 435u);
    assert(second->count == 3u && second->period_sum_ticks == 756u &&
           second->high_sum_ticks == 435u);
    assert(b_target_sim_get_attempt(&state, 2u) == NULL);
    assert(b_target_sim_get_attempt(NULL, 0u) == NULL);
    assert(b_target_sim_feed(&state, 252u, 145u) == B_TARGET_SIM_WAIT);
    assert(state.attempts == 2u);
    assert(b_target_sim_feed(&state, 0u, 0u) == B_TARGET_SIM_INVALID);
    plan.high_max_ticks = plan.period_min_ticks;
    assert(!b_target_sim_config_valid(&plan));
    plan = config();
    plan.success_attempt = 0u;
    assert(!b_target_sim_config_valid(&plan));
    plan = config();
    plan.high_max_ticks = 2047u;
    assert(!b_target_sim_config_valid(&plan));
    plan = config();
    plan.match_periods = 2u;
    plan.success_attempt = 1u;
    assert(b_target_sim_init(&state, &plan));
    assert(b_target_sim_feed(&state, 250u, 140u) == B_TARGET_SIM_WAIT);
    assert(b_target_sim_feed(&state, 254u, 150u) == B_TARGET_SIM_SUCCESS);
    first = b_target_sim_get_attempt(&state, 0u);
    assert(first != NULL && first->count == 2u && first->period_min_ticks == 250u &&
           first->period_max_ticks == 254u && first->period_sum_ticks == 504u &&
           first->high_min_ticks == 140u && first->high_max_ticks == 150u &&
           first->high_sum_ticks == 290u);
    return 0;
}
