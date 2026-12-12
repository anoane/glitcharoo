#include "fi_sense_dac_replay.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_SDR_MAX_SAMPLES == 32u, "replay table size changed");
_Static_assert(FI_SDR_MAX_REPEATS <= 16u, "repeat bound changed");
#endif

/* ARM source checking is freestanding and intentionally uses no libc. */
static void fi_sdr_zero(void *object, size_t byte_count)
{
    unsigned char *bytes;
    size_t index;

    bytes = (unsigned char *)object;
    for (index = 0u; index < byte_count; ++index)
    {
        bytes[index] = 0u;
    }
}

static enum fi_sdr_result fi_sdr_fail(struct fi_sdr_state *state, enum fi_sdr_fault detail)
{
    state->stage = (uint32_t)FI_SDR_FAILED;
    state->fault_detail = (uint32_t)detail;
    return FI_SDR_FAULT;
}

static uint32_t fi_sdr_dac_code(uint32_t millivolts, uint32_t vdda_mv)
{
    return (uint32_t)((((uint64_t)millivolts * 4095u) + (vdda_mv / 2u)) / vdda_mv);
}

static int fi_sdr_valid_program(const struct fi_analog_profile *profile,
                                const struct fi_sdr_program *program)
{
    uint32_t index;
    int64_t effective_delay;
    uint64_t capture_span;
    uint64_t replay_span;
    uint64_t total_span;
    uint32_t baseline_code;

    if (program->calibration_id == 0u || program->sample_count < 2u ||
        program->sample_count > FI_SDR_MAX_SAMPLES || program->sample_period_us < 1000u ||
        program->sample_period_us > 100000u || program->delay_us > 5000000u ||
        program->timing_offset_us < -5000000 || program->timing_offset_us > 5000000 ||
        program->repeats == 0u || program->repeats > FI_SDR_MAX_REPEATS ||
        program->interval_us > 5000000u || program->lease_us < 100000u ||
        program->lease_us > FI_SDR_MAX_LEASE_US || program->max_late_us == 0u ||
        program->max_late_us > 5000u || program->max_late_us >= program->sample_period_us ||
        program->dac_min_code == 0u || program->dac_min_code > program->dac_max_code ||
        program->dac_max_code >= 4095u || profile->gain_q16 == 0u || profile->delay_samples != 0u ||
        profile->slew_mv_per_sample != 0u)
    {
        return 0;
    }
    if (((program->repeats == 1u) && (program->interval_us != 0u)) ||
        ((program->repeats > 1u) && (program->interval_us < program->sample_period_us)))
    {
        return 0;
    }
    baseline_code = fi_sdr_dac_code(profile->baseline_mv, profile->vdda_mv);
    if (baseline_code < program->dac_min_code || baseline_code > program->dac_max_code)
    {
        return 0;
    }
    for (index = 0u; index < FI_SDR_MAX_SAMPLES; ++index)
    {
        if (((index < program->sample_count) && ((program->shape_delta_mv[index] < -3000) ||
                                                 (program->shape_delta_mv[index] > 3000))) ||
            ((index >= program->sample_count) && (program->shape_delta_mv[index] != 0)))
        {
            return 0;
        }
    }
    effective_delay = (int64_t)program->delay_us + program->timing_offset_us;
    if (effective_delay < 0 || effective_delay > 5000000)
    {
        return 0;
    }
    capture_span = (uint64_t)program->sample_count * program->sample_period_us;
    replay_span = ((uint64_t)program->repeats * capture_span) +
                  ((uint64_t)(program->repeats - 1u) * program->interval_us);
    total_span = capture_span + program->max_late_us + (uint64_t)effective_delay + replay_span;
    return total_span <= program->lease_us;
}

enum fi_sdr_result fi_sdr_prepare(struct fi_sdr_state *state,
                                  const struct fi_analog_profile *profile,
                                  const struct fi_sdr_program *program)
{
    struct fi_analog_state checked;

    if (state == NULL)
    {
        return FI_SDR_REJECTED;
    }
    if (state->stage == (uint32_t)FI_SDR_CAPTURE || state->stage == (uint32_t)FI_SDR_REPLAY)
    {
        return FI_SDR_REJECTED;
    }
    if (profile == NULL || program == NULL)
    {
        state->stage = (uint32_t)FI_SDR_FAILED;
        state->fault_detail = (uint32_t)FI_SDR_FAULT_CONFIG;
        return FI_SDR_REJECTED;
    }
    fi_sdr_zero(&checked, sizeof checked);
    if (fi_analog_init(&checked, profile) != FI_ANALOG_OK ||
        !fi_sdr_valid_program(profile, program))
    {
        state->stage = (uint32_t)FI_SDR_FAILED;
        state->fault_detail = (uint32_t)FI_SDR_FAULT_CONFIG;
        return FI_SDR_REJECTED;
    }
    fi_sdr_zero(state, sizeof *state);
    state->analog = checked;
    state->program = *program;
    state->baseline_code = fi_sdr_dac_code(profile->baseline_mv, profile->vdda_mv);
    state->stage = (uint32_t)FI_SDR_READY;
    return FI_SDR_WAIT;
}

enum fi_sdr_result fi_sdr_begin(struct fi_sdr_state *state, uint64_t now_us)
{
    if (state == NULL || state->stage != (uint32_t)FI_SDR_READY ||
        now_us > (~(uint64_t)0) - state->program.lease_us)
    {
        return FI_SDR_REJECTED;
    }
    fi_analog_reset(&state->analog);
    state->capture_index = 0u;
    state->replay_index = 0u;
    state->repetition = 0u;
    state->capture_start_us = now_us;
    state->last_now_us = now_us;
    state->lease_deadline_us = now_us + state->program.lease_us;
    state->next_due_us = now_us + state->program.sample_period_us;
    state->stage = (uint32_t)FI_SDR_CAPTURE;
    return FI_SDR_WAIT;
}

enum fi_sdr_result fi_sdr_feed(struct fi_sdr_state *state,
                               const struct fi_sdr_observation *observation)
{
    struct fi_analog_output analog_output;
    struct fi_sdr_sample sample;
    enum fi_analog_status analog_result;
    uint64_t expected_us;
    int64_t commanded_mv;
    int64_t effective_delay;
    uint32_t index;
    uint64_t now_us;
    uint32_t adc_code;

    if (state == NULL)
    {
        return FI_SDR_REJECTED;
    }
    if (state->stage == (uint32_t)FI_SDR_REPLAY)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_STATE);
    }
    if (state->stage != (uint32_t)FI_SDR_CAPTURE)
    {
        return FI_SDR_REJECTED;
    }
    if (observation == NULL)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_SAMPLE_POINTER);
    }
    now_us = observation->at_us;
    adc_code = observation->adc_code;
    index = state->capture_index;
    expected_us =
        state->capture_start_us + ((uint64_t)(index + 1u) * state->program.sample_period_us);
    if (now_us < state->last_now_us)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_CLOCK);
    }
    if (now_us > state->lease_deadline_us)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_LEASE);
    }
    if (now_us < expected_us || now_us - expected_us > state->program.max_late_us)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_SAMPLE_TIME);
    }
    if (adc_code > 4095u)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_SAMPLE_CODE);
    }
    analog_result = fi_analog_push(&state->analog, adc_code, &analog_output);
    if (analog_result != FI_ANALOG_OK || analog_output.valid != 1u)
    {
        return fi_sdr_fail(state, analog_result == FI_ANALOG_INPUT ? FI_SDR_FAULT_SOURCE_RANGE
                                                                   : FI_SDR_FAULT_OUTPUT_RANGE);
    }
    commanded_mv = (int64_t)analog_output.commanded_mv + state->program.shape_delta_mv[index];
    if (commanded_mv < (int64_t)state->analog.profile.output_min_mv ||
        commanded_mv > (int64_t)state->analog.profile.output_max_mv)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_OUTPUT_RANGE);
    }
    sample.adc_code = (uint16_t)adc_code;
    sample.source_mv = analog_output.source_mv;
    sample.commanded_mv = (uint32_t)commanded_mv;
    sample.dac_code = fi_sdr_dac_code(sample.commanded_mv, state->analog.profile.vdda_mv);
    if (sample.dac_code < state->program.dac_min_code ||
        sample.dac_code > state->program.dac_max_code)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_DAC_CODE);
    }
    state->samples[index] = sample;
    state->capture_index = index + 1u;
    state->last_now_us = now_us;
    if (state->capture_index == state->program.sample_count)
    {
        effective_delay = (int64_t)state->program.delay_us + state->program.timing_offset_us;
        state->next_due_us = now_us + (uint64_t)effective_delay;
        state->stage = (uint32_t)FI_SDR_REPLAY;
    }
    return FI_SDR_WAIT;
}

enum fi_sdr_result fi_sdr_poll(struct fi_sdr_state *state, uint64_t now_us,
                               struct fi_sdr_event *event)
{
    struct fi_sdr_event next;
    enum fi_sdr_result result;
    uint64_t expected_us;

    if (state == NULL)
    {
        return FI_SDR_REJECTED;
    }
    if (state->stage == (uint32_t)FI_SDR_FAILED)
    {
        return FI_SDR_FAULT;
    }
    if (state->stage == (uint32_t)FI_SDR_STOPPED)
    {
        return FI_SDR_CANCELLED;
    }
    if (state->stage == (uint32_t)FI_SDR_DONE)
    {
        return FI_SDR_COMPLETE;
    }
    if (state->stage != (uint32_t)FI_SDR_CAPTURE && state->stage != (uint32_t)FI_SDR_REPLAY)
    {
        return FI_SDR_REJECTED;
    }
    if (event == NULL)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_EVENT_POINTER);
    }
    if (now_us < state->last_now_us)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_CLOCK);
    }
    if (now_us > state->lease_deadline_us)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_LEASE);
    }
    state->last_now_us = now_us;
    if (state->stage == (uint32_t)FI_SDR_CAPTURE)
    {
        expected_us = state->capture_start_us +
                      ((uint64_t)(state->capture_index + 1u) * state->program.sample_period_us);
        return (now_us > expected_us + state->program.max_late_us)
                   ? fi_sdr_fail(state, FI_SDR_FAULT_SAMPLE_TIME)
                   : FI_SDR_WAIT;
    }
    if (now_us < state->next_due_us)
    {
        return FI_SDR_WAIT;
    }
    if (now_us - state->next_due_us > state->program.max_late_us)
    {
        return fi_sdr_fail(state, FI_SDR_FAULT_EVENT_LATE);
    }
    fi_sdr_zero(&next, sizeof next);
    next.due_us = state->next_due_us;
    next.repetition = state->repetition;
    next.sample_index = state->replay_index;
    if (state->replay_index < state->program.sample_count)
    {
        next.dac_code = state->samples[state->replay_index].dac_code;
        next.source_mv = state->samples[state->replay_index].source_mv;
        next.commanded_mv = state->samples[state->replay_index].commanded_mv;
        state->replay_index++;
        state->next_due_us += state->program.sample_period_us;
        result = FI_SDR_APPLY;
    }
    else
    {
        next.dac_code = state->baseline_code;
        next.commanded_mv = state->analog.profile.baseline_mv;
        state->repetition++;
        if (state->repetition == state->program.repeats)
        {
            state->stage = (uint32_t)FI_SDR_DONE;
            /* The caller disables PA4 on COMPLETE. No final baseline write
               may accidentally leave the DAC driven after the campaign. */
            return FI_SDR_COMPLETE;
        }
        state->replay_index = 0u;
        state->next_due_us += state->program.interval_us;
        result = FI_SDR_RESTORE;
    }
    *event = next;
    return result;
}

enum fi_sdr_result fi_sdr_cancel(struct fi_sdr_state *state)
{
    if (state == NULL)
    {
        return FI_SDR_REJECTED;
    }
    if (state->stage == (uint32_t)FI_SDR_FAILED)
    {
        return FI_SDR_FAULT;
    }
    state->stage = (uint32_t)FI_SDR_STOPPED;
    return FI_SDR_CANCELLED;
}
