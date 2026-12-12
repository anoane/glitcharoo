/* Portable policy and reference-waveform core, reusing the original sine table. */
#include "lab.h"
#include "../platform/sine_tab.h"
static const char *const names[] = {"SINE", "TRI", "SAW", "RSAW", "SQR", "TRAP", "DC", "TAB"};
static bool equal(const char *a, const char *b)
{
    while (*a && *a == *b)
    {
        ++a;
        ++b;
    }
    return *a == *b;
}
const char *lab_shape_name(enum lab_shape s)
{
    return (unsigned)s < LAB_SHAPE_COUNT ? names[s] : "UNKNOWN";
}
int lab_shape_parse(const char *s)
{
    unsigned i;
    for (i = 0; i < LAB_SHAPE_COUNT; i++)
        if (equal(s, names[i]))
            return (int)i;
    return -1;
}
bool lab_u32(const char *s, uint32_t *v)
{
    uint32_t n = 0;
    unsigned d;
    if (!*s)
        return false;
    while (*s)
    {
        if (*s < '0' || *s > '9')
            return false;
        d = (unsigned)(*s++ - '0');
        if (n > (UINT32_MAX - d) / 10u)
            return false;
        n = n * 10u + d;
    }
    *v = n;
    return true;
}
int lab_split(char *s, char **args, unsigned max)
{
    unsigned n = 0;
    while (*s)
    {
        while (*s == ' ' || *s == '\t')
            ++s;
        if (!*s)
            break;
        if (n == max)
            return -1;
        args[n++] = s;
        while (*s && *s != ' ' && *s != '\t')
            ++s;
        if (*s)
            *s++ = 0;
    }
    return (int)n;
}
bool lab_pwm_plan(uint32_t hz, uint32_t duty, struct lab_pwm *p)
{
    if (hz < 2 || hz > 1000 || duty < 100 || duty > 900)
        return false;
    p->period_ticks = (LAB_PWM_TICK_HZ + hz / 2u) / hz;
    p->high_ticks = (p->period_ticks * duty + 500u) / 1000u;
    return p->period_ticks <= 65536 && p->high_ticks >= 10 && p->period_ticks - p->high_ticks >= 10;
}
bool lab_table_begin(struct lab_table *t, uint32_t n)
{
    unsigned i;
    if (n < 2 || n > LAB_TABLE_MAX)
        return false;
    t->length = n;
    for (i = 0; i < LAB_TABLE_MAX; i++)
    {
        t->written[i] = false;
        t->values[i] = 0;
    }
    return true;
}
bool lab_table_set(struct lab_table *t, uint32_t i, uint32_t v)
{
    if (i >= t->length || t->length > LAB_TABLE_MAX || v > LAB_ADC_MAX)
        return false;
    t->values[i] = (uint16_t)v;
    t->written[i] = true;
    return true;
}
bool lab_table_ready(const struct lab_table *t)
{
    unsigned i;
    if (t->length < 2 || t->length > LAB_TABLE_MAX)
        return false;
    for (i = 0; i < t->length; i++)
        if (!t->written[i])
            return false;
    return true;
}
bool lab_dac_valid(const struct lab_dac *p, const struct lab_table *t)
{
    return (unsigned)p->shape < LAB_SHAPE_COUNT && p->period_ms >= LAB_DAC_MIN_PERIOD_MS &&
           p->period_ms <= LAB_DAC_MAX_PERIOD_MS && p->low >= LAB_DAC_MIN &&
           p->high <= LAB_DAC_MAX && p->low <= p->high && p->phase <= 65535u &&
           (p->shape != LAB_TABLE || lab_table_ready(t));
}
uint32_t lab_shape_value(enum lab_shape s, uint32_t ph, const struct lab_table *t)
{
    uint32_t y;
    ph &= 65535u;
    switch (s)
    {
        case LAB_SINE:
        {
            uint32_t i = ph >> 8;
            int32_t a = SINE_TAB[i], b = SINE_TAB[i + 1];
            return (uint32_t)(a + (b - a) * (int32_t)(ph & 255u) / 256);
        }
        case LAB_TRIANGLE:
            y = ph < 32768u ? ph * 2u : (65536u - ph) * 2u;
            return y > 65535u ? 65535u : y;
        case LAB_SAW:
            return ph;
        case LAB_REVERSE:
            return 65535u - ph;
        case LAB_SQUARE:
            return ph < 32768u ? 65535u : 0;
        case LAB_TRAPEZOID:
            y = ph < 32768u ? ph * 4u : (65536u - ph) * 4u;
            return y > 65535u ? 65535u : y;
        case LAB_DC:
            return 32768u;
        case LAB_TABLE:
        {
            uint32_t p, i;
            int32_t a, b, v;
            if (!lab_table_ready(t))
                return 0;
            p = ph * t->length;
            i = p >> 16;
            a = t->values[i];
            b = t->values[(i + 1u) % t->length];
            v = a + (b - a) * (int32_t)(p & 65535u) / 65536;
            return (uint32_t)v * 65535u / 4095u;
        }
        default:
            return 0;
    }
}
uint16_t lab_dac_value(const struct lab_dac *p, uint32_t elapsed, const struct lab_table *t)
{
    uint32_t phase;
    if (!lab_dac_valid(p, t))
        return 0;
    phase = ((elapsed % p->period_ms) * 65536u / p->period_ms + p->phase) & 65535u;
    return (uint16_t)(p->low +
                      ((p->high - p->low) * lab_shape_value(p->shape, phase, t) + 32767u) / 65535u);
}
bool lab_elapsed(uint32_t now, uint32_t deadline)
{
    return (uint32_t)(now - deadline) < 0x80000000u;
}
static bool fresh(const struct lab_gate *g, uint32_t now)
{
    return g->rate >= LAB_OUTPUT_MIN_RATE && g->rate <= LAB_MAX_RATE &&
           g->good >= LAB_MONITOR_BLOCK &&
           (uint32_t)(now - g->last_sample) <= (2u * LAB_MONITOR_BLOCK * 1000u / g->rate + 20u);
}
void lab_gate_init(struct lab_gate *g)
{
    static const struct lab_gate initial = {LAB_IDLE, LAB_NO_FAULT, false, false, 0u,
                                            0u,       LAB_MAX_RATE, 0u,    0u,    0u};
    *g = initial;
}
void lab_gate_stop(struct lab_gate *g)
{
    g->mode = LAB_IDLE;
    g->armed = false;
}
void lab_gate_trip(struct lab_gate *g, enum lab_fault f)
{
    if (g->fault == LAB_NO_FAULT)
        g->fault = f;
    lab_gate_stop(g);
    g->good = 0;
}
bool lab_gate_limits(struct lab_gate *g, uint32_t lo, uint32_t hi)
{
    if (g->armed || g->mode != LAB_IDLE || hi > LAB_ADC_MAX || lo > hi || hi - lo < LAB_WINDOW_MIN)
        return false;
    g->lo = lo;
    g->hi = hi;
    g->limits_set = true;
    g->good = 0;
    return true;
}
void lab_gate_sample(struct lab_gate *g, uint32_t v, uint32_t now)
{
    g->last_sample = now;
    if (!g->limits_set || v < g->lo || v > g->hi)
    {
        g->good = 0;
        if (g->armed)
            lab_gate_trip(g, LAB_VOLTAGE);
        return;
    }
    if (g->good < LAB_MONITOR_BLOCK)
        g->good++;
}
bool lab_gate_clear(struct lab_gate *g, uint32_t now)
{
    if (g->armed || !fresh(g, now) || g->fault == LAB_INIT || g->fault == LAB_CPU ||
        g->fault == LAB_DMA || g->fault == LAB_ADC)
        return false;
    g->fault = LAB_NO_FAULT;
    return true;
}
bool lab_gate_arm(struct lab_gate *g, uint32_t duration, uint32_t now)
{
    if (g->armed || g->mode != LAB_IDLE || g->fault || !g->limits_set || !fresh(g, now) ||
        duration < LAB_MIN_RUN_MS || duration > LAB_MAX_RUN_MS)
        return false;
    g->armed = true;
    g->deadline = now + duration;
    return true;
}
bool lab_gate_start(struct lab_gate *g, enum lab_mode m, uint32_t now)
{
    if (!g->armed || g->fault || g->mode != LAB_IDLE || !fresh(g, now) ||
        lab_elapsed(now, g->deadline) || (m != LAB_PWM && m != LAB_DAC))
        return false;
    g->mode = m;
    return true;
}
bool lab_gate_tick(struct lab_gate *g, uint32_t now)
{
    if (!g->armed)
        return false;
    if (!fresh(g, now))
    {
        lab_gate_trip(g, LAB_MONITOR);
        return true;
    }
    if (lab_elapsed(now, g->deadline))
    {
        lab_gate_stop(g);
        return true;
    }
    return false;
}
