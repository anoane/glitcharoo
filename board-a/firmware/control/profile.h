#ifndef CONNECTED_V61_PROFILE_H
#define CONNECTED_V61_PROFILE_H

#include "../include/compat_bool.h"
#include <stdint.h>

enum connected_profile_mode
{
    CONNECTED_PROFILE_NONE,
    CONNECTED_PROFILE_HRPWM,
    CONNECTED_PROFILE_PROGRAM
};

struct connected_profile
{
    enum connected_profile_mode mode;
    uint32_t period;
    uint32_t limit_low;
    uint32_t limit_high;
    uint32_t duty_code;
    uint32_t program_crc;
    uint32_t program_duration_ms;
};

void connected_profile_clear(struct connected_profile *profile);
bool connected_profile_set_hrpwm(struct connected_profile *profile, uint32_t duty_code,
                                 uint32_t period, uint32_t limit_low, uint32_t limit_high);
bool connected_profile_set_program(struct connected_profile *profile, uint32_t period,
                                   uint32_t limit_low, uint32_t limit_high, bool program_ready,
                                   uint32_t program_crc, uint32_t program_duration_ms);
bool connected_profile_ready(const struct connected_profile *profile, uint32_t period,
                             uint32_t limit_low, uint32_t limit_high, bool program_ready,
                             uint32_t program_crc, uint32_t program_duration_ms);

#endif
