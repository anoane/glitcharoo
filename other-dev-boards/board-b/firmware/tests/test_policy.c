#include "b_lease.h"
#include "b_mode.h"
#include "b_output.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static struct b_source_state passive(void)
{
    struct b_source_state state = {1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u};
    return state;
}

static void test_mutually_exclusive_pins(void)
{
    struct b_source_state state = passive();
    assert(b_source_is_passive(&state));
    assert(!b_source_is_driving(&state));
    state.dac_s_off = 0u; /* PA4 DAC S cannot also be SENSE ADC input. */
    assert(!b_source_is_passive(&state));
    assert(b_source_is_driving(&state));
    state = passive();
    state.dac_g_off = 0u;
    assert(!b_source_is_passive(&state));
    state = passive();
    state.gpu_pin_analog = 0u;
    assert(!b_source_is_passive(&state));
    state = passive();
    state.edge_capture_off = 0u; /* TIM2 belongs to the V3 edge counter. */
    assert(!b_source_is_passive(&state));
    assert(!b_source_is_driving(&state));
    state = passive();
    state.adc_log_off = 0u;
    assert(!b_source_is_passive(&state));
    assert(!b_source_is_driving(&state));
    assert(!b_source_is_passive(0));
}

static void test_acquisition_blocks_source_until_terminal(void)
{
    assert(!b_acquisition_blocks_source(0, 0));
    assert(b_acquisition_blocks_source(1, 1));
    assert(b_acquisition_blocks_source(0, 1));
    assert(!b_acquisition_blocks_source(0, 0));
}

static void test_source_command_classification(void)
{
    const char *gpu_on[] = {"GPU", "OUT", "1"};
    const char *gpu_z[] = {"GPU", "OUT", "Z"};
    const char *gpu_gap[] = {"GPU", "GAP", "1000", "0"};
    const char *gpu_blip[] = {"GPU", "BLIP", "L", "200"};
    const char *dac_s[] = {"DAC", "S", "800"};
    const char *dac_g[] = {"DAC", "G", "800"};
    const char *dac_off[] = {"DAC", "S", "OFF"};
    const char *dac_mod[] = {"DAC", "S", "MOD", "TRI", "100", "900", "100"};
    const char *dac_mod_off[] = {"DAC", "S", "MOD", "OFF"};
    const char *sweep[] = {"SWEEP", "S", "0", "1000", "100", "1"};
    const char *lat[] = {"LAT", "R", "1", "20000"};
    const char *period[] = {"GPU", "PER", "8059"};
    assert(b_command_requires_source_lease(gpu_on, 3));
    assert(!b_command_requires_source_lease(gpu_z, 3));
    assert(b_command_requires_source_lease(gpu_gap, 4));
    assert(b_command_requires_source_lease(gpu_blip, 4));
    assert(b_command_requires_source_lease(dac_s, 3));
    assert(b_command_requires_source_lease(dac_g, 3));
    assert(!b_command_requires_source_lease(dac_off, 3));
    assert(b_command_requires_source_lease(dac_mod, 7));
    assert(!b_command_requires_source_lease(dac_mod_off, 4));
    assert(b_command_requires_source_lease(sweep, 6));
    assert(b_command_requires_source_lease(lat, 4));
    assert(!b_command_requires_source_lease(period, 3));
}

static void test_lease_deadline_and_wrap(void)
{
    struct b_source_lease lease = {0u, 0u, 0u};
    assert(b_lease_live(&lease, 100u)); /* V2-compatible default. */
    assert(!b_lease_configure(&lease, 100u, 99u));
    assert(!b_lease_configure(&lease, 100u, 30001u));
    assert(b_lease_configure(&lease, UINT32_MAX - 50u, 100u));
    assert(b_lease_live(&lease, UINT32_MAX - 50u));
    assert(b_lease_live(&lease, 48u));
    assert(!b_lease_live(&lease, 49u));
    assert(b_lease_expire(&lease, 49u));
    assert(!b_lease_expire(&lease, 50u));
    assert(!b_lease_live(&lease, 50u));
    assert(b_lease_configure(&lease, 60u, 30000u));
    assert(b_lease_live(&lease, 60u));
    assert(b_lease_configure(&lease, 61u, 0u));
    assert(!b_lease_live(&lease, 61u));
}

/* A blocking command checks the same policy before each physical write. */
static void test_blocking_command_expiry(void)
{
    struct b_source_lease lease = {0u, 0u, 0u};
    uint32_t now;
    int driven = 0;
    assert(b_lease_configure(&lease, 1000u, 100u));
    for (now = 1000u; now <= 1100u; now += 10u)
    {
        if (b_lease_expire(&lease, now))
        {
            driven = 0; /* ISR source_off equivalent. */
        }
        if (b_lease_live(&lease, now))
        {
            driven = 1; /* SWEEP step, GPU BLIP/GAP, or DAC update. */
        }
        assert(now < 1100u || !driven);
    }
    assert(!b_lease_live(&lease, 1101u));
}

static void test_output_cut_and_gap_expiry(void)
{
    struct b_source_lease lease = {0u, 0u, 0u};
    uint32_t disable = 0u;
    uint32_t dac_control = 3u;
    uint32_t gpio_mode = 0u;
    uint32_t restored_preload = 0u;
    uint32_t now;
    int lost = 0;
    assert(b_lease_configure(&lease, 1000u, 100u));
    for (now = 1000u; now <= 1100u; now += 10u)
    {
        if (b_lease_expire(&lease, now))
        {
            b_output_cut(&disable, &dac_control, &gpio_mode, 0x100u, 3u);
        }
        if (!b_lease_live(&lease, now))
        {
            lost = 1;
            break;
        }
    }
    if (!lost && b_lease_live(&lease, now))
    {
        restored_preload = 0x42u;
    }
    assert(lost && restored_preload == 0u);
    assert(disable == 0x100u);
    assert(dac_control == 0u);
    assert(((gpio_mode >> 8u) & 3u) == 3u);  /* PA4 analog */
    assert(((gpio_mode >> 10u) & 3u) == 3u); /* PA5 analog */
    assert(((gpio_mode >> 16u) & 3u) == 3u); /* PA8 analog */
}

int main(void)
{
    test_mutually_exclusive_pins();
    test_acquisition_blocks_source_until_terminal();
    test_source_command_classification();
    test_lease_deadline_and_wrap();
    test_blocking_command_expiry();
    test_output_cut_and_gap_expiry();
    puts("connected B policy: pass");
    return 0;
}
