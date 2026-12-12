#ifndef CONNECTED_B_V61_LEASE_H
#define CONNECTED_B_V61_LEASE_H

#include <stdint.h>

struct b_source_lease
{
    uint32_t deadline_ms;
    uint8_t enforced;
    uint8_t active;
};

int b_lease_configure(volatile struct b_source_lease *lease, uint32_t now_ms, uint32_t duration_ms);
int b_lease_live(const volatile struct b_source_lease *lease, uint32_t now_ms);
int b_lease_expire(volatile struct b_source_lease *lease, uint32_t now_ms);

#endif
