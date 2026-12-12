#include "acquisition.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned assertions;
#define check(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        ++assertions;                                                                              \
        assert(x);                                                                                 \
    } while (0)
static struct acquisition_record record_for(const struct acquisition *a, unsigned channel)
{
    struct acquisition_record r = {0};
    r.channel = channel;
    r.count = (uint16_t)a->config.samples;
    r.calibration = 1500;
    r.duration_us = 50;
    r.tick_us = a->started_us;
    for (unsigned i = 0; i < r.count; ++i)
    {
        r.raw[i] = 2048;
        r.reference[i] = 1500;
    }
    return r;
}
static void finite_capture(void)
{
    static struct acquisition a;
    acquisition_init(&a);
    struct acquisition_config c = a.config;
    c.mask = 7;
    check(acquisition_configure(&a, &c));
    struct acquisition_plan p = {acq_finite, 4, 1000};
    check(acquisition_start(&a, &p, UINT32_MAX - 200000u));
    uint32_t due, frame;
    for (unsigned f = 0; f < 4u; ++f)
    {
        uint32_t now = a.started_us + f * 100000u;
        check(acquisition_due(&a, now, &frame, &due));
        check(frame == f);
        check(due == now);
        for (unsigned ch = 0; ch < 3u; ++ch)
        {
            struct acquisition_record r = record_for(&a, ch);
            r.frame = f;
            r.tick_us = now + ch * 100u;
            check(acquisition_push(&a, &r));
            check(r.raw_mean == 2048u);
            check(r.reference_mean == 1500u);
            check(r.mv == 1500u);
            check(r.logic == 2u);
            check(r.sequence == f * 3u + ch);
        }
        acquisition_finish_frame(&a, now + 300u);
        check(!acquisition_due(&a, now + 300u, &frame, &due));
    }
    check(a.state == acq_complete);
    check(!acquisition_is_complete(&a));
    for (unsigned i = 0; i < 12u; ++i)
    {
        check(acquisition_peek(&a)->sequence == i);
        acquisition_pop(&a);
    }
    check(acquisition_is_complete(&a));
    check(a.emitted == 12u);
    check(a.frames_acquired == 4u);
    check(acquisition_elapsed_us(&a, 0) == 300300u);
    check(acquisition_peek(&a) == 0);
}
static void configure_boundaries(void)
{
    static struct acquisition a;
    acquisition_init(&a);
    struct acquisition_config c = a.config;
    c.mask = 0;
    check(!acquisition_config_valid(&c));
    c.mask = 8;
    check(!acquisition_config_valid(&c));
    c.mask = 1;
    c.samples = 0;
    check(!acquisition_config_valid(&c));
    c.samples = 17;
    check(!acquisition_config_valid(&c));
    c.samples = 16;
    c.interval_ms = 10;
    check(acquisition_config_valid(&c));
    c.mask = 7;
    check(!acquisition_config_valid(&c));
    c.interval_ms = 27;
    check(acquisition_config_valid(&c));
    c.interval_ms = 10001;
    check(!acquisition_config_valid(&c));
    c.interval_ms = 100;
    c.channel[2].low_mv = 2500;
    check(!acquisition_config_valid(&c));
    c.channel[2].low_mv = 500;
    c.channel[2].high_mv = 3301;
    check(!acquisition_config_valid(&c));
    c.channel[2].high_mv = 3300;
    check(acquisition_configure(&a, &c));
    struct acquisition_plan p = {acq_stream, 0, 120000};
    check(acquisition_plan_valid(&c, &p));
    p.duration_ms = 120001;
    check(!acquisition_plan_valid(&c, &p));
    p.duration_ms = 100;
    p.frames = 1;
    check(!acquisition_plan_valid(&c, &p));
    p.mode = acq_finite;
    check(acquisition_start(&a, &p, 0));
    check(!acquisition_configure(&a, &c));
    check(!acquisition_start(&a, &p, 1));
    acquisition_stop(&a, 2, reason_cancel);
    check(a.state == acq_cancelled);
    check(!acquisition_is_complete(&a));
    check(acquisition_configure(&a, &c));
    check(acquisition_start(&a, &p, 3));
    check(a.generation == 2);
}
static void circular_buffer(void)
{
    static struct acquisition a;
    acquisition_init(&a);
    struct acquisition_plan p = {acq_stream, 0, 120000};
    check(acquisition_start(&a, &p, 0));
    for (unsigned i = 0; i < ACQ_RING_RECORDS + 3u; ++i)
    {
        struct acquisition_record r = record_for(&a, 0);
        check(acquisition_push(&a, &r) == (i < ACQ_RING_RECORDS));
    }
    check(a.dropped == 3);
    check(a.attempted == ACQ_RING_RECORDS + 3u);
    check(a.high_water == ACQ_RING_RECORDS);
    for (unsigned i = 0; i < 20u; ++i)
    {
        check(acquisition_peek(&a)->sequence == i);
        acquisition_pop(&a);
    }
    for (unsigned i = 0; i < 20u; ++i)
    {
        struct acquisition_record r = record_for(&a, 0);
        check(acquisition_push(&a, &r));
    }
    for (unsigned i = 20u; i < ACQ_RING_RECORDS; ++i)
    {
        check(acquisition_peek(&a)->sequence == i);
        acquisition_pop(&a);
    }
    check(acquisition_peek(&a)->sequence == ACQ_RING_RECORDS + 3u);
    while (a.occupancy)
    {
        acquisition_pop(&a);
    }
    acquisition_stop(&a, 500, reason_duration);
    check(!acquisition_is_complete(&a));
}
static void scheduling(void)
{
    static struct acquisition a;
    acquisition_init(&a);
    struct acquisition_plan p = {acq_finite, 4, 1000};
    check(acquisition_start(&a, &p, 0));
    uint32_t frame, due;
    check(acquisition_due(&a, 250000, &frame, &due));
    check(frame == 2);
    check(due == 200000);
    check(a.missed_frames == 2);
    acquisition_finish_frame(&a, 250100);
    check(acquisition_due(&a, 300000, &frame, &due));
    check(frame == 3);
    acquisition_finish_frame(&a, 300100);
    check(a.state == acq_complete);
    check(!acquisition_is_complete(&a));
    check(acquisition_start(&a, &p, 0));
    check(!acquisition_due(&a, 1000000, &frame, &due));
    check(a.state == acq_error);
    check(a.reason == reason_deadline);
    p.mode = acq_stream;
    p.frames = 0;
    p.duration_ms = 100;
    check(acquisition_start(&a, &p, 0));
    check(!acquisition_due(&a, 100000, &frame, &due));
    check(a.state == acq_complete);
    check(a.reason == reason_duration);
    /* A stream with zero acquired frames cannot be claimed as complete. */
    check(!a.frames_acquired);
    check(!acquisition_is_complete(&a));
    check(a.missed_frames == 1u);
}
static void integrity_and_serialization(void)
{
    static struct acquisition a;
    acquisition_init(&a);
    struct acquisition_record r = record_for(&a, 0);
    check(acquisition_record_validate(&r, &a.config));
    check(r.mv == 1500);
    r.reference[1] = 0;
    check(!acquisition_record_validate(&r, &a.config));
    r.reference[1] = 1500;
    r.raw[0] = 4096;
    check(!acquisition_record_validate(&r, &a.config));
    r.raw[0] = 2048;
    r.calibration = 4095;
    check(!acquisition_record_validate(&r, &a.config));
    r.calibration = 1500;
    r.count = 17;
    check(!acquisition_record_validate(&r, &a.config));
    r.count = 4;
    r.duration_us = 100000;
    check(!acquisition_record_validate(&r, &a.config));
    r.duration_us = 50;
    check(acquisition_record_validate(&r, &a.config));
    char line[ACQ_RECORD_LINE_CAPACITY];
    size_t n = acquisition_format_record(&r, line, sizeof line);
    check(n > 0 && n < sizeof line);
    check(line[n - 1] == '\n');
    check(strstr(line, " codes=2048,2048,2048,2048"));
    char *crc = strstr(line, " crc=");
    check(crc != 0);
    unsigned received = 0;
    check(sscanf(crc + 5, "%8x", &received) == 1);
    check(received == acquisition_crc32(line, (size_t)(crc - line)));
    check(acquisition_crc32("123456789", 9) == 0xcbf43926u);
    check(acquisition_format_record(&r, line, 16) == 0);
    uint32_t value = 123;
    check(acquisition_parse_u32("4294967295", &value) && value == UINT32_MAX);
    check(!acquisition_parse_u32("4294967296", &value));
    check(!acquisition_parse_u32("-1", &value));
    check(!acquisition_parse_u32("", &value));
    check(!acquisition_parse_u32("1x", &value));
    check(!acquisition_parse_u32(" 1", &value));
    check(!acquisition_parse_u32(0, &value));
    for (unsigned count = 1; count <= ACQ_MAX_SAMPLES; ++count)
    {
        r = (struct acquisition_record){0};
        r.capture = UINT32_MAX;
        r.sequence = UINT32_MAX;
        r.frame = UINT32_MAX;
        r.channel = 2;
        r.tick_us = UINT32_MAX;
        r.late_us = UINT32_MAX;
        r.duration_us = UINT32_MAX;
        r.count = (uint16_t)count;
        r.calibration = 4095;
        r.raw_mean = 4095;
        r.reference_mean = 4095;
        r.vdda_mv = 3600;
        r.mv = 3300;
        r.logic = 2;
        for (unsigned i = 0; i < count; ++i)
        {
            r.raw[i] = 4095;
            r.reference[i] = 4095;
        }
        n = acquisition_format_record(&r, line, sizeof line);
        check(n > 0);
        check(n <= 320u + 10u * count);
    }
}
int main(void)
{
    finite_capture();
    configure_boundaries();
    circular_buffer();
    scheduling();
    integrity_and_serialization();
    printf("monitor_v61 acquisition: %u assertions passed; simulated core only\n", assertions);
    return 0;
}
