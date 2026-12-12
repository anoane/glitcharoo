#include "fi_config.h"

#include <stddef.h>
#include <stdint.h>

static void fi_axis_words(const struct fi_sweep_axis *axis, uint32_t words[7])
{
    uint64_t first;
    uint64_t step;

    first = (uint64_t)axis->first;
    step = (uint64_t)axis->step;
    words[0] = axis->field;
    words[1] = axis->point_index;
    words[2] = axis->choices;
    words[3] = (uint32_t)first;
    words[4] = (uint32_t)(first >> 32u);
    words[5] = (uint32_t)step;
    words[6] = (uint32_t)(step >> 32u);
}

uint32_t fi_config_record_count(const struct fi_sweep *sweep)
{
    if ((sweep == NULL) || (sweep->base.point_count == 0u) ||
        (sweep->base.point_count > FI_MAX_POINTS) || (sweep->axis_count > FI_SWEEP_MAX_AXES))
    {
        return 0u;
    }
    return (sweep->axis_count > 2u ? FI_CONFIG_EXTENDED_RECORDS : FI_CONFIG_RECORDS) +
           sweep->base.point_count - 1u;
}

int fi_config_record(const struct fi_sweep *sweep, const struct fi_predicate *predicate,
                     const struct fi_campaign_options *options, const struct fi_config_meta *meta,
                     struct fi_log_record *record)
{
    uint32_t words[FI_CONFIG_MAX_RECORDS * 2u];
    uint32_t count;
    uint32_t item;
    uint32_t axis_base;
    uint32_t predicate_base;
    uint32_t point_base;
    size_t word_index;

    count = fi_config_record_count(sweep);
    if ((predicate == NULL) || (options == NULL) || (meta == NULL) || (record == NULL) ||
        (count == 0u) || (meta->index >= count) || (sweep->total == 0u) ||
        (sweep->total > FI_SWEEP_MAX_SHOTS) || (meta->vdda_mv < 1800u) || (meta->vdda_mv > 3600u) ||
        (meta->unwired > 1u) || (meta->firmware_id == 0u))
    {
        return 0;
    }
    for (item = 0u; item < (count * 2u); ++item)
    {
        words[item] = 0u;
    }
    words[0] = sweep->axis_count > 2u          ? FI_CONFIG_EXTENDED_SCHEMA_VERSION
               : sweep->base.point_count == 1u ? FI_CONFIG_SCHEMA_VERSION
                                               : FI_CONFIG_SHAPE_SCHEMA_VERSION;
    words[1] = meta->firmware_id;
    words[2] = sweep->total;
    words[3] = meta->unwired;
    words[4] = sweep->base.version;
    words[5] = sweep->base.mode;
    words[6] = sweep->base.trigger;
    words[7] = (uint32_t)sweep->base.baseline;
    words[8] = (uint32_t)sweep->base.offset_ns;
    words[9] = sweep->base.delay_ns;
    words[10] = sweep->base.period_ns;
    words[11] = sweep->base.interval_ns;
    words[12] = sweep->base.count;
    words[13] = sweep->base.lease_ns;
    words[14] = sweep->base.point_count;
    words[15] = sweep->base.points[0].at_ns;
    words[16] = (uint32_t)sweep->base.points[0].delta;
    words[17] = sweep->axis_count;
    for (item = 0u; item < sweep->axis_count; ++item)
    {
        axis_base = 18u + item * 7u;
        fi_axis_words(&sweep->axes[item], &words[axis_base]);
    }
    predicate_base = sweep->axis_count > 2u ? 74u : 32u;
    point_base = sweep->axis_count > 2u ? 82u : 40u;
    words[predicate_base] = predicate->kind;
    words[predicate_base + 1u] = predicate->mask;
    words[predicate_base + 2u] = (uint32_t)predicate->expected;
    words[predicate_base + 3u] = (uint32_t)predicate->minimum;
    words[predicate_base + 4u] = (uint32_t)predicate->maximum;
    words[predicate_base + 5u] = options->cooldown_ms;
    words[predicate_base + 6u] = options->trigger_timeout_ms;
    words[predicate_base + 7u] = meta->vdda_mv;
    for (item = 1u; item < sweep->base.point_count; ++item)
    {
        words[point_base + ((item - 1u) * 2u)] = sweep->base.points[item].at_ns;
        words[point_base + 1u + ((item - 1u) * 2u)] = (uint32_t)sweep->base.points[item].delta;
    }
    record->event = (uint32_t)FI_LOG_CONFIG;
    record->flags = meta->index;
    record->sequence = meta->sequence;
    record->attempt = 0u;
    record->uptime_ms = meta->uptime_ms;
    word_index = (size_t)meta->index * 2u;
    record->data0 = words[word_index];
    record->data1 = words[word_index + 1u];
    return 1;
}
