#include "session.h"

#include <stddef.h>

static bool connected_base_start_allowed(const struct connected_start_guard *guard,
                                         bool already_armed)
{
    return guard != NULL && guard->armed == already_armed && !guard->output_owned &&
           !guard->fault_latched && guard->dll_locked && !guard->recorder_busy;
}

bool connected_start_allowed(const struct connected_start_guard *guard, bool already_armed)
{
    return connected_base_start_allowed(guard, already_armed) && !guard->interlock_open;
}

bool connected_unwired_start_allowed(const struct connected_start_guard *guard)
{
    return connected_base_start_allowed(guard, false) && guard->state_protection_enabled &&
           guard->interlock_open;
}

bool connected_lease_fits_new(uint32_t requested_ms, uint32_t required_ms)
{
    return requested_ms >= 100u && requested_ms <= 30000u && required_ms <= requested_ms;
}

bool connected_lease_fits_existing(uint32_t now_ms, uint32_t deadline_ms, uint32_t lease_ms,
                                   uint32_t required_ms)
{
    int32_t remaining_ms;

    if (lease_ms < 100u || lease_ms > 30000u)
    {
        return false;
    }
    remaining_ms = (int32_t)(deadline_ms - now_ms);
    return remaining_ms > 0 && required_ms <= (uint32_t)remaining_ms;
}

bool connected_lease_expired(uint32_t now_ms, uint32_t deadline_ms)
{
    return (int32_t)(now_ms - deadline_ms) > 0;
}

bool connected_managed_lease_expired(uint32_t now_ms, uint32_t deadline_ms)
{
    return (int32_t)(now_ms - deadline_ms) >= 0;
}
