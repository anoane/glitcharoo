#include "profile.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    struct connected_profile profile = {0};
    uint32_t period = 8059u;
    uint32_t low = 96u;
    uint32_t high = 7963u;
    uint32_t crc = 4209850272u;

    assert(!connected_profile_ready(&profile, period, low, high, true, crc, 1000u));
    assert(!connected_profile_set_hrpwm(NULL, 2048u, period, low, high));
    assert(!connected_profile_set_hrpwm(&profile, 0u, period, low, high));
    assert(profile.mode == CONNECTED_PROFILE_NONE);
    assert(connected_profile_set_hrpwm(&profile, 2048u, period, low, high));
    assert(profile.mode == CONNECTED_PROFILE_HRPWM && profile.duty_code == 2048u);
    assert(connected_profile_ready(&profile, period, low, high, false, 0u, 0u));
    assert(!connected_profile_ready(&profile, period + 1u, low, high, false, 0u, 0u));
    assert(!connected_profile_ready(&profile, period, low + 1u, high, false, 0u, 0u));
    assert(!connected_profile_ready(&profile, period, low, high - 1u, false, 0u, 0u));
    assert(!connected_profile_set_hrpwm(&profile, 4095u, period, low, high));
    assert(profile.mode == CONNECTED_PROFILE_HRPWM && profile.duty_code == 2048u);

    assert(!connected_profile_set_program(&profile, period, low, high, false, crc, 1000u));
    assert(!connected_profile_set_program(&profile, period, low, high, true, crc, 0u));
    assert(!connected_profile_set_program(&profile, period, low, high, true, crc, 30001u));
    assert(profile.mode == CONNECTED_PROFILE_HRPWM);
    assert(connected_profile_set_program(&profile, period, low, high, true, crc, 1000u));
    assert(profile.mode == CONNECTED_PROFILE_PROGRAM);
    assert(!connected_profile_ready(&profile, period, low, high, false, crc, 1000u));
    assert(!connected_profile_ready(&profile, period, low, high, true, crc + 1u, 1000u));
    assert(!connected_profile_ready(&profile, period, low, high, true, crc, 999u));
    assert(connected_profile_ready(&profile, period, low, high, true, crc, 1000u));

    connected_profile_clear(&profile);
    assert(profile.mode == CONNECTED_PROFILE_NONE);
    assert(!connected_profile_ready(&profile, period, low, high, true, crc, 1000u));
    connected_profile_clear(NULL);
    puts("connected V6.1 RAM profile tests passed");
    return 0;
}
