#include "fi_sense_dac_replay.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_analog_profile profile(void)
{
    struct fi_analog_profile result;

    (void)memset(&result, 0, sizeof result);
    result.vdda_mv = 3300u;
    result.divider_num = 2u;
    result.divider_den = 1u;
    result.source_min_mv = 0u;
    result.source_max_mv = 3300u;
    result.output_min_mv = 200u;
    result.output_max_mv = 3000u;
    result.baseline_mv = 1000u;
    result.gain_q16 = FI_ANALOG_Q16_ONE;
    return result;
}

static struct fi_sdr_program program(void)
{
    struct fi_sdr_program result;

    (void)memset(&result, 0, sizeof result);
    result.calibration_id = 17u;
    result.sample_count = 3u;
    result.sample_period_us = 10000u;
    result.delay_us = 351u;
    result.timing_offset_us = -60;
    result.repeats = 2u;
    result.interval_us = 15000u;
    result.lease_us = 200000u;
    result.max_late_us = 1000u;
    result.dac_min_code = 200u;
    result.dac_max_code = 3700u;
    result.shape_delta_mv[1] = -100;
    result.shape_delta_mv[2] = 100;
    return result;
}

static enum fi_sdr_result feed(struct fi_sdr_state *state, uint64_t now_us, uint32_t adc_code)
{
    struct fi_sdr_observation observation;

    observation.at_us = now_us;
    observation.adc_code = adc_code;
    return fi_sdr_feed(state, &observation);
}

static void identity_shape_and_repeats(void)
{
    struct fi_analog_profile analog;
    struct fi_sdr_program config;
    struct fi_sdr_state state;
    struct fi_sdr_event event;
    uint32_t first_code;
    uint32_t second_code;
    uint32_t third_code;
    uint32_t baseline_code;

    analog = profile();
    config = program();
    (void)memset(&state, 0, sizeof state);
    (void)memset(&event, 0xa5, sizeof event);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(state.stage == (uint32_t)FI_SDR_READY);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(fi_sdr_poll(&state, 9999u, &event) == FI_SDR_WAIT);
    assert(event.dac_code == 0xa5a5a5a5u);
    assert(feed(&state, 10000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 20000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 30000u, 1024u) == FI_SDR_WAIT);
    assert(state.stage == (uint32_t)FI_SDR_REPLAY);
    first_code = state.samples[0].dac_code;
    second_code = state.samples[1].dac_code;
    third_code = state.samples[2].dac_code;
    baseline_code = state.baseline_code;
    assert(state.samples[0].source_mv == state.samples[0].commanded_mv);
    assert(state.samples[1].commanded_mv + 100u == state.samples[1].source_mv);
    assert(state.samples[2].commanded_mv == state.samples[2].source_mv + 100u);
    assert(first_code > second_code && third_code > first_code);
    assert(fi_sdr_poll(&state, 30290u, &event) == FI_SDR_WAIT);
    assert(fi_sdr_poll(&state, 30291u, &event) == FI_SDR_APPLY);
    assert(event.due_us == 30291u && event.dac_code == first_code);
    assert(event.repetition == 0u && event.sample_index == 0u);
    assert(fi_sdr_poll(&state, 40291u, &event) == FI_SDR_APPLY);
    assert(event.dac_code == second_code && event.sample_index == 1u);
    assert(fi_sdr_poll(&state, 50291u, &event) == FI_SDR_APPLY);
    assert(event.dac_code == third_code && event.sample_index == 2u);
    assert(fi_sdr_poll(&state, 60291u, &event) == FI_SDR_RESTORE);
    assert(event.dac_code == baseline_code && event.repetition == 0u);
    assert(fi_sdr_poll(&state, 75291u, &event) == FI_SDR_APPLY);
    assert(event.dac_code == first_code && event.repetition == 1u);
    assert(fi_sdr_poll(&state, 85291u, &event) == FI_SDR_APPLY);
    assert(fi_sdr_poll(&state, 95291u, &event) == FI_SDR_APPLY);
    (void)memset(&event, 0xa5, sizeof event);
    assert(fi_sdr_poll(&state, 105291u, &event) == FI_SDR_COMPLETE);
    assert(event.dac_code == 0xa5a5a5a5u);
    assert(state.stage == (uint32_t)FI_SDR_DONE);
    assert(fi_sdr_poll(&state, 105292u, &event) == FI_SDR_COMPLETE);
}

static void stale_input_and_output_fail_closed(void)
{
    struct fi_analog_profile analog;
    struct fi_sdr_program config;
    struct fi_sdr_state state;
    struct fi_sdr_event event;

    analog = profile();
    config = program();
    (void)memset(&state, 0, sizeof state);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(fi_sdr_poll(&state, 11001u, &event) == FI_SDR_FAULT);
    assert(state.stage == (uint32_t)FI_SDR_FAILED);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_SAMPLE_TIME);
    assert(fi_sdr_poll(&state, 20000u, &event) == FI_SDR_FAULT);
    assert(fi_sdr_cancel(&state) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_SAMPLE_TIME);

    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(feed(&state, 10000u, 4096u) == FI_SDR_FAULT);
    assert(state.stage == (uint32_t)FI_SDR_FAILED);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_SAMPLE_CODE);

    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(feed(&state, 10000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 20000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 30000u, 1024u) == FI_SDR_WAIT);
    (void)memset(&event, 0xa5, sizeof event);
    assert(fi_sdr_poll(&state, 31292u, &event) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_EVENT_LATE);
    assert(event.dac_code == 0xa5a5a5a5u);

    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(feed(&state, 10000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 20000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 30000u, 1024u) == FI_SDR_WAIT);
    assert(fi_sdr_poll(&state, 200001u, &event) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_LEASE);
    assert(event.dac_code == 0xa5a5a5a5u);
}

static void active_reprepare_and_cancel(void)
{
    struct fi_analog_profile analog;
    struct fi_sdr_program config;
    struct fi_sdr_state state;
    struct fi_sdr_event event;

    analog = profile();
    config = program();
    (void)memset(&state, 0, sizeof state);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    assert(state.stage == (uint32_t)FI_SDR_CAPTURE);
    assert(feed(&state, 10000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 20000u, 1024u) == FI_SDR_WAIT);
    assert(feed(&state, 30000u, 1024u) == FI_SDR_WAIT);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    assert(state.stage == (uint32_t)FI_SDR_REPLAY);
    assert(fi_sdr_cancel(&state) == FI_SDR_CANCELLED);
    assert(fi_sdr_poll(&state, 30291u, &event) == FI_SDR_CANCELLED);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
}

static void reject_invalid_programs(void)
{
    struct fi_analog_profile analog;
    struct fi_sdr_program config;
    struct fi_sdr_state state;

    analog = profile();
    config = program();
    (void)memset(&state, 0, sizeof state);
    config.calibration_id = 0u;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    assert(state.stage == (uint32_t)FI_SDR_FAILED);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_CONFIG);
    config = program();
    config.timing_offset_us = -352;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    config = program();
    config.shape_delta_mv[3] = 1;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    config = program();
    config.lease_us = 100000u;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    config = program();
    config.interval_us = 1u;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    config = program();
    config.dac_max_code = 1000u;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    config = program();
    analog.delay_samples = 1u;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);

    analog = profile();
    config = program();
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    config.calibration_id = 0u;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_REJECTED);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_REJECTED);
}

static void source_and_output_bounds(void)
{
    struct fi_analog_profile analog;
    struct fi_sdr_program config;
    struct fi_sdr_state state;

    analog = profile();
    config = program();
    (void)memset(&state, 0, sizeof state);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(feed(&state, 10000u, 3000u) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_SOURCE_RANGE);

    /* V4.3's divider admits this source value, but PA4 cannot reproduce it. */
    analog = profile();
    analog.source_max_mv = 6600u;
    config = program();
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(feed(&state, 10000u, 3000u) == FI_SDR_FAULT);
    assert(state.stage == (uint32_t)FI_SDR_FAILED);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_OUTPUT_RANGE);

    analog = profile();
    config = program();
    config.shape_delta_mv[0] = 3000;
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(feed(&state, 10000u, 1024u) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_OUTPUT_RANGE);
}

static void deadline_and_null_handling(void)
{
    struct fi_analog_profile analog;
    struct fi_sdr_program config;
    struct fi_sdr_state state;
    struct fi_sdr_event event;

    analog = profile();
    config = program();
    (void)memset(&state, 0, sizeof state);
    assert(fi_sdr_prepare(NULL, &analog, &config) == FI_SDR_REJECTED);
    assert(fi_sdr_prepare(&state, NULL, &config) == FI_SDR_REJECTED);
    assert(fi_sdr_prepare(&state, &analog, NULL) == FI_SDR_REJECTED);
    assert(fi_sdr_begin(NULL, 0u) == FI_SDR_REJECTED);
    assert(feed(NULL, 0u, 0u) == FI_SDR_REJECTED);
    assert(fi_sdr_poll(NULL, 0u, &event) == FI_SDR_REJECTED);
    assert(fi_sdr_cancel(NULL) == FI_SDR_REJECTED);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, (~(uint64_t)0) - 100u) == FI_SDR_REJECTED);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(fi_sdr_feed(&state, NULL) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_SAMPLE_POINTER);
    assert(fi_sdr_prepare(&state, &analog, &config) == FI_SDR_WAIT);
    assert(fi_sdr_begin(&state, 0u) == FI_SDR_WAIT);
    assert(fi_sdr_poll(&state, 10000u, NULL) == FI_SDR_FAULT);
    assert(state.fault_detail == (uint32_t)FI_SDR_FAULT_EVENT_POINTER);
}

int main(void)
{
    identity_shape_and_repeats();
    stale_input_and_output_fail_closed();
    active_reprepare_and_cancel();
    reject_invalid_programs();
    source_and_output_bounds();
    deadline_and_null_handling();
    (void)puts("fi_sense_dac_replay C89 tests passed");
    return 0;
}
