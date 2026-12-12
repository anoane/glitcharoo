#include "profile.h"

#include "duty.h"

#include <stddef.h>

void connected_profile_clear(struct connected_profile *profile)
{
    if (profile != NULL)
    {
        profile->mode = CONNECTED_PROFILE_NONE;
        profile->period = 0u;
        profile->limit_low = 0u;
        profile->limit_high = 0u;
        profile->duty_code = 0u;
        profile->program_crc = 0u;
        profile->program_duration_ms = 0u;
    }
}

bool connected_profile_set_hrpwm(struct connected_profile *profile, uint32_t duty_code,
                                 uint32_t period, uint32_t limit_low, uint32_t limit_high)
{
    uint32_t compare;
    bool accepted = false;

    if ((profile != NULL) &&
        connected_duty_compare(duty_code, period, limit_low, limit_high, &compare))
    {
        profile->mode = CONNECTED_PROFILE_HRPWM;
        profile->period = period;
        profile->limit_low = limit_low;
        profile->limit_high = limit_high;
        profile->duty_code = duty_code;
        profile->program_crc = 0u;
        profile->program_duration_ms = 0u;
        accepted = true;
    }
    return accepted;
}

bool connected_profile_set_program(struct connected_profile *profile, uint32_t period,
                                   uint32_t limit_low, uint32_t limit_high, bool program_ready,
                                   uint32_t program_crc, uint32_t program_duration_ms)
{
    bool accepted = false;

    if ((profile != NULL) && program_ready && (program_duration_ms >= 1u) &&
        (program_duration_ms <= 30000u))
    {
        profile->mode = CONNECTED_PROFILE_PROGRAM;
        profile->period = period;
        profile->limit_low = limit_low;
        profile->limit_high = limit_high;
        profile->duty_code = 0u;
        profile->program_crc = program_crc;
        profile->program_duration_ms = program_duration_ms;
        accepted = true;
    }
    return accepted;
}

bool connected_profile_ready(const struct connected_profile *profile, uint32_t period,
                             uint32_t limit_low, uint32_t limit_high, bool program_ready,
                             uint32_t program_crc, uint32_t program_duration_ms)
{
    uint32_t compare;
    bool ready = false;

    if ((profile != NULL) && (profile->period == period) && (profile->limit_low == limit_low) &&
        (profile->limit_high == limit_high))
    {
        if (profile->mode == CONNECTED_PROFILE_HRPWM)
        {
            ready =
                connected_duty_compare(profile->duty_code, period, limit_low, limit_high, &compare);
        }
        else if (profile->mode == CONNECTED_PROFILE_PROGRAM)
        {
            ready = program_ready && (profile->program_crc == program_crc) &&
                    (profile->program_duration_ms == program_duration_ms);
        }
        else
        {
            ready = false;
        }
    }
    return ready;
}
