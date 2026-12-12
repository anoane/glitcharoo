#include "session.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    uint32_t start = UINT32_MAX - 20u;
    uint32_t deadline = start + 100u;
    struct connected_start_guard guard = {false, false, false, true, true, false, false};

    assert(connected_start_allowed(&guard, false));
    assert(!connected_unwired_start_allowed(&guard));
    guard.fault_latched = true;
    assert(!connected_start_allowed(&guard, false));
    guard.fault_latched = false;
    guard.interlock_open = true;
    assert(!connected_start_allowed(&guard, false));
    assert(connected_unwired_start_allowed(&guard));
    guard.state_protection_enabled = false;
    assert(!connected_unwired_start_allowed(&guard));
    guard.state_protection_enabled = true;
    guard.fault_latched = true;
    assert(!connected_unwired_start_allowed(&guard));
    guard.fault_latched = false;
    guard.recorder_busy = true;
    assert(!connected_unwired_start_allowed(&guard));
    guard.recorder_busy = false;
    guard.dll_locked = false;
    assert(!connected_unwired_start_allowed(&guard));
    guard.dll_locked = true;
    guard.output_owned = true;
    assert(!connected_unwired_start_allowed(&guard));
    guard.output_owned = false;
    guard.interlock_open = false;
    guard.recorder_busy = true;
    assert(!connected_start_allowed(&guard, false));
    guard.recorder_busy = false;
    guard.armed = true;
    assert(!connected_start_allowed(&guard, false));
    assert(!connected_unwired_start_allowed(&guard));
    assert(connected_start_allowed(&guard, true));
    guard.output_owned = true;
    assert(!connected_start_allowed(&guard, true));
    assert(!connected_start_allowed(NULL, false));
    assert(!connected_unwired_start_allowed(NULL));

    assert(!connected_lease_fits_new(99u, 1u));
    assert(connected_lease_fits_new(100u, 100u));
    assert(!connected_lease_fits_new(100u, 101u));
    assert(connected_lease_fits_new(30000u, 30000u));
    assert(!connected_lease_fits_new(30001u, 1u));

    assert(connected_lease_fits_existing(start, deadline, 100u, 100u));
    assert(!connected_lease_fits_existing(start, deadline, 0u, 1u));
    assert(!connected_lease_fits_existing(start, deadline, 99u, 1u));
    assert(!connected_lease_fits_existing(start, deadline, 30001u, 1u));
    assert(connected_lease_fits_existing(0u, deadline, 100u, 79u));
    assert(!connected_lease_fits_existing(0u, deadline, 100u, 80u));
    assert(!connected_lease_fits_existing(deadline, deadline, 100u, 1u));
    assert(!connected_lease_fits_existing(deadline + 1u, deadline, 100u, 1u));

    assert(!connected_lease_expired(deadline, deadline));
    assert(connected_lease_expired(deadline + 1u, deadline));
    assert(!connected_lease_expired(start, deadline));
    assert(!connected_managed_lease_expired(start, deadline));
    assert(connected_managed_lease_expired(deadline, deadline));
    assert(connected_managed_lease_expired(deadline + 1u, deadline));
    puts("connected V6.1 lease and wrap tests passed");
    return 0;
}
