#include "fi_pwm_pulse.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static void fixture(struct fi_plan *plan, struct fi_capability *capability)
{
    memset(plan, 0, sizeof *plan);
    memset(capability, 0, sizeof *capability);
    plan->version = FI_PLAN_VERSION;
    plan->mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan->trigger = (uint32_t)FI_TRIGGER_TIMER;
    plan->baseline = 2000;
    plan->delay_ns = 2000000u;
    plan->period_ns = 3000000u;
    plan->interval_ns = 2000000u;
    plan->count = 2u;
    plan->lease_ns = 100000000u;
    plan->point_count = 1u;
    plan->points[0].delta = 200;
    capability->mode = (uint32_t)FI_MODE_PWM_DUTY;
    capability->quantum_ns = 1000000u;
    capability->min_dwell_ns = 1000000u;
    capability->max_delay_ns = 4000000000u;
    capability->max_period_ns = 4000000000u;
    capability->max_count = 64u;
    capability->max_total_ns = 4000000000u;
    capability->value_min = 1;
    capability->value_max = 4094;
}

int main(void)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_pwm_pulse pulse;
    int32_t value = -1;

    fixture(&plan, &capability);
    assert(fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    assert(fi_pwm_pulse_begin(&pulse, 100u));
    assert(fi_pwm_pulse_tick(&pulse, 100u, &value) == FI_PWM_PULSE_WAIT);
    assert(fi_pwm_pulse_tick(&pulse, 102u, &value) == FI_PWM_PULSE_WAIT);
    assert(fi_pwm_pulse_tick(&pulse, 103u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    assert(fi_pwm_pulse_tick(&pulse, 106u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2000);
    assert(fi_pwm_pulse_tick(&pulse, 108u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    assert(fi_pwm_pulse_tick(&pulse, 111u, &value) == FI_PWM_PULSE_DONE);
    assert(value == 2000 && pulse.events == 4u && pulse.active == 0);

    assert(fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    assert(fi_pwm_pulse_begin(&pulse, 100u));
    assert(fi_pwm_pulse_tick(&pulse, 105u, &value) == FI_PWM_PULSE_FAULT);
    assert(pulse.error == 1u && pulse.active == 0);

    assert(fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    assert(fi_pwm_pulse_begin(&pulse, UINT32_MAX - 1u));
    assert(fi_pwm_pulse_tick(&pulse, 1u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    fi_pwm_pulse_cancel(&pulse);
    assert(pulse.active == 0);

    fixture(&plan, &capability);
    plan.point_count = 3u;
    plan.points[1].at_ns = 1000000u;
    plan.points[1].delta = -150;
    plan.points[2].at_ns = 2000000u;
    plan.points[2].delta = 100;
    assert(fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    assert(fi_pwm_pulse_begin(&pulse, 100u));
    assert(fi_pwm_pulse_tick(&pulse, 103u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    assert(fi_pwm_pulse_tick(&pulse, 104u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 1850);
    assert(fi_pwm_pulse_tick(&pulse, 105u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2100);
    assert(fi_pwm_pulse_tick(&pulse, 106u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2000);
    assert(fi_pwm_pulse_tick(&pulse, 108u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    assert(fi_pwm_pulse_tick(&pulse, 109u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 1850);
    assert(fi_pwm_pulse_tick(&pulse, 110u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2100);
    assert(fi_pwm_pulse_tick(&pulse, 111u, &value) == FI_PWM_PULSE_DONE);
    assert(value == 2000 && pulse.events == 8u && pulse.active == 0);

    fixture(&plan, &capability);
    plan.offset_ns = 3000000;
    assert(fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    assert(fi_pwm_pulse_begin(&pulse, 100u));
    assert(fi_pwm_pulse_tick(&pulse, 105u, &value) == FI_PWM_PULSE_WAIT);
    assert(fi_pwm_pulse_tick(&pulse, 106u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    assert(fi_pwm_pulse_tick(&pulse, 109u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2000);
    assert(fi_pwm_pulse_tick(&pulse, 111u, &value) == FI_PWM_PULSE_APPLY);
    assert(value == 2200);
    assert(fi_pwm_pulse_tick(&pulse, 114u, &value) == FI_PWM_PULSE_DONE);
    assert(value == 2000 && pulse.events == 4u && pulse.active == 0);

    fixture(&plan, &capability);
    plan.offset_ns = -1000000;
    assert(!fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    fixture(&plan, &capability);
    plan.offset_ns = 95000000;
    assert(!fi_pwm_pulse_prepare(&pulse, &plan, &capability));

    fixture(&plan, &capability);
    plan.points[0].delta = 5000;
    assert(!fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    fixture(&plan, &capability);
    plan.trigger = (uint32_t)FI_TRIGGER_PATTERN;
    assert(!fi_pwm_pulse_prepare(&pulse, &plan, &capability));
    return 0;
}
