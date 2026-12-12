#ifndef BOARD_A_FAULT_FI_SENSE_DAC_REPLAY_H
#define BOARD_A_FAULT_FI_SENSE_DAC_REPLAY_H

#include "fi_analog.h"

#include <stdint.h>

#define FI_SDR_MAX_SAMPLES 32u
#define FI_SDR_MAX_REPEATS 16u
#define FI_SDR_MAX_LEASE_US 30000000u

enum fi_sdr_result
{
    FI_SDR_WAIT = 0,
    FI_SDR_APPLY = 1,
    FI_SDR_RESTORE = 2,
    FI_SDR_COMPLETE = 3,
    FI_SDR_FAULT = 4,
    FI_SDR_CANCELLED = 5,
    FI_SDR_REJECTED = 6
};

enum fi_sdr_stage
{
    FI_SDR_IDLE = 0,
    FI_SDR_READY = 1,
    FI_SDR_CAPTURE = 2,
    FI_SDR_REPLAY = 3,
    FI_SDR_DONE = 4,
    FI_SDR_FAILED = 5,
    FI_SDR_STOPPED = 6
};

enum fi_sdr_fault
{
    FI_SDR_FAULT_NONE = 0,
    FI_SDR_FAULT_CONFIG = 1,
    FI_SDR_FAULT_STATE = 2,
    FI_SDR_FAULT_CLOCK = 3,
    FI_SDR_FAULT_LEASE = 4,
    FI_SDR_FAULT_SAMPLE_TIME = 5,
    FI_SDR_FAULT_SAMPLE_CODE = 6,
    FI_SDR_FAULT_SOURCE_RANGE = 7,
    FI_SDR_FAULT_OUTPUT_RANGE = 8,
    FI_SDR_FAULT_DAC_CODE = 9,
    FI_SDR_FAULT_EVENT_LATE = 10,
    FI_SDR_FAULT_EVENT_POINTER = 11,
    FI_SDR_FAULT_SAMPLE_POINTER = 12
};

/* A host supplies one signed additive shape point for each captured sample.
   A ramp, triangle, or arbitrary piecewise shape can be quantized into this
   table. Timing offset changes the delay after the final captured sample;
   output offset and gain remain in fi_analog_profile. */
struct fi_sdr_program
{
    uint32_t calibration_id;
    uint32_t sample_count;
    uint32_t sample_period_us;
    uint32_t delay_us;
    int32_t timing_offset_us;
    uint32_t repeats;
    uint32_t interval_us;
    uint32_t lease_us;
    uint32_t max_late_us;
    uint32_t dac_min_code;
    uint32_t dac_max_code;
    int32_t shape_delta_mv[FI_SDR_MAX_SAMPLES];
};

struct fi_sdr_sample
{
    uint16_t adc_code;
    uint32_t source_mv;
    uint32_t commanded_mv;
    uint32_t dac_code;
};

struct fi_sdr_observation
{
    uint64_t at_us;
    uint32_t adc_code;
};

struct fi_sdr_event
{
    uint64_t due_us;
    uint32_t dac_code;
    uint32_t source_mv;
    uint32_t commanded_mv;
    uint32_t repetition;
    uint32_t sample_index;
};

struct fi_sdr_state
{
    struct fi_analog_state analog;
    struct fi_sdr_program program;
    struct fi_sdr_sample samples[FI_SDR_MAX_SAMPLES];
    uint64_t capture_start_us;
    uint64_t last_now_us;
    uint64_t lease_deadline_us;
    uint64_t next_due_us;
    uint32_t baseline_code;
    uint32_t capture_index;
    uint32_t replay_index;
    uint32_t repetition;
    uint32_t stage;
    uint32_t fault_detail;
};

/* Caller zero-initializes state. Reprepare while capture/replay is active is
   rejected without changing the state; call cancel and disable PA4 first.
   calibration_id labels an externally reviewed calibration record, but this
   library cannot establish electrical accuracy from that label. */
enum fi_sdr_result fi_sdr_prepare(struct fi_sdr_state *state,
                                  const struct fi_analog_profile *profile,
                                  const struct fi_sdr_program *program);
enum fi_sdr_result fi_sdr_begin(struct fi_sdr_state *state, uint64_t now_us);
enum fi_sdr_result fi_sdr_feed(struct fi_sdr_state *state,
                               const struct fi_sdr_observation *observation);
/* The caller writes DAC only on APPLY or RESTORE. The final replay deadline
   returns COMPLETE without an event; disable PA4 immediately. Also disable
   on FAULT or CANCELLED. No event value is valid in those states. */
enum fi_sdr_result fi_sdr_poll(struct fi_sdr_state *state, uint64_t now_us,
                               struct fi_sdr_event *event);
enum fi_sdr_result fi_sdr_cancel(struct fi_sdr_state *state);

#endif
