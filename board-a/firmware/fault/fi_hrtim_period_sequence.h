#ifndef BOARD_A_FAULT_FI_HRTIM_PERIOD_SEQUENCE_H
#define BOARD_A_FAULT_FI_HRTIM_PERIOD_SEQUENCE_H

#include <stdint.h>

#define FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS 32u
#define FI_HRTIM_PERIOD_SEQUENCE_MIN_PER 256u
#define FI_HRTIM_PERIOD_SEQUENCE_MAX_PER 65503u
#define FI_HRTIM_PERIOD_SEQUENCE_MARGIN 96u
#define FI_HRTIM_PERIOD_SEQUENCE_CODE_MAX 4095u
#define FI_HRTIM_PERIOD_SEQUENCE_MAX_LEASE_MS 30000u

/* end_period is exclusive. All boundaries are relative to the first carrier
   period, indexed zero. The first step begins at period zero. */
struct fi_hrtim_period_step
{
    uint32_t start_period;
    uint32_t end_period;
    uint32_t duty_code;
};

struct fi_hrtim_period_plan
{
    uint32_t carrier_period;
    uint32_t compare_limit_low;
    uint32_t compare_limit_high;
    uint32_t minimum_code;
    uint32_t maximum_code;
    uint32_t background_code;
    uint32_t post_code;
    uint32_t lease_periods;
    uint32_t step_count;
    struct fi_hrtim_period_step steps[FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS];
};

enum fi_hrtim_period_sequence_state
{
    FI_HRTIM_PERIOD_EMPTY = 0,
    FI_HRTIM_PERIOD_READY = 1,
    FI_HRTIM_PERIOD_ACTIVE = 2,
    FI_HRTIM_PERIOD_DONE = 3,
    FI_HRTIM_PERIOD_CANCELLED = 4,
    FI_HRTIM_PERIOD_FAULT = 5
};

enum fi_hrtim_period_sequence_result
{
    FI_HRTIM_PERIOD_REFUSED = 0,
    FI_HRTIM_PERIOD_STARTED = 1,
    FI_HRTIM_PERIOD_WAIT = 2,
    FI_HRTIM_PERIOD_TRANSITION = 3,
    FI_HRTIM_PERIOD_FINISHED = 4,
    FI_HRTIM_PERIOD_STOPPED = 5,
    FI_HRTIM_PERIOD_MISSED = 6
};

struct fi_hrtim_period_transition
{
    uint32_t at_period;
    uint32_t duty_code;
    uint32_t compare;
    uint32_t disable_output;
};

struct fi_hrtim_period_sequence
{
    struct fi_hrtim_period_plan plan;
    uint32_t step_compares[FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS];
    uint32_t post_compare;
    uint32_t next_step;
    uint32_t last_observed_period;
    enum fi_hrtim_period_sequence_state state;
};

/* Matches the connected Board A 12-bit duty-code mapping. This is a logic
   pulse width, never a calibrated voltage or a target rail command. */
int fi_hrtim_period_compare(const struct fi_hrtim_period_plan *plan, uint32_t duty_code,
                            uint32_t *compare);

/* Host start_period/end_period/duty_code fields map directly to each step;
   lease_periods is an additional Board A limit beyond the final end_period.
   Zero-initialize before first prepare. A plan must fit the Board A
   HRTIM register envelope and at most 30 s at nominal 5.44 GHz resolution.
   This is a source model; it does not bind or operate HRTIM DMA. */
int fi_hrtim_period_sequence_prepare(struct fi_hrtim_period_sequence *sequence,
                                     const struct fi_hrtim_period_plan *plan);

/* A future DMA binder must preload STARTED before the first period and each
   later compare before its due boundary. poll validates the observed result;
   calling poll at a boundary is not itself a timely preload mechanism.
   Disable output on any terminal result. Foreground polling cannot service
   carrier-rate boundaries. */
enum fi_hrtim_period_sequence_result
fi_hrtim_period_sequence_start(struct fi_hrtim_period_sequence *sequence,
                               struct fi_hrtim_period_transition *transition);
int fi_hrtim_period_sequence_next_due(const struct fi_hrtim_period_sequence *sequence,
                                      uint32_t *due_period);
enum fi_hrtim_period_sequence_result
fi_hrtim_period_sequence_poll(struct fi_hrtim_period_sequence *sequence, uint32_t observed_period,
                              struct fi_hrtim_period_transition *transition);
enum fi_hrtim_period_sequence_result
fi_hrtim_period_sequence_cancel(struct fi_hrtim_period_sequence *sequence, uint32_t observed_period,
                                struct fi_hrtim_period_transition *transition);

#endif
