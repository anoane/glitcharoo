#include "fi_config.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void complete_config_round_trip(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_config_meta meta;
    struct fi_log_record record;
    struct fi_log_record decoded;
    uint8_t bytes[FI_LOG_BYTES];
    uint32_t words[FI_CONFIG_RECORDS * 2u];
    uint32_t historical_words[FI_CONFIG_RECORDS * 2u];
    uint32_t index;

    (void)memset(&sweep, 0, sizeof(sweep));
    (void)memset(&predicate, 0, sizeof(predicate));
    (void)memset(&options, 0, sizeof(options));
    sweep.total = 6u;
    sweep.axis_count = 2u;
    sweep.base.version = FI_PLAN_VERSION;
    sweep.base.mode = FI_MODE_DAC_CONTROL;
    sweep.base.trigger = FI_TRIGGER_TIMER;
    sweep.base.baseline = 1500;
    sweep.base.delay_ns = 10000000u;
    sweep.base.period_ns = 40000000u;
    sweep.base.interval_ns = 10000000u;
    sweep.base.count = 2u;
    sweep.base.lease_ns = 200000000u;
    sweep.base.point_count = 1u;
    sweep.base.points[0].delta = -200;
    sweep.axes[0].field = FI_SWEEP_POINT_DELTA;
    sweep.axes[0].first = -5;
    sweep.axes[0].step = 1000000;
    sweep.axes[0].choices = 2u;
    sweep.axes[1].field = FI_SWEEP_DELAY_NS;
    sweep.axes[1].first = 2000000000;
    sweep.axes[1].step = -1000000;
    sweep.axes[1].choices = 3u;
    predicate.kind = FI_OBS_ANALOG_RANGE;
    predicate.minimum = 1950;
    predicate.maximum = 2050;
    options.cooldown_ms = 25u;
    options.trigger_timeout_ms = 1000u;
    meta.vdda_mv = 3300u;
    meta.unwired = 1u;
    meta.firmware_id = 66u;
    meta.uptime_ms = 1234u;
    for (index = 0u; index < FI_CONFIG_RECORDS; ++index)
    {
        meta.index = index;
        meta.sequence = index + 10u;
        assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 1);
        assert(fi_log_encode(&record, bytes) == FI_LOG_OK);
        assert(fi_log_decode(bytes, &decoded) == FI_LOG_OK);
        assert(decoded.event == (uint32_t)FI_LOG_CONFIG);
        assert(decoded.flags == index);
        assert(decoded.sequence == index + 10u);
        assert(decoded.uptime_ms == 1234u);
        words[index * 2u] = decoded.data0;
        words[(index * 2u) + 1u] = decoded.data1;
    }
    assert(words[0] == FI_CONFIG_SCHEMA_VERSION);
    assert(words[1] == 66u);
    assert(words[2] == 6u);
    assert(words[3] == 1u);
    assert(words[7] == 1500u);
    assert(words[16] == (uint32_t)-200);
    assert(words[17] == 2u);
    assert(words[18] == (uint32_t)FI_SWEEP_POINT_DELTA);
    assert(words[21] == UINT32_MAX - 4u);
    assert(words[22] == UINT32_MAX);
    assert(words[23] == 1000000u);
    assert(words[24] == 0u);
    assert(words[25] == (uint32_t)FI_SWEEP_DELAY_NS);
    assert(words[28] == 2000000000u);
    assert(words[29] == 0u);
    assert(words[30] == (uint32_t)-1000000);
    assert(words[31] == UINT32_MAX);
    assert(words[35] == 1950u);
    assert(words[36] == 2050u);
    assert(words[37] == 25u);
    assert(words[38] == 1000u);
    assert(words[39] == 3300u);

    (void)memset(historical_words, 0, sizeof(historical_words));
    historical_words[0] = FI_CONFIG_SCHEMA_VERSION;
    historical_words[1] = 66u;
    historical_words[2] = 6u;
    historical_words[3] = 1u;
    historical_words[4] = FI_PLAN_VERSION;
    historical_words[5] = (uint32_t)FI_MODE_DAC_CONTROL;
    historical_words[6] = (uint32_t)FI_TRIGGER_TIMER;
    historical_words[7] = 1500u;
    historical_words[9] = 10000000u;
    historical_words[10] = 40000000u;
    historical_words[11] = 10000000u;
    historical_words[12] = 2u;
    historical_words[13] = 200000000u;
    historical_words[14] = 1u;
    historical_words[16] = (uint32_t)-200;
    historical_words[17] = 2u;
    historical_words[18] = (uint32_t)FI_SWEEP_POINT_DELTA;
    historical_words[20] = 2u;
    historical_words[21] = UINT32_MAX - 4u;
    historical_words[22] = UINT32_MAX;
    historical_words[23] = 1000000u;
    historical_words[25] = (uint32_t)FI_SWEEP_DELAY_NS;
    historical_words[27] = 3u;
    historical_words[28] = 2000000000u;
    historical_words[30] = (uint32_t)-1000000;
    historical_words[31] = UINT32_MAX;
    historical_words[32] = (uint32_t)FI_OBS_ANALOG_RANGE;
    historical_words[35] = 1950u;
    historical_words[36] = 2050u;
    historical_words[37] = 25u;
    historical_words[38] = 1000u;
    historical_words[39] = 3300u;
    assert(memcmp(words, historical_words, sizeof(words)) == 0);
}

static void rejects_incomplete_or_invalid_config(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_config_meta meta;
    struct fi_log_record record;

    (void)memset(&sweep, 0, sizeof(sweep));
    (void)memset(&predicate, 0, sizeof(predicate));
    (void)memset(&options, 0, sizeof(options));
    (void)memset(&meta, 0, sizeof(meta));
    sweep.total = 1u;
    meta.vdda_mv = 3300u;
    meta.firmware_id = 66u;
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 0);
    sweep.base.point_count = 1u;
    meta.index = FI_CONFIG_RECORDS;
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 0);
    meta.index = 0u;
    meta.unwired = 2u;
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 0);
    meta.unwired = 0u;
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 1);
    sweep.axis_count = FI_SWEEP_MAX_AXES + 1u;
    assert(fi_config_record_count(&sweep) == 0u);
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 0);
}

static void multipoint_shape_is_archived(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_config_meta meta;
    struct fi_log_record record;
    uint32_t words[FI_CONFIG_MAX_RECORDS * 2u];
    uint32_t index;

    (void)memset(&sweep, 0, sizeof(sweep));
    (void)memset(&predicate, 0, sizeof(predicate));
    (void)memset(&options, 0, sizeof(options));
    (void)memset(&meta, 0, sizeof(meta));
    sweep.total = 1u;
    sweep.base.point_count = 3u;
    sweep.base.points[0].delta = 400;
    sweep.base.points[1].at_ns = 1000000u;
    sweep.base.points[1].delta = -200;
    sweep.base.points[2].at_ns = 2000000u;
    sweep.base.points[2].delta = 50;
    meta.vdda_mv = 3300u;
    meta.firmware_id = 68u;
    assert(fi_config_record_count(&sweep) == FI_CONFIG_RECORDS + 2u);
    for (index = 0u; index < fi_config_record_count(&sweep); ++index)
    {
        meta.index = index;
        meta.sequence = index;
        assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 1);
        words[index * 2u] = record.data0;
        words[(index * 2u) + 1u] = record.data1;
    }
    assert(words[0] == FI_CONFIG_SHAPE_SCHEMA_VERSION);
    assert(words[14] == 3u);
    assert(words[16] == 400u);
    assert(words[40] == 1000000u);
    assert(words[41] == (uint32_t)-200);
    assert(words[42] == 2000000u);
    assert(words[43] == 50u);
    meta.index = fi_config_record_count(&sweep);
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 0);
    sweep.base.point_count = FI_MAX_POINTS + 1u;
    assert(fi_config_record_count(&sweep) == 0u);
}

static void eight_axis_shape_is_archived(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_config_meta meta;
    struct fi_log_record record;
    struct fi_log_record decoded;
    uint8_t bytes[FI_LOG_BYTES];
    uint32_t words[FI_CONFIG_MAX_RECORDS * 2u];
    const uint32_t fields[FI_SWEEP_MAX_AXES] = {
        (uint32_t)FI_SWEEP_BASELINE,  (uint32_t)FI_SWEEP_POINT_DELTA, (uint32_t)FI_SWEEP_DELAY_NS,
        (uint32_t)FI_SWEEP_PERIOD_NS, (uint32_t)FI_SWEEP_INTERVAL_NS, (uint32_t)FI_SWEEP_COUNT,
        (uint32_t)FI_SWEEP_LEASE_NS,  (uint32_t)FI_SWEEP_POINT_AT_NS};
    const int64_t first[FI_SWEEP_MAX_AXES] = {2048, 480, 150000000,  300000000,
                                              0,    1,   1000000000, 100000000};
    uint32_t index;
    uint32_t axis;
    uint32_t base;

    (void)memset(&sweep, 0, sizeof(sweep));
    (void)memset(&predicate, 0, sizeof(predicate));
    (void)memset(&options, 0, sizeof(options));
    (void)memset(&meta, 0, sizeof(meta));
    sweep.total = 1u;
    sweep.axis_count = FI_SWEEP_MAX_AXES;
    sweep.base.version = FI_PLAN_VERSION;
    sweep.base.mode = FI_MODE_PWM_DUTY;
    sweep.base.trigger = FI_TRIGGER_TIMER;
    sweep.base.baseline = 2048;
    sweep.base.delay_ns = 150000000u;
    sweep.base.period_ns = 300000000u;
    sweep.base.count = 1u;
    sweep.base.lease_ns = 1000000000u;
    sweep.base.point_count = 2u;
    sweep.base.points[0].delta = 480;
    sweep.base.points[1].at_ns = 100000000u;
    sweep.base.points[1].delta = 400;
    for (axis = 0u; axis < FI_SWEEP_MAX_AXES; ++axis)
    {
        sweep.axes[axis].field = fields[axis];
        sweep.axes[axis].point_index = axis == 7u ? 1u : 0u;
        sweep.axes[axis].first = first[axis];
        sweep.axes[axis].choices = 1u;
    }
    predicate.kind = FI_OBS_ANALOG_RANGE;
    predicate.mask = (uint32_t)FI_ANALOG_OUTSIDE;
    predicate.minimum = 6500;
    predicate.maximum = 7000;
    options.trigger_timeout_ms = 1000u;
    meta.vdda_mv = 3300u;
    meta.unwired = 1u;
    meta.firmware_id = 20261212u;
    meta.uptime_ms = 1234u;
    assert(fi_config_record_count(&sweep) == FI_CONFIG_EXTENDED_RECORDS + 1u);
    for (index = 0u; index < fi_config_record_count(&sweep); ++index)
    {
        meta.index = index;
        meta.sequence = index + 100u;
        assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 1);
        assert(fi_log_encode(&record, bytes) == FI_LOG_OK);
        assert(fi_log_decode(bytes, &decoded) == FI_LOG_OK);
        assert(decoded.event == (uint32_t)FI_LOG_CONFIG);
        assert(decoded.flags == index);
        assert(decoded.sequence == index + 100u);
        words[index * 2u] = decoded.data0;
        words[index * 2u + 1u] = decoded.data1;
    }
    assert(words[0] == FI_CONFIG_EXTENDED_SCHEMA_VERSION);
    assert(words[1] == 20261212u);
    assert(words[2] == 1u);
    assert(words[14] == 2u);
    assert(words[16] == 480u);
    assert(words[17] == FI_SWEEP_MAX_AXES);
    for (axis = 0u; axis < FI_SWEEP_MAX_AXES; ++axis)
    {
        base = 18u + axis * 7u;
        assert(words[base] == fields[axis]);
        assert(words[base + 1u] == (axis == 7u ? 1u : 0u));
        assert(words[base + 2u] == 1u);
        assert(words[base + 3u] == (uint32_t)first[axis]);
        assert(words[base + 4u] == (uint32_t)((uint64_t)first[axis] >> 32u));
        assert(words[base + 5u] == 0u);
        assert(words[base + 6u] == 0u);
    }
    assert(words[74] == (uint32_t)FI_OBS_ANALOG_RANGE);
    assert(words[75] == (uint32_t)FI_ANALOG_OUTSIDE);
    assert(words[77] == 6500u);
    assert(words[78] == 7000u);
    assert(words[80] == 1000u);
    assert(words[81] == 3300u);
    assert(words[82] == 100000000u);
    assert(words[83] == 400u);
    meta.index = fi_config_record_count(&sweep);
    assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 0);
}

static void extended_schema_boundaries(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_config_meta meta;
    struct fi_log_record record;
    uint32_t words[FI_CONFIG_MAX_RECORDS * 2u];
    uint32_t index;

    (void)memset(&sweep, 0, sizeof(sweep));
    (void)memset(&predicate, 0, sizeof(predicate));
    (void)memset(&options, 0, sizeof(options));
    (void)memset(&meta, 0, sizeof(meta));
    sweep.total = 1u;
    sweep.axis_count = 3u;
    sweep.base.point_count = FI_MAX_POINTS;
    sweep.base.points[FI_MAX_POINTS - 1u].at_ns = 31000000u;
    sweep.base.points[FI_MAX_POINTS - 1u].delta = -31;
    meta.vdda_mv = 3300u;
    meta.firmware_id = 1u;
    assert(fi_config_record_count(&sweep) == FI_CONFIG_MAX_RECORDS);
    for (index = 0u; index < FI_CONFIG_MAX_RECORDS; ++index)
    {
        meta.index = index;
        meta.sequence = index;
        assert(fi_config_record(&sweep, &predicate, &options, &meta, &record) == 1);
        words[index * 2u] = record.data0;
        words[index * 2u + 1u] = record.data1;
    }
    assert(words[0] == FI_CONFIG_EXTENDED_SCHEMA_VERSION);
    assert(words[17] == 3u);
    for (index = 39u; index < 74u; ++index)
    {
        assert(words[index] == 0u);
    }
    assert(words[142] == 31000000u);
    assert(words[143] == (uint32_t)-31);
}

int main(void)
{
    complete_config_round_trip();
    rejects_incomplete_or_invalid_config();
    multipoint_shape_is_archived();
    eight_axis_shape_is_archived();
    extended_schema_boundaries();
    (void)puts("fi_config C89 tests passed");
    return 0;
}
