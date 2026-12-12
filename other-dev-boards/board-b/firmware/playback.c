/* Portable, bounded standalone DAC playlist. No input event integration. */
#include "playback.h"
#include <stddef.h>
/* Freestanding target: the shared board runtime provides memset. */
void *memset(void *destination, int value, size_t length);
static uint32_t crc_byte(uint32_t c, uint32_t byte)
{
    unsigned i;
    c ^= byte;
    for (i = 0; i < 8; i++)
    {
        c = (c >> 1u) ^ ((0u - (c & 1u)) & 0xedb88320u);
    }
    return c;
}
static uint32_t crc_word(uint32_t c, uint32_t x)
{
    unsigned i;
    for (i = 0; i < 4; i++)
    {
        c = crc_byte(c, x & 255u);
        x >>= 8u;
    }
    return c;
}
void playback_init(struct playback_program *p)
{
    if (p)
    {
        (void)memset(p, 0, sizeof(*p));
    }
}
uint32_t playback_table_crc(const struct lab_table *t)
{
    uint32_t c;
    unsigned i;
    if (!t || !lab_table_ready(t))
    {
        return 0;
    }
    c = UINT32_MAX;
    c = crc_word(c, t->length);
    for (i = 0; i < t->length; i++)
    {
        c = crc_byte(c, t->values[i] & 255u);
        c = crc_byte(c, t->values[i] >> 8u);
    }
    return ~c;
}
bool playback_table_begin(struct playback_program *p, uint32_t bank, uint32_t length)
{
    if (!p || bank >= PLAYBACK_TABLES || length < 2 || length > LAB_TABLE_MAX)
    {
        return false;
    }
    p->committed = false;
    p->banks[bank].committed = false;
    return lab_table_begin(&p->banks[bank].table, length);
}
bool playback_table_set(struct playback_program *p, uint32_t bank, uint32_t index, uint32_t value)
{
    if (!p || bank >= PLAYBACK_TABLES)
    {
        return false;
    }
    if (!lab_table_set(&p->banks[bank].table, index, value))
    {
        return false;
    }
    p->committed = false;
    p->banks[bank].committed = false;
    return true;
}
bool playback_table_commit(struct playback_program *p, uint32_t bank, uint32_t expected_crc)
{
    uint32_t crc;
    if (!p || bank >= PLAYBACK_TABLES || !lab_table_ready(&p->banks[bank].table))
    {
        return false;
    }
    crc = playback_table_crc(&p->banks[bank].table);
    if (crc != expected_crc)
    {
        return false;
    }
    p->banks[bank].checksum = crc;
    p->banks[bank].committed = true;
    return true;
}
bool playback_program_begin(struct playback_program *p, uint32_t count)
{
    unsigned i;
    if (!p || count < 1 || count > PLAYBACK_SEGMENTS)
    {
        return false;
    }
    p->count = count;
    p->duration_ms = 0;
    p->checksum = 0;
    p->committed = false;
    for (i = 0; i < PLAYBACK_SEGMENTS; i++)
    {
        (void)memset(&p->segments[i], 0, sizeof(p->segments[i]));
    }
    return true;
}
static bool segment_valid(const struct playback_program *p, const struct playback_segment *s)
{
    return s && s->bank < PLAYBACK_TABLES && p->banks[s->bank].committed &&
           s->period_ms >= LAB_DAC_MIN_PERIOD_MS && s->period_ms <= LAB_DAC_MAX_PERIOD_MS &&
           s->low >= LAB_DAC_MIN && s->high <= LAB_DAC_MAX && s->low <= s->high &&
           s->phase <= 65535u && s->interpolation <= INTERPOLATE_NEAREST && s->repetitions >= 1 &&
           s->repetitions <= PLAYBACK_MAX_REPEATS && s->duration_ms >= 1 &&
           s->duration_ms <= LAB_MAX_RUN_MS && s->duration_ms <= s->period_ms * s->repetitions;
}
bool playback_segment_set(struct playback_program *p, uint32_t index,
                          const struct playback_segment *s)
{
    if (!p || index >= p->count || !segment_valid(p, s))
    {
        return false;
    }
    p->segments[index] = *s;
    p->segments[index].written = true;
    p->committed = false;
    return true;
}
bool playback_program_commit(struct playback_program *p)
{
    uint32_t total;
    uint32_t c;
    unsigned i;
    const struct playback_segment *s;
    if (!p || p->count < 1 || p->count > PLAYBACK_SEGMENTS)
    {
        return false;
    }
    total = 0;
    c = UINT32_MAX;
    c = crc_word(c, p->count);
    for (i = 0; i < p->count; i++)
    {
        s = &p->segments[i];
        if (!s->written || !segment_valid(p, s) || s->duration_ms > LAB_MAX_RUN_MS - total)
        {
            return false;
        }
        total += s->duration_ms;
        c = crc_word(c, s->bank);
        c = crc_word(c, s->period_ms);
        c = crc_word(c, s->low);
        c = crc_word(c, s->high);
        c = crc_word(c, s->phase);
        c = crc_word(c, s->interpolation);
        c = crc_word(c, s->repetitions);
        c = crc_word(c, s->duration_ms);
        c = crc_word(c, p->banks[s->bank].checksum);
    }
    p->duration_ms = total;
    p->checksum = ~c;
    p->committed = true;
    return true;
}
bool playback_start(const struct playback_program *p, struct playback_state *s, uint32_t now,
                    uint32_t lease_remaining)
{
    if (!p || !s || s->running || !p->committed || p->duration_ms == 0 ||
        p->duration_ms > lease_remaining)
    {
        return false;
    }
    (void)memset(s, 0, sizeof(*s));
    s->start_ms = now;
    s->running = true;
    return true;
}
void playback_cancel(struct playback_state *s)
{
    if (s && s->running)
    {
        s->running = false;
        s->cancelled = true;
    }
}
bool playback_step(const struct playback_program *p, struct playback_state *s, uint32_t now,
                   uint16_t *value)
{
    uint32_t elapsed;
    uint32_t phase;
    uint32_t position;
    uint32_t point;
    uint32_t frac;
    unsigned index;
    const struct playback_segment *piece;
    const struct lab_table *table;
    int32_t a;
    int32_t b;
    int32_t raw;
    if (!p || !s || !value || !s->running || !p->committed)
    {
        return false;
    }
    elapsed = (uint32_t)(now - s->start_ms);
    s->elapsed_ms = elapsed;
    if (elapsed >= p->duration_ms)
    {
        s->running = false;
        s->complete = true;
        return false;
    }
    index = 0;
    while (index + 1 < p->count && elapsed >= p->segments[index].duration_ms)
    {
        elapsed -= p->segments[index].duration_ms;
        index++;
    }
    piece = &p->segments[index];
    table = &p->banks[piece->bank].table;
    phase = ((elapsed % piece->period_ms) * 65536u / piece->period_ms + piece->phase) & 65535u;
    position = phase * table->length;
    point = position >> 16u;
    frac = position & 65535u;
    a = table->values[point];
    b = table->values[(point + 1u) % table->length];
    raw = a;
    if (piece->interpolation == INTERPOLATE_LINEAR)
    {
        raw = a + (b - a) * (int32_t)frac / 65536;
    }
    else if (piece->interpolation == INTERPOLATE_NEAREST && frac >= 32768u)
    {
        raw = b;
    }
    *value = (uint16_t)(piece->low + ((piece->high - piece->low) * (uint32_t)raw + 2047u) / 4095u);
    s->segment = index;
    s->sample_index = point;
    s->updates++;
    return true;
}
