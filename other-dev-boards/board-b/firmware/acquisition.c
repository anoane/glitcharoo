#include "acquisition.h"
/* Freestanding target: the shared board runtime provides memset. */
void *memset(void *destination, int value, size_t length);

static uint32_t count_channels(uint32_t mask)
{
    uint32_t n = 0;
    unsigned i;
    for (i = 0; i < ACQ_CHANNELS; ++i)
    {
        n += (mask >> i) & 1u;
    }
    return n;
}
void acquisition_init(struct acquisition *a)
{
    unsigned i;
    memset(a, 0, sizeof(*a));
    a->config.mask = 1u;
    a->config.interval_ms = 100u;
    a->config.samples = 4u;
    for (i = 0; i < ACQ_CHANNELS; ++i)
    {
        a->config.channel[i].low_mv = 500u;
        a->config.channel[i].high_mv = 2500u;
    }
}
uint32_t acquisition_wire_bytes(const struct acquisition_config *c)
{
    if (!c || c->samples > ACQ_MAX_SAMPLES || !c->mask || c->mask >= 1u << ACQ_CHANNELS)
    {
        return 0;
    }
    /* Conservative upper bound: fields, counters, CRC, newline and two code arrays. */
    return count_channels(c->mask) * (320u + 10u * c->samples);
}
bool acquisition_config_valid(const struct acquisition_config *c)
{
    unsigned i;
    if (!c || !c->mask || c->mask >= 1u << ACQ_CHANNELS || c->samples < 1u ||
        c->samples > ACQ_MAX_SAMPLES || c->interval_ms < ACQ_MIN_INTERVAL_MS ||
        c->interval_ms > ACQ_MAX_INTERVAL_MS)
    {
        return false;
    }
    for (i = 0; i < ACQ_CHANNELS; ++i)
    {
        if (c->channel[i].low_mv >= c->channel[i].high_mv ||
            c->channel[i].high_mv > ACQ_MAX_INPUT_MV)
        {
            return false;
        }
    }
    return acquisition_wire_bytes(c) * 1000u <= ACQ_WIRE_BYTES_PER_SECOND * c->interval_ms;
}
bool acquisition_plan_valid(const struct acquisition_config *c, const struct acquisition_plan *p)
{
    if (!acquisition_config_valid(c) || !p || p->duration_ms < c->interval_ms ||
        p->duration_ms > ACQ_MAX_DURATION_MS)
    {
        return false;
    }
    if (p->mode == acq_stream)
    {
        return p->frames == 0u;
    }
    if (p->mode != acq_finite || p->frames < 1u || p->frames > ACQ_MAX_FRAMES)
    {
        return false;
    }
    return p->frames <= p->duration_ms / c->interval_ms;
}
bool acquisition_configure(struct acquisition *a, const struct acquisition_config *c)
{
    if (!a || a->state == acq_running || a->occupancy || !acquisition_config_valid(c))
    {
        return false;
    }
    a->config = *c;
    return true;
}
bool acquisition_start(struct acquisition *a, const struct acquisition_plan *p, uint32_t now_us)
{
    struct acquisition_config c;
    uint32_t generation;
    if (!a || a->state == acq_running || a->occupancy || !acquisition_plan_valid(&a->config, p))
    {
        return false;
    }
    c = a->config;
    generation = a->generation == UINT32_MAX ? 1u : a->generation + 1u;
    acquisition_init(a);
    a->config = c;
    a->plan = *p;
    a->generation = generation;
    a->state = acq_running;
    a->started_us = now_us;
    a->next_due_us = now_us;
    return true;
}
void acquisition_stop(struct acquisition *a, uint32_t now_us, enum acquisition_reason reason)
{
    if (!a || a->state != acq_running)
    {
        return;
    }
    a->finished_us = now_us;
    a->reason = reason;
    if (reason == reason_count || reason == reason_duration)
    {
        a->state = acq_complete;
    }
    else if (reason == reason_cancel)
    {
        a->state = acq_cancelled;
    }
    else
    {
        a->state = acq_error;
    }
}
bool acquisition_due(struct acquisition *a, uint32_t now_us, uint32_t *frame, uint32_t *due_us)
{
    uint32_t interval;
    uint32_t late;
    if (!a || !frame || !due_us || a->state != acq_running)
    {
        return false;
    }
    if (now_us - a->started_us >= a->plan.duration_ms * 1000u)
    {
        if (a->plan.mode == acq_stream)
        {
            uint32_t end = a->started_us + a->plan.duration_ms * 1000u;
            if ((int32_t)(end - a->next_due_us) > 0)
            {
                uint32_t step = a->config.interval_ms * 1000u;
                a->missed_frames += (end - a->next_due_us + step - 1u) / step;
            }
        }
        acquisition_stop(a, now_us, a->plan.mode == acq_stream ? reason_duration : reason_deadline);
        return false;
    }
    if ((int32_t)(now_us - a->next_due_us) < 0)
    {
        return false;
    }
    interval = a->config.interval_ms * 1000u;
    late = now_us - a->next_due_us;
    if (late >= interval)
    {
        uint32_t skipped = late / interval;
        a->missed_frames += skipped;
        a->next_frame += skipped;
        a->next_due_us += skipped * interval;
    }
    if (a->plan.mode == acq_finite && a->next_frame >= a->plan.frames)
    {
        acquisition_stop(a, now_us, reason_deadline);
        return false;
    }
    *frame = a->next_frame++;
    *due_us = a->next_due_us;
    a->next_due_us += interval;
    return true;
}
void acquisition_finish_frame(struct acquisition *a, uint32_t now_us)
{
    if (!a || a->state != acq_running)
    {
        return;
    }
    ++a->frames_acquired;
    if (now_us - a->started_us >= a->plan.duration_ms * 1000u)
    {
        acquisition_stop(a, now_us, reason_deadline);
        return;
    }
    if (a->plan.mode == acq_finite && a->next_frame >= a->plan.frames)
    {
        acquisition_stop(a, now_us, reason_count);
    }
}
bool acquisition_record_validate(struct acquisition_record *r, const struct acquisition_config *c)
{
    uint32_t signal = 0;
    uint32_t reference = 0;
    uint32_t vdda;
    unsigned i;
    if (!r || !acquisition_config_valid(c) || r->channel >= ACQ_CHANNELS ||
        !(c->mask & (1u << r->channel)) || r->count != c->samples || !r->calibration ||
        r->calibration > ACQ_ADC_MAX || r->duration_us >= c->interval_ms * 1000u)
    {
        return false;
    }
    for (i = 0; i < r->count; ++i)
    {
        if (r->raw[i] > ACQ_ADC_MAX || !r->reference[i] || r->reference[i] > ACQ_ADC_MAX)
        {
            return false;
        }
        signal += r->raw[i];
        reference += r->reference[i];
    }
    r->raw_mean = (uint16_t)((signal + r->count / 2u) / r->count);
    r->reference_mean = (uint16_t)((reference + r->count / 2u) / r->count);
    vdda = (ACQ_CALIBRATION_MV * r->calibration + r->reference_mean / 2u) / r->reference_mean;
    if (vdda < ACQ_MIN_VDDA_MV || vdda > ACQ_MAX_VDDA_MV)
    {
        return false;
    }
    r->vdda_mv = (uint16_t)vdda;
    r->mv = (uint16_t)((r->raw_mean * vdda + ACQ_ADC_MAX / 2u) / ACQ_ADC_MAX);
    if (r->mv > ACQ_MAX_INPUT_MV)
    {
        return false;
    }
    r->logic = r->mv < c->channel[r->channel].low_mv
                   ? 0u
                   : (r->mv > c->channel[r->channel].high_mv ? 1u : 2u);
    return true;
}
bool acquisition_push(struct acquisition *a, struct acquisition_record *r)
{
    if (!a || a->state != acq_running || !acquisition_record_validate(r, &a->config))
    {
        return false;
    }
    r->capture = a->generation;
    r->sequence = a->attempted++;
    if (r->late_us > a->maximum_late_us)
    {
        a->maximum_late_us = r->late_us;
    }
    if (r->duration_us > a->maximum_aperture_us)
    {
        a->maximum_aperture_us = r->duration_us;
    }
    if (a->occupancy == ACQ_RING_RECORDS)
    {
        ++a->dropped;
        return false;
    }
    a->ring[a->head] = *r;
    a->head = (a->head + 1u) % ACQ_RING_RECORDS;
    ++a->occupancy;
    if (a->occupancy > a->high_water)
    {
        a->high_water = a->occupancy;
    }
    return true;
}
const struct acquisition_record *acquisition_peek(const struct acquisition *a)
{
    return a && a->occupancy ? &a->ring[a->tail] : 0;
}
void acquisition_pop(struct acquisition *a)
{
    if (!a || !a->occupancy)
    {
        return;
    }
    a->tail = (a->tail + 1u) % ACQ_RING_RECORDS;
    --a->occupancy;
    ++a->emitted;
}
bool acquisition_is_complete(const struct acquisition *a)
{
    if (!a || a->state != acq_complete || !a->frames_acquired || a->dropped || a->missed_frames ||
        a->occupancy || a->attempted != a->emitted ||
        a->attempted != a->frames_acquired * count_channels(a->config.mask))
    {
        return false;
    }
    return a->plan.mode == acq_stream || a->frames_acquired == a->plan.frames;
}
uint32_t acquisition_elapsed_us(const struct acquisition *a, uint32_t now_us)
{
    if (!a || a->state == acq_idle)
    {
        return 0;
    }
    return (a->state == acq_running ? now_us : a->finished_us) - a->started_us;
}
uint32_t acquisition_crc32(const void *data, size_t length)
{
    const uint8_t *p = data;
    uint32_t crc = UINT32_C(0xffffffff);
    size_t i;
    unsigned j;
    for (i = 0; i < length; ++i)
    {
        crc ^= p[i];
        for (j = 0; j < 8u; ++j)
        {
            crc = (crc >> 1u) ^ ((0u - (crc & 1u)) & UINT32_C(0xedb88320));
        }
    }
    return ~crc;
}
struct writer
{
    char *p;
    size_t length, capacity;
    bool ok;
};
static void character(struct writer *w, char c)
{
    if (w->length + 1u >= w->capacity)
    {
        w->ok = false;
        return;
    }
    w->p[w->length++] = c;
}
static void string(struct writer *w, const char *s)
{
    while (*s)
    {
        character(w, *s++);
    }
}
static void number(struct writer *w, uint32_t v)
{
    char buf[10];
    unsigned n = 0;
    do
    {
        buf[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
    {
        character(w, buf[--n]);
    }
}
static void field(struct writer *w, const char *key, uint32_t v)
{
    character(w, ' ');
    string(w, key);
    character(w, '=');
    number(w, v);
}
size_t acquisition_format_record(const struct acquisition_record *r, char *out, size_t capacity)
{
    struct writer w;
    uint32_t crc;
    unsigned i;
    static const char hex[] = "0123456789abcdef";
    if (!r || !out || r->count < 1u || r->count > ACQ_MAX_SAMPLES)
    {
        return 0;
    }
    w.p = out;
    w.length = 0u;
    w.capacity = capacity;
    w.ok = true;
    string(&w, "R");
    field(&w, "capture", r->capture);
    field(&w, "seq", r->sequence);
    field(&w, "frame", r->frame);
    field(&w, "channel", r->channel);
    field(&w, "tick_us", r->tick_us);
    field(&w, "raw", r->raw_mean);
    field(&w, "ref", r->reference_mean);
    field(&w, "cal", r->calibration);
    field(&w, "vdda_mv", r->vdda_mv);
    field(&w, "mv", r->mv);
    field(&w, "bits", r->logic);
    field(&w, "samples", r->count);
    string(&w, " codes=");
    for (i = 0; i < r->count; ++i)
    {
        if (i)
        {
            character(&w, ',');
        }
        number(&w, r->raw[i]);
    }
    string(&w, " refs=");
    for (i = 0; i < r->count; ++i)
    {
        if (i)
        {
            character(&w, ',');
        }
        number(&w, r->reference[i]);
    }
    field(&w, "late_us", r->late_us);
    field(&w, "duration_us", r->duration_us);
    if (!w.ok)
    {
        return 0;
    }
    crc = acquisition_crc32(out, w.length);
    string(&w, " crc=");
    for (i = 0; i < 8u; ++i)
    {
        character(&w, hex[(crc >> (28u - i * 4u)) & 15u]);
    }
    character(&w, '\n');
    if (!w.ok)
    {
        return 0;
    }
    out[w.length] = 0;
    return w.length;
}
bool acquisition_parse_u32(const char *text, uint32_t *out)
{
    uint32_t value = 0;
    uint32_t digit;
    if (!text || !*text || !out)
    {
        return false;
    }
    for (; *text; ++text)
    {
        if (*text < '0' || *text > '9')
        {
            return false;
        }
        digit = (uint32_t)(*text - '0');
        if (value > (UINT32_MAX - digit) / 10u)
        {
            return false;
        }
        value = value * 10u + digit;
    }
    *out = value;
    return true;
}
const char *acquisition_reason_name(enum acquisition_reason reason)
{
    switch (reason)
    {
        case reason_none:
            return "none";
        case reason_count:
            return "count";
        case reason_duration:
            return "duration";
        case reason_cancel:
            return "cancel";
        case reason_adc:
            return "adc";
        case reason_passive:
            return "passive";
        case reason_serial:
            return "serial";
        case reason_deadline:
            return "deadline";
        case reason_voltage:
            return "voltage";
        default:
            return "unknown";
    }
}
const char *acquisition_state_name(enum acquisition_state state)
{
    switch (state)
    {
        case acq_idle:
            return "idle";
        case acq_running:
            return "running";
        case acq_complete:
            return "complete";
        case acq_cancelled:
            return "cancelled";
        case acq_error:
            return "error";
        default:
            return "unknown";
    }
}
