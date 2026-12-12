#ifndef CONNECTED_V61_SESSION_H
#define CONNECTED_V61_SESSION_H

#include "../include/compat_bool.h"
#include <stdint.h>

struct connected_start_guard
{
    bool armed;
    bool output_owned;
    bool fault_latched;
    bool dll_locked;
    bool state_protection_enabled;
    bool interlock_open;
    bool recorder_busy;
};

bool connected_start_allowed(const struct connected_start_guard *guard, bool already_armed);
bool connected_unwired_start_allowed(const struct connected_start_guard *guard);
bool connected_lease_fits_new(uint32_t requested_ms, uint32_t required_ms);
bool connected_lease_fits_existing(uint32_t now_ms, uint32_t deadline_ms, uint32_t lease_ms,
                                   uint32_t required_ms);
bool connected_lease_expired(uint32_t now_ms, uint32_t deadline_ms);
bool connected_managed_lease_expired(uint32_t now_ms, uint32_t deadline_ms);

#endif
