#include "fi_diag.h"

#include <stddef.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(sizeof(struct fi_diag) <= 384u, "diagnostic RAM budget changed");
#endif

static uint32_t crc_byte(uint32_t crc, uint32_t value)
{
    uint32_t bit;

    crc ^= value & 255u;
    for (bit = 0u; bit < 8u; ++bit)
    {
        if ((crc & 1u) != 0u)
            crc = (crc >> 1u) ^ 0xEDB88320u;
        else
            crc >>= 1u;
    }
    return crc;
}

static void clear_record(struct fi_diag *diag)
{
    unsigned char *bytes = (unsigned char *)diag;
    size_t index;

    for (index = 0u; index < sizeof *diag; ++index)
        bytes[index] = 0u;
}

static uint32_t crc_u16(uint32_t crc, uint32_t value)
{
    crc = crc_byte(crc, value);
    return crc_byte(crc, value >> 8u);
}

static uint32_t crc_u32(uint32_t crc, uint32_t value)
{
    crc = crc_u16(crc, value);
    return crc_u16(crc, value >> 16u);
}

static uint32_t record_crc(const struct fi_diag *diag)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t index;

    crc = crc_byte(crc, (uint32_t)'F');
    crc = crc_byte(crc, (uint32_t)'A');
    crc = crc_byte(crc, (uint32_t)'D');
    crc = crc_byte(crc, (uint32_t)'1');
    crc = crc_u32(crc, diag->id);
    crc = crc_u32(crc, diag->config.interval_ms);
    crc = crc_u32(crc, diag->config.expected);
    crc = crc_u32(crc, diag->config.low_code);
    crc = crc_u32(crc, diag->config.high_code);
    crc = crc_u32(crc, diag->count);
    crc = crc_u32(crc, (uint32_t)diag->state);
    for (index = 0u; index < diag->count && index < FI_DIAG_CAPACITY; ++index)
    {
        crc = crc_u16(crc, index);
        crc = crc_u16(crc, diag->samples[index].code);
        crc = crc_u32(crc, diag->samples[index].tick_ms);
    }
    return ~crc;
}

static void finish(struct fi_diag *diag, enum fi_diag_state state)
{
    if (diag->count > FI_DIAG_CAPACITY)
        diag->count = 0u;
    diag->state = state;
    diag->crc = record_crc(diag);
}

static int config_valid(const struct fi_diag_config *config)
{
    return config->interval_ms >= 10u && config->interval_ms <= 100u && config->expected >= 2u &&
           config->expected <= FI_DIAG_CAPACITY && config->low_code <= config->high_code &&
           config->high_code <= 4095u;
}

void fi_diag_init(struct fi_diag *diag)
{
    if (diag != NULL)
        clear_record(diag);
}

int fi_diag_configure(struct fi_diag *diag, const struct fi_diag_config *config)
{
    uint32_t previous_id;

    if (diag == NULL || config == NULL || diag->state == FI_DIAG_RUNNING || !config_valid(config))
        return 0;
    previous_id = diag->id;
    clear_record(diag);
    diag->id = previous_id;
    diag->config = *config;
    diag->state = FI_DIAG_READY;
    return 1;
}

int fi_diag_start(struct fi_diag *diag, uint32_t now_ms)
{
    if (diag == NULL ||
        (diag->state != FI_DIAG_READY &&
         (diag->state < FI_DIAG_COMPLETE || diag->state > FI_DIAG_UNAVAILABLE)) ||
        !config_valid(&diag->config))
        return 0;
    diag->id++;
    if (diag->id == 0u)
        diag->id = 1u;
    diag->count = 0u;
    diag->below = 0u;
    diag->above = 0u;
    diag->crc = 0u;
    diag->started_ms = now_ms;
    diag->state = FI_DIAG_RUNNING;
    return 1;
}

enum fi_diag_due_result fi_diag_due(struct fi_diag *diag, uint32_t now_ms)
{
    uint32_t elapsed;
    uint32_t expected_elapsed;

    if (diag == NULL || diag->state != FI_DIAG_RUNNING)
        return FI_DIAG_TERMINAL;
    if (!config_valid(&diag->config) || diag->id == 0u || diag->count >= diag->config.expected ||
        diag->count >= FI_DIAG_CAPACITY)
    {
        diag->count = 0u;
        finish(diag, FI_DIAG_UNAVAILABLE);
        return FI_DIAG_TERMINAL;
    }
    elapsed = now_ms - diag->started_ms;
    expected_elapsed = diag->config.interval_ms * (diag->count + 1u);
    if (elapsed < expected_elapsed)
        return FI_DIAG_WAIT;
    if (elapsed - expected_elapsed > 1u)
    {
        finish(diag, FI_DIAG_STALE);
        return FI_DIAG_TERMINAL;
    }
    return FI_DIAG_SAMPLE_DUE;
}

int fi_diag_submit(struct fi_diag *diag, const struct fi_diag_observation *observation)
{
    if (diag == NULL || observation == NULL ||
        fi_diag_due(diag, observation->tick_ms) != FI_DIAG_SAMPLE_DUE)
        return 0;
    if (observation->valid != 1 || observation->code > 4095u)
    {
        finish(diag, FI_DIAG_UNAVAILABLE);
        return 0;
    }
    diag->samples[diag->count].tick_ms = observation->tick_ms;
    diag->samples[diag->count].code = observation->code;
    diag->count++;
    if (observation->code < diag->config.low_code)
        diag->below++;
    else if (observation->code > diag->config.high_code)
        diag->above++;
    if (diag->count == diag->config.expected)
        finish(diag, FI_DIAG_COMPLETE);
    return 1;
}

int fi_diag_cancel(struct fi_diag *diag)
{
    if (diag == NULL || diag->state != FI_DIAG_RUNNING)
        return 0;
    finish(diag, FI_DIAG_CANCELLED);
    return 1;
}

int fi_diag_unavailable(struct fi_diag *diag)
{
    if (diag == NULL || diag->state != FI_DIAG_RUNNING)
        return 0;
    finish(diag, FI_DIAG_UNAVAILABLE);
    return 1;
}

int fi_diag_page(const struct fi_diag *diag, uint32_t page, uint32_t *first, uint32_t *count)
{
    uint32_t offset;

    if (diag == NULL || first == NULL || count == NULL ||
        page >= FI_DIAG_CAPACITY / FI_DIAG_PAGE_SIZE || diag->state < FI_DIAG_COMPLETE ||
        diag->state > FI_DIAG_UNAVAILABLE || !config_valid(&diag->config) || diag->id == 0u ||
        diag->count > diag->config.expected || diag->count > FI_DIAG_CAPACITY)
        return 0;
    offset = page * FI_DIAG_PAGE_SIZE;
    if (offset >= diag->count)
        return 0;
    *first = offset;
    *count = diag->count - offset;
    if (*count > FI_DIAG_PAGE_SIZE)
        *count = FI_DIAG_PAGE_SIZE;
    return 1;
}

const char *fi_diag_state_name(enum fi_diag_state state)
{
    switch (state)
    {
        case FI_DIAG_EMPTY:
            return "empty";
        case FI_DIAG_READY:
            return "ready";
        case FI_DIAG_RUNNING:
            return "running";
        case FI_DIAG_COMPLETE:
            return "complete";
        case FI_DIAG_CANCELLED:
            return "cancelled";
        case FI_DIAG_STALE:
            return "stale";
        case FI_DIAG_UNAVAILABLE:
            return "unavailable";
        default:
            return "invalid";
    }
}
