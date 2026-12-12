#include "b_lease.h"

int b_lease_configure(volatile struct b_source_lease *lease, uint32_t now_ms, uint32_t duration_ms)
{
    if (lease == 0 || (duration_ms != 0u && (duration_ms < 100u || duration_ms > 30000u)))
    {
        return 0;
    }
    lease->enforced = 1u;
    lease->active = duration_ms != 0u;
    lease->deadline_ms = now_ms + duration_ms;
    return 1;
}

int b_lease_live(const volatile struct b_source_lease *lease, uint32_t now_ms)
{
    uint32_t remaining_ms;
    if (lease == 0)
    {
        return 0;
    }
    if (!lease->enforced)
    {
        return 1;
    }
    remaining_ms = lease->deadline_ms - now_ms;
    return lease->active && remaining_ms != 0u && remaining_ms <= 30000u;
}

int b_lease_expire(volatile struct b_source_lease *lease, uint32_t now_ms)
{
    if (lease == 0 || !lease->enforced || !lease->active || b_lease_live(lease, now_ms))
    {
        return 0;
    }
    lease->active = 0u;
    return 1;
}
