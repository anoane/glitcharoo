/* Portable, deterministic two-candidate integration oracle. No GPIO or ADC. */
#include "b_target_sim.h"
#include "fi_campaign.h"
#include "fi_pwm_pulse.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

#define SIM_PERIODS_PER_MS 675u
#define SIM_HRTIM_PERIOD 8059u
#define SIM_TIM2_PERIOD 252u

struct fixture
{
    struct b_target_sim target;
    struct fi_pwm_pulse pulse;
    struct fi_capability capability;
    struct fi_log_record records[16];
    uint32_t record_count;
    uint32_t now_ms;
    uint32_t starts;
    uint32_t target_attempts_after_first;
    uint32_t target_rearmed_on_second;
    uint32_t dac_s_mv;
    int32_t current_code;
};

static uint32_t high_ticks(int32_t duty_code)
{
    uint32_t compare = ((uint32_t)duty_code * SIM_HRTIM_PERIOD + 2047u) / 4095u;
    return (compare + 16u) / 32u;
}

static void emit_periods(struct fixture *rig, int32_t duty_code)
{
    uint32_t index;
    uint32_t high = high_ticks(duty_code);

    for (index = 0u; index < SIM_PERIODS_PER_MS; ++index)
    {
        enum b_target_sim_result result;

        result = b_target_sim_feed(&rig->target, SIM_TIM2_PERIOD, high);
        assert(result != B_TARGET_SIM_INVALID);
        if (result == B_TARGET_SIM_SUCCESS)
        {
            rig->dac_s_mv = rig->target.config.response_mv;
        }
    }
}

static void safe(void *context)
{
    struct fixture *rig = (struct fixture *)context;
    fi_pwm_pulse_cancel(&rig->pulse);
}

static int safe_confirm(void *context)
{
    (void)context;
    return 1;
}

static int append(void *context, const struct fi_log_record *record)
{
    struct fixture *rig = (struct fixture *)context;
    int accepted = 0;

    if (rig->record_count < 16u)
    {
        rig->records[rig->record_count] = *record;
        rig->record_count++;
        accepted = 1;
    }
    return accepted;
}

static int start(void *context, const struct fi_plan *plan, uint32_t attempt)
{
    struct fixture *rig = (struct fixture *)context;
    struct fi_plan output_plan = *plan;
    int started = 0;

    assert(attempt == rig->starts);
    assert(plan->baseline == 2048);
    assert(plan->points[0].delta == (int32_t)(480u + (32u * attempt)));
    output_plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    if (fi_pwm_pulse_prepare(&rig->pulse, &output_plan, &rig->capability) != 0)
    {
        if (fi_pwm_pulse_begin(&rig->pulse, rig->now_ms) != 0)
        {
            rig->current_code = plan->baseline;
            emit_periods(rig, rig->current_code);
            rig->starts++;
            if (attempt == 1u)
            {
                rig->target_rearmed_on_second = rig->target.in_window == 0u ? 1u : 0u;
            }
            started = 1;
        }
    }
    return started;
}

static int poll(void *context, struct fi_observation *observation)
{
    struct fixture *rig = (struct fixture *)context;
    enum fi_pwm_pulse_step step;
    int32_t code = 0;
    int status = 0;

    step = fi_pwm_pulse_tick(&rig->pulse, rig->now_ms, &code);
    if (step == FI_PWM_PULSE_FAULT)
    {
        status = -1;
    }
    else if (step == FI_PWM_PULSE_DONE)
    {
        if (rig->starts == 1u)
        {
            rig->target_attempts_after_first = rig->target.attempts;
        }
        observation->kind = (uint32_t)FI_OBS_ANALOG_RANGE;
        observation->valid = 1u;
        observation->value = (int32_t)rig->dac_s_mv;
        status = 1;
    }
    else
    {
        if (step == FI_PWM_PULSE_APPLY)
        {
            rig->current_code = code;
        }
        emit_periods(rig, rig->current_code);
    }
    return status;
}

int main(void)
{
    struct fixture rig;
    struct b_target_sim_config target_config;
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axis;
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fi_campaign campaign;
    uint32_t now;

    (void)memset(&rig, 0, sizeof rig);
    (void)memset(&target_config, 0, sizeof target_config);
    (void)memset(&plan, 0, sizeof plan);
    (void)memset(&capability, 0, sizeof capability);
    (void)memset(&axis, 0, sizeof axis);
    (void)memset(&predicate, 0, sizeof predicate);
    (void)memset(&options, 0, sizeof options);
    (void)memset(&io, 0, sizeof io);

    target_config.period_min_ticks = 248u;
    target_config.period_max_ticks = 256u;
    target_config.high_min_ticks = 150u;
    target_config.high_max_ticks = 162u;
    target_config.match_periods = 16u;
    target_config.release_periods = 8u;
    target_config.success_attempt = 2u;
    target_config.baseline_mv = 1000u;
    target_config.response_mv = 1300u;
    assert(b_target_sim_init(&rig.target, &target_config) != 0);
    rig.dac_s_mv = target_config.baseline_mv;
    assert(high_ticks(2048) == 126u);
    assert(high_ticks(2528) == 155u);
    assert(high_ticks(2560) == 157u);

    plan.version = FI_PLAN_VERSION;
    plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    plan.baseline = 2048;
    plan.delay_ns = 1000000u;
    plan.period_ns = 1000000u;
    plan.count = 1u;
    plan.lease_ns = 100000000u;
    plan.point_count = 1u;
    plan.points[0].delta = 480;
    capability.mode = (uint32_t)FI_MODE_PWM_DUTY;
    capability.quantum_ns = 1000000u;
    capability.min_dwell_ns = 1000000u;
    capability.max_delay_ns = 4000000000u;
    capability.max_period_ns = 4000000000u;
    capability.max_count = 64u;
    capability.max_total_ns = 4000000000u;
    capability.value_min = 1;
    capability.value_max = 4094;
    axis.field = (uint32_t)FI_SWEEP_POINT_DELTA;
    axis.first = 480;
    axis.step = 32;
    axis.choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_OK);
    assert(sweep.total == 2u);
    rig.capability = capability;

    predicate.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    predicate.minimum = 1200;
    predicate.maximum = 1400;
    options.cooldown_ms = 1u;
    options.trigger_timeout_ms = 20u;
    options.journal_free_slots = 16u;
    io.safe = safe;
    io.safe_confirm = safe_confirm;
    io.append = append;
    io.start = start;
    io.poll = poll;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &rig) == FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    for (now = 0u; now < 50u; ++now)
    {
        rig.now_ms = now;
        assert(fi_campaign_poll(&campaign, now) == FI_CAMPAIGN_OK);
        if (campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS)
        {
            break;
        }
    }
    assert(now < 50u);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(campaign.attempt == 1u);
    assert(rig.starts == 2u);
    assert(rig.target_attempts_after_first == 1u);
    assert(rig.target_rearmed_on_second == 1u);
    assert(rig.target.attempts == 2u);
    assert(rig.target.success == 1u);
    assert(rig.dac_s_mv == 1300u);
    assert(rig.record_count == 6u);
    assert(rig.records[2].event == (uint32_t)FI_LOG_ATTEMPT_RESULT);
    assert(rig.records[2].flags == 2u);
    assert(rig.records[4].event == (uint32_t)FI_LOG_ATTEMPT_RESULT);
    assert(rig.records[4].flags == 3u);
    assert(rig.records[5].event == (uint32_t)FI_LOG_TERMINAL);
    assert(rig.records[5].flags == (uint32_t)FI_CAMPAIGN_SUCCESS);
    return 0;
}
