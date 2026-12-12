#ifndef BOARD_A_FAULT_FI_CAMPAIGN_H
#define BOARD_A_FAULT_FI_CAMPAIGN_H

#include "fi_journal.h"
#include "fi_sweep.h"

#include <stdint.h>

enum fi_observation_kind
{
    FI_OBS_DIGITAL_MASK = 1,
    FI_OBS_ANALOG_RANGE = 2,
    FI_OBS_PROTOCOL_CODE = 3,
    FI_OBS_PMBUS_READBACK = 4,
    FI_OBS_RESPONSE_RULE = 5
};

/* A response-rule result is packed into one positive int32_t journal value:
   bits 0..12 baseline SENSE mV, 13..25 final SENSE mV, bit 26 rule MATCH.
   Other bits must be zero; each measurement must be <= 7200 mV. */
#define FI_RESPONSE_RESULT_MATCH_BIT (1u << 26u)
#define FI_RESPONSE_RESULT_MV_MASK 0x1fffu

/* For an analog predicate, mask selects the comparison. Zero preserves
   historical inside-range configuration records. Digital predicates continue
   to use mask as a bit mask. */
enum fi_analog_predicate_mode
{
    FI_ANALOG_INSIDE = 1,
    FI_ANALOG_OUTSIDE = 2,
    FI_ANALOG_AT_LEAST = 3,
    FI_ANALOG_AT_MOST = 4
};

enum fi_campaign_state
{
    FI_CAMPAIGN_IDLE = 0,
    FI_CAMPAIGN_WAIT = 1,
    FI_CAMPAIGN_ACTIVE = 2,
    FI_CAMPAIGN_SUCCESS = 3,
    FI_CAMPAIGN_EXHAUSTED = 4,
    FI_CAMPAIGN_CANCELLED = 5,
    FI_CAMPAIGN_FAULT = 6
};

enum fi_campaign_error
{
    FI_CAMPAIGN_OK = 0,
    FI_CAMPAIGN_BAD_ARGUMENT = 1,
    FI_CAMPAIGN_BAD_PLAN = 2,
    FI_CAMPAIGN_NO_LOG_SPACE = 3,
    FI_CAMPAIGN_UNSAFE = 4,
    FI_CAMPAIGN_LOG_ERROR = 5,
    FI_CAMPAIGN_BACKEND_ERROR = 6
};

/* Optional backend detail in FI_LOG_ATTEMPT_ABORT.data1. Zero preserves
   historical records. The generic campaign never interprets these codes. */
enum fi_campaign_backend_detail
{
    FI_BACKEND_DETAIL_NONE = 0,
    FI_BACKEND_DETAIL_MATCH_STALE = 1,
    FI_BACKEND_DETAIL_PREPARE = 2,
    FI_BACKEND_DETAIL_OUTPUT_GUARD = 3,
    FI_BACKEND_DETAIL_TIMER_START = 4,
    FI_BACKEND_DETAIL_TIMER_FAULT = 5,
    FI_BACKEND_DETAIL_OUTPUT_STILL_ON = 6,
    FI_BACKEND_DETAIL_MATCH_INVALID = 7
};
#define FI_BACKEND_DETAIL_MAX 7u

struct fi_observation
{
    uint32_t kind;
    uint32_t valid;
    int32_t value;
};

struct fi_predicate
{
    uint32_t kind;
    uint32_t mask; /* Digital bits or analog comparison mode (legacy zero is inside). */
    int32_t expected;
    int32_t minimum;
    int32_t maximum;
};

struct fi_campaign_options
{
    uint32_t cooldown_ms;
    uint32_t trigger_timeout_ms;
    uint32_t journal_free_slots;
    uint32_t initial_sequence;
};

/* All callbacks run in the control loop. The backend owns precise trigger and
   waveform timing; poll may never perform a shot by software busy waiting. */
struct fi_campaign_io
{
    void (*safe)(void *context);
    int (*safe_confirm)(void *context);
    int (*append)(void *context, const struct fi_log_record *record);
    int (*start)(void *context, const struct fi_plan *plan, uint32_t attempt);
    int (*poll)(void *context, struct fi_observation *observation);
};

/* Optional source for campaigns whose point count or shape changes across
   candidates. get must be pure, bounded and deterministic while the campaign
   is admitted/running. It must not drive hardware or mutate its source.
   Init checks every candidate; each selected plan is checked again before
   its attempt log and start callback. Caller-owned fingerprints hold one
   canonical 64-bit digest per candidate and must have capacity >= total.
   The caller owns source_context and fingerprints for the entire run and
   must not modify either without cancelling and reinitializing. */
struct fi_campaign_plan_provider
{
    void *source_context;
    int (*get)(void *source_context, uint32_t index, struct fi_plan *plan);
    struct fi_capability capability;
    uint32_t total;
    uint64_t *fingerprints;
    uint32_t fingerprint_capacity;
};

/* Zero-initialize storage before the first API call. Reinitialization while
   WAIT or ACTIVE returns UNSAFE and leaves the running campaign untouched. */
struct fi_campaign
{
    struct fi_sweep sweep;
    struct fi_campaign_plan_provider provider;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    void *context;
    struct fi_plan active_plan;
    uint32_t state;
    uint32_t error;
    uint32_t attempt;
    uint32_t sequence;
    uint32_t active_since_ms;
    uint32_t wait_since_ms;
    uint32_t active_limit_ms;
    uint32_t backend_detail;
    uint32_t provider_mode;
    uint32_t provider_trigger;
    uint32_t initialized;
};

enum fi_campaign_error fi_campaign_init(struct fi_campaign *campaign, const struct fi_sweep *sweep,
                                        const struct fi_predicate *predicate,
                                        const struct fi_campaign_options *options,
                                        const struct fi_campaign_io *io, void *context);
/* Source-only dynamic plan path. The provider returns exactly 1 on success;
   any other result is failure. No call to io.start is made for a failed or
   invalid candidate. One campaign/terminal and two records per attempt are
   reserved. A connected binding must reserve configuration records too. */
enum fi_campaign_error fi_campaign_init_provider(struct fi_campaign *campaign,
                                                 const struct fi_campaign_plan_provider *provider,
                                                 const struct fi_predicate *predicate,
                                                 const struct fi_campaign_options *options,
                                                 const struct fi_campaign_io *io, void *context);
enum fi_campaign_error fi_campaign_begin(struct fi_campaign *campaign, uint32_t now_ms);
enum fi_campaign_error fi_campaign_poll(struct fi_campaign *campaign, uint32_t now_ms);
enum fi_campaign_error fi_campaign_cancel(struct fi_campaign *campaign, uint32_t now_ms);
/* The active backend may set a bounded reason before returning failure.
   It is reset before each new attempt; the abort record carries it. */
int fi_campaign_set_backend_detail(struct fi_campaign *campaign, uint32_t detail);

#endif
