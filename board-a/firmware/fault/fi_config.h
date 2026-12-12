#ifndef BOARD_A_FAULT_FI_CONFIG_H
#define BOARD_A_FAULT_FI_CONFIG_H

#include "fi_campaign.h"

#include <stdint.h>

#define FI_CONFIG_SCHEMA_VERSION 1u
#define FI_CONFIG_RECORDS 20u
#define FI_CONFIG_SHAPE_SCHEMA_VERSION 2u
#define FI_CONFIG_EXTENDED_SCHEMA_VERSION 3u
#define FI_CONFIG_EXTENDED_RECORDS 41u
#define FI_CONFIG_MAX_RECORDS (FI_CONFIG_EXTENDED_RECORDS + FI_MAX_POINTS - 1u)

/* A single-point configuration occupies 20 ordered FI_LOG_CONFIG records.
   A multi-point configuration uses schema 2 and appends one record for each
   additional point (at_ns, signed delta) after the same 40-word prefix.
   Each record's flags field is its zero-based index and its data0/data1
   fields are two consecutive 32-bit words. The 40 words are, in order:
   schema, firmware id, total, unwired, plan version, mode, trigger, baseline,
   offset_ns, delay_ns, period_ns, interval_ns, count, lease_ns, point_count,
   point0 at_ns, point0 delta, axis_count, axis0 field, axis0 point_index,
   axis0 choices, axis0 first low/high, axis0 step low/high, axis1 field,
   axis1 point_index, axis1 choices, axis1 first low/high, axis1 step low/high,
   predicate kind, mask, expected, minimum, maximum, cooldown_ms,
   trigger_timeout_ms, VDDA millivolts. Signed 32-bit fields retain their bit
   pattern; signed 64-bit axes are little-endian pairs. An absent axis is zero.
   For an analog predicate, mask is the comparison mode: zero is the legacy
   inside-range mode, and 1..4 select inside, outside, at least, or at most.
   The immediately following FI_LOG_CAMPAIGN record commits the configuration;
   a partial configuration without that record must never authorize a shot.

   Configurations with three through eight axes use schema 3. They retain
   words 0..17, place eight seven-word axis slots at words 18..73, place the
   predicate/options/VDDA fields at words 74..81, and append shape points
   from word 82. They occupy 41 + point_count - 1 records. Unused axis slots
   are zero. Schemas 1 and 2 retain their exact prior 40-word prefix. */
struct fi_config_meta
{
    uint32_t vdda_mv;
    uint32_t unwired;
    uint32_t firmware_id;
    uint32_t index;
    uint32_t sequence;
    uint32_t uptime_ms;
};

uint32_t fi_config_record_count(const struct fi_sweep *sweep);
int fi_config_record(const struct fi_sweep *sweep, const struct fi_predicate *predicate,
                     const struct fi_campaign_options *options, const struct fi_config_meta *meta,
                     struct fi_log_record *record);

#endif
