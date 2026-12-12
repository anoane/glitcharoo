#ifndef BOARD_A_FAULT_FI_ADAPTIVE_H
#define BOARD_A_FAULT_FI_ADAPTIVE_H

#include "fi_campaign.h"
#include "fi_response_rules.h"
#include "fi_trigger_rules.h"
#include "fi_us_schedule.h"

#include <stdint.h>

/* A control-loop coordinator. The backend owns electrical timing, gating,
   sampling and the safe output state. No callback may busy-wait for an
   action or target response. All sample clocks are milliseconds; action
   plans and executor deadlines remain nanoseconds. */
enum fi_adaptive_phase
{
    FI_ADAPTIVE_IDLE = 0,
    FI_ADAPTIVE_TRIGGER = 1,
    FI_ADAPTIVE_ACTION = 2,
    FI_ADAPTIVE_RESPONSE = 3
};

struct fi_adaptive_config
{
    struct fi_sweep sweep;
    struct fi_trigger_rule_spec trigger;
    struct fi_response_spec response;
    uint32_t trigger_sample_period_ms;
    uint32_t trigger_timeout_ms;
    uint32_t response_sample_period_ms;
    uint32_t max_lateness_ns;
    uint32_t cooldown_ms;
    uint32_t journal_free_slots;
    uint32_t initial_sequence;
};

/* A sample callback returns 1 for a new observation, 0 for no observation,
   and -1 for hardware or freshness failure. action_poll returns 1 only
   after the complete waveform has ended; safe_confirm independently checks
   that the output is off. */
struct fi_adaptive_io
{
    void (*safe)(void *context);
    int (*safe_confirm)(void *context);
    int (*append)(void *context, const struct fi_log_record *record);
    int (*trigger_sample)(void *context, struct fi_trigger_rule_sample *sample);
    int (*action_start)(void *context, const struct fi_plan *plan, uint32_t attempt);
    int (*action_poll)(void *context);
    uint32_t (*clock_ms)(void *context);
    int (*response_sample)(void *context, struct fi_response_sample *sample);
};

struct fi_adaptive
{
    struct fi_campaign campaign;
    struct fi_trigger_rule_state trigger_state;
    struct fi_response_state response_state;
    struct fi_us_schedule validation_schedule;
    struct fi_trigger_rule_spec trigger;
    struct fi_response_spec response;
    struct fi_adaptive_io io;
    void *context;
    struct fi_response_baseline baseline;
    uint32_t trigger_timeout_ms;
    uint32_t max_lateness_ns;
    uint32_t now_ms;
    uint32_t trigger_armed_ms;
    uint32_t action_started_ms;
    uint32_t action_lease_ms;
    uint32_t response_armed_ms;
    uint32_t phase;
    uint32_t initialized;
};

/* Zero-initialize adaptive before its first init. Reinitializing while a
   campaign is waiting or active is rejected without changing its state. */
enum fi_campaign_error fi_adaptive_init(struct fi_adaptive *adaptive,
                                        const struct fi_adaptive_config *config,
                                        const struct fi_adaptive_io *io, void *context);
enum fi_campaign_error fi_adaptive_begin(struct fi_adaptive *adaptive, uint32_t now_ms);
enum fi_campaign_error fi_adaptive_poll(struct fi_adaptive *adaptive, uint32_t now_ms);
enum fi_campaign_error fi_adaptive_cancel(struct fi_adaptive *adaptive, uint32_t now_ms);

#endif
