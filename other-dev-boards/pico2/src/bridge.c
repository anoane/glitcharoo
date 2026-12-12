#include "bridge.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <limits.h>

#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#define CONNECTED_A_EXTENSION "weact_stm32g474ceu6_fi_dev"
#define CONNECTED_A_PROFILE "weact_stm32g474ceu6_fi_dev"
#elif defined(PICO_V78_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v78"
#define CONNECTED_A_PROFILE "connected_v43_v78_measure"
#elif defined(PICO_V77_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v77"
#define CONNECTED_A_PROFILE "connected_v43_v77_measure"
#elif defined(PICO_V76_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v76"
#define CONNECTED_A_PROFILE "connected_v43_v76_measure"
#elif defined(PICO_V75_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v75"
#define CONNECTED_A_PROFILE "connected_v43_v75_measure"
#elif defined(PICO_V74_MEASURE)
#define CONNECTED_A_EXTENSION "connected_a_v74"
#define CONNECTED_A_PROFILE "connected_v43_v74_measure"
#elif defined(PICO_V74_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v74"
#define CONNECTED_A_PROFILE "connected_v43_v74"
#elif defined(PICO_V73_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v73"
#define CONNECTED_A_PROFILE "connected_v43_v73"
#elif defined(PICO_V72_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v72"
#define CONNECTED_A_PROFILE "connected_v43_v72"
#elif defined(PICO_V71_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v71"
#define CONNECTED_A_PROFILE "connected_v43_v71"
#elif defined(PICO_V70_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v70"
#define CONNECTED_A_PROFILE "connected_v43_v70"
#elif defined(PICO_V69_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v69"
#define CONNECTED_A_PROFILE "connected_v43_v69"
#elif defined(PICO_V68_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v68"
#define CONNECTED_A_PROFILE "connected_v43_v68"
#elif defined(PICO_V67_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v67"
#define CONNECTED_A_PROFILE "connected_v43_v67"
#elif defined(PICO_V66_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v66"
#define CONNECTED_A_PROFILE "connected_v43_v66"
#elif defined(PICO_V65_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v65"
#define CONNECTED_A_PROFILE "connected_v43_v65"
#elif defined(PICO_V64_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v64"
#define CONNECTED_A_PROFILE "connected_v43_v64"
#elif defined(PICO_V63_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v63"
#define CONNECTED_A_PROFILE "connected_v43_v63"
#elif defined(PICO_V62_CONNECTED_A)
#define CONNECTED_A_EXTENSION "connected_a_v62"
#define CONNECTED_A_PROFILE "connected_v43_v62"
#else
#define CONNECTED_A_EXTENSION "connected_a_v61"
#define CONNECTED_A_PROFILE "connected_v43_v61"
#endif

#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#define CONNECTED_B_EXTENSION "weact_stm32g474ceu6_target_sim_dev"
#define CONNECTED_B_PROFILE "weact_stm32g474ceu6_target_sim_dev"
#else
#define CONNECTED_B_EXTENSION "connected_b_v61"
#define CONNECTED_B_PROFILE "connected_b_v61"
#endif

#if defined(PICO_V61_CONNECTED_LEGACY_A)
#define HELLO_A_FIELDS                                                                             \
    "baud\":921600,\"b_baud\":921600,\"a_expected\":\"dutbus\",\"a_version\":3,"                   \
    "\"a_profile\":\"connected_v43_legacy\",\"a_role\":\"connected_hrtim\",\"b_expected\":"
#elif defined(PICO_V61_CONNECTED_V61_A)
#define HELLO_A_FIELDS                                                                             \
    "baud\":921600,\"b_baud\":921600,\"a_expected\":\"dutbus\",\"a_version\":3,"                   \
    "\"a_profile\":\"" CONNECTED_A_PROFILE "\",\"a_identity_tokens\":\"fw=dutbus ver=3 "           \
    "ext=" CONNECTED_A_EXTENSION " profile=connected_hrtim\",\"b_expected\":"
#else
#define HELLO_A_FIELDS "baud\":115200,\"b_baud\":921600,\"a_expected\":\"lab_v61\",\"b_expected\":"
#endif
#if defined(PICO_V61_CONNECTED_V61_A)
#if defined(PICO_V61_CONNECTED_DUAL_B)
#define HELLO_B_FIELDS                                                                             \
    "\"tester\",\"b_profile\":\"" CONNECTED_B_PROFILE "\",\"b_identity_tokens\":\"fw=tester "      \
    "ver=3 ext=" CONNECTED_B_EXTENSION " profile=dual_mode acq=1\",\"lease_ms\":5000,"
#else
#define HELLO_B_FIELDS "\"monitor_v61\",\"lease_ms\":5000,"
#endif
#define HELLO_ROLE_FIELDS                                                                          \
    HELLO_B_FIELDS "\"measurement_only\":false,\"a_control\":true,"                                \
                   "\"timestamp_"
#else
#define HELLO_ROLE_FIELDS "\"monitor_v61\",\"lease_ms\":5000,\"measurement_only\":true,\"timestamp_"
#endif

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8u));
}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) | ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}
static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8u);
}
static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8u);
    p[2] = (uint8_t)(v >> 16u);
    p[3] = (uint8_t)(v >> 24u);
}
uint32_t bridge_crc32(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t c = UINT32_MAX;
    size_t i;
    unsigned j;
    for (i = 0; i < n; ++i)
    {
        c ^= b[i];
        for (j = 0; j < 8; ++j)
        {
            c = (c >> 1u) ^ ((0u - (c & 1u)) & UINT32_C(0xedb88320));
        }
    }
    return c ^ UINT32_MAX;
}
size_t bridge_encode(uint8_t *dst, size_t cap, uint8_t type, uint32_t session, uint32_t seq,
                     const char *json)
{
    size_t n = strlen(json);
    if (n > BRIDGE_MAX_PAYLOAD || cap < n + 24u)
    {
        return 0;
    }
    memcpy(dst, "D61!", 4);
    dst[4] = BRIDGE_PROTOCOL_VERSION;
    dst[5] = type;
    put16(dst + 6, 0);
    put32(dst + 8, session);
    put32(dst + 12, seq);
    put16(dst + 16, (uint16_t)n);
    put16(dst + 18, 0);
    memcpy(dst + 20, json, n);
    put32(dst + 20 + n, bridge_crc32(dst, 20 + n));
    return n + 24;
}
static bool enqueue(struct bridge *b, uint8_t type, uint32_t session, uint32_t seq,
                    const char *json)
{
    /* Reserve two slots for control/status/error responses. Measurements may drop;
       monotonically increasing data sequence plus diagnostics exposes each gap. */
    unsigned max = type == BRIDGE_MEASUREMENT ? BRIDGE_QUEUE_SIZE - 2u : BRIDGE_QUEUE_SIZE;
    unsigned at;
    size_t n;
    if (b->q_count >= max)
    {
        ++b->dropped_packets;
        return false;
    }
    at = (b->q_head + b->q_count) % BRIDGE_QUEUE_SIZE;
    n = bridge_encode(b->queue[at].bytes, sizeof b->queue[at].bytes, type, session, seq, json);
    if (!n)
    {
        ++b->request_errors;
        return false;
    }
    b->queue[at].size = n;
    ++b->q_count;
    return true;
}
static void error(struct bridge *b, uint32_t s, uint32_t q, const char *code)
{
    char msg[192];
    ++b->request_errors;
    snprintf(msg, sizeof msg, "{\"ok\":false,\"error\":\"%s\",\"boot_id\":\"%016" PRIx64 "\"}",
             code, b->boot_id);
    enqueue(b, BRIDGE_ERROR, s, q, msg);
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static void development_a_readback_error(struct bridge *b, const struct bridge_device *d)
{
    static const char digits[] = "0123456789abcdef";
    char msg[BRIDGE_MAX_PAYLOAD + 1u];
    char hex[BRIDGE_LINE_MAX * 2u + 1u];
    size_t index;
    int written;
    if (d->line_size > BRIDGE_LINE_MAX)
    {
        error(b, d->session, d->pending_sequence, "a_command_or_readback_failed");
        return;
    }
    for (index = 0u; index < d->line_size; ++index)
    {
        uint8_t value = (uint8_t)d->line[index];
        hex[index * 2u] = digits[value >> 4u];
        hex[index * 2u + 1u] = digits[value & 15u];
    }
    hex[d->line_size * 2u] = '\0';
    written = snprintf(msg, sizeof msg,
                       "{\"ok\":false,\"error\":\"a_command_or_readback_failed\","
                       "\"boot_id\":\"%016" PRIx64 "\",\"uart_len\":%u,\"uart_hex\":\"%s\","
                       "\"pending_kind\":%u}",
                       b->boot_id, (unsigned)d->line_size, hex, (unsigned)d->a_pending_kind);
    if (written < 0 || (size_t)written > BRIDGE_MAX_PAYLOAD)
    {
        error(b, d->session, d->pending_sequence, "a_command_or_readback_failed");
        return;
    }
    ++b->request_errors;
    enqueue(b, BRIDGE_ERROR, d->session, d->pending_sequence, msg);
}
#endif
#if defined(PICO_V76_CONNECTED_A)
static void unexpected_uart_error(struct bridge *b, const struct bridge_device *d)
{
    static const char digits[] = "0123456789abcdef";
    char msg[192];
    char hex[49];
    size_t i;
    size_t prefix = d->line_size < 24u ? d->line_size : 24u;

    for (i = 0u; i < prefix; ++i)
    {
        unsigned value = (unsigned char)d->line[i];
        hex[i * 2u] = digits[value >> 4u];
        hex[i * 2u + 1u] = digits[value & 15u];
    }
    hex[prefix * 2u] = 0;
    ++b->request_errors;
    snprintf(msg, sizeof msg,
             "{\"ok\":false,\"error\":\"unexpected_uart_line\",\"boot_id\":\"%016" PRIx64
             "\",\"uart_len\":%u,\"uart_hex_prefix\":\"%s\"}",
             b->boot_id, (unsigned)d->line_size, hex);
    enqueue(b, BRIDGE_ERROR, d->session, d->next_request, msg);
}
#endif
const struct bridge_packet *bridge_peek(const struct bridge *b)
{
    return b->q_count ? &b->queue[b->q_head] : NULL;
}
void bridge_pop(struct bridge *b)
{
    if (b->q_count)
    {
        b->usb_tx_bytes += b->queue[b->q_head].size;
        b->q_head = (b->q_head + 1u) % BRIDGE_QUEUE_SIZE;
        --b->q_count;
    }
}

/* Strict, deliberately small flat JSON subset: bounded ASCII keys and strings,
   integer values only in the development profile. Escapes, nesting and duplicate
   keys are rejected. Other profiles retain their unsigned-only grammar. */
struct field
{
    char key[24];
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    char text[100]; /* 48-byte loader chunk as uppercase hex plus NUL. */
#else
    char text[48];
#endif
    uint32_t number;
    bool is_string;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    bool negative;
#endif
};
struct object
{
    struct field f[10];
    unsigned n;
};
static void spaces(const char **p)
{
    while (**p == ' ' || **p == '\n' || **p == '\r' || **p == '\t')
    {
        ++*p;
    }
}
static bool string(const char **p, char *dst, size_t cap)
{
    size_t n = 0;
    if (*(*p)++ != '"')
    {
        return false;
    }
    while (**p && **p != '"')
    {
        unsigned c = (unsigned char)*(*p)++;
        if (c < 32u || c > 126u || c == '\\' || n + 1u >= cap)
        {
            return false;
        }
        dst[n++] = (char)c;
    }
    if (**p != '"')
    {
        return false;
    }
    ++*p;
    dst[n] = 0;
    return true;
}
static bool parse(const char *p, struct object *o)
{
    memset(o, 0, sizeof *o);
    spaces(&p);
    if (*p++ != '{')
    {
        return false;
    }
    spaces(&p);
    if (*p == '}')
    {
        ++p;
        spaces(&p);
        return !*p;
    }
    for (;;)
    {
        struct field *f;
        unsigned i;
        if (o->n >= 10)
        {
            return false;
        }
        f = &o->f[o->n];
        if (!string(&p, f->key, sizeof f->key))
        {
            return false;
        }
        for (i = 0; i < o->n; ++i)
        {
            if (!strcmp(o->f[i].key, f->key))
            {
                return false;
            }
        }
        spaces(&p);
        if (*p++ != ':')
        {
            return false;
        }
        spaces(&p);
        if (*p == '"')
        {
            f->is_string = true;
            if (!string(&p, f->text, sizeof f->text))
            {
                return false;
            }
        }
        else
        {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            if (*p == '-')
            {
                f->negative = true;
                ++p;
            }
#endif
            if (*p < '0' || *p > '9')
            {
                return false;
            }
            f->number = 0;
            if (*p == '0' && p[1] >= '0' && p[1] <= '9')
            {
                return false;
            }
            while (*p >= '0' && *p <= '9')
            {
                unsigned d = (unsigned)(*p++ - '0');
                if (f->number > (UINT32_MAX - d) / 10u)
                {
                    return false;
                }
                f->number = f->number * 10u + d;
            }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            if (f->negative && (f->number == 0u || f->number > (uint32_t)INT32_MAX))
                return false;
#endif
        }
        ++o->n;
        spaces(&p);
        if (*p == '}')
        {
            ++p;
            spaces(&p);
            return !*p;
        }
        if (*p++ != ',')
        {
            return false;
        }
        spaces(&p);
    }
}
static const struct field *field(const struct object *o, const char *k)
{
    unsigned i;
    for (i = 0; i < o->n; ++i)
    {
        if (!strcmp(o->f[i].key, k))
        {
            return &o->f[i];
        }
    }
    return NULL;
}
static const char *str(const struct object *o, const char *k)
{
    const struct field *f = field(o, k);
    return f && f->is_string ? f->text : NULL;
}
static bool num(const struct object *o, const char *k, uint32_t min, uint32_t max, uint32_t *v)
{
    const struct field *f = field(o, k);
    if (!f || f->is_string || f->number < min || f->number > max
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        || f->negative
#endif
    )
    {
        return false;
    }
    *v = f->number;
    return true;
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dev_i32_num(const struct object *o, const char *key, int32_t minimum, int32_t maximum,
                        int32_t *value)
{
    const struct field *f = field(o, key);
    int32_t parsed;
    if (!f || f->is_string || f->number > (uint32_t)INT32_MAX)
        return false;
    parsed = f->negative ? -(int32_t)f->number : (int32_t)f->number;
    if (parsed < minimum || parsed > maximum)
        return false;
    *value = parsed;
    return true;
}
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
enum dual_b_v2_pending
{
    B_V2_PENDING_NONE,
    B_V2_PENDING_ADC,
    B_V2_PENDING_METER,
    B_V2_PENDING_CAPTURE,
    B_V2_PENDING_DELAY,
    B_V2_PENDING_SCOPE,
    B_V2_PENDING_SCOPE_DUMP,
    B_V2_PENDING_CAPTURE_DUMP,
    B_V2_PENDING_INFO,
    B_V2_PENDING_CRC,
    B_V2_PENDING_TEMP,
    B_V2_PENDING_COUNTERS,
    B_V2_PENDING_EVENTS,
    B_V2_PENDING_SELFTEST,
    B_V2_PENDING_LOG_START,
    B_V2_PENDING_LOG_STATUS,
    B_V2_PENDING_LOG_DUMP,
    B_V2_PENDING_LOG_STOP,
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    B_V2_PENDING_WATCH_START,
    B_V2_PENDING_WATCH_FINISH,
    B_V2_PENDING_WATCH_STOP
#endif
};
static bool dual_b_measurement_pending(const struct bridge *b)
{
    unsigned i;
    for (i = 0u; i < b->q_count; ++i)
    {
        const struct bridge_packet *p = &b->queue[(b->q_head + i) % BRIDGE_QUEUE_SIZE];
        if (p->bytes[5] == BRIDGE_MEASUREMENT &&
            get32(p->bytes + 8) == b->devices[BRIDGE_B].session)
        {
            return true;
        }
    }
    return false;
}
static const char *dual_b_shape(const char *shape)
{
    static const char *const names[][2] = {{"step", "STEP"}, {"ramp", "RAMP"}, {"tri", "TRI"},
                                           {"sine", "SINE"}, {"saw", "SAW"},   {"rsaw", "RSAW"},
                                           {"sqr", "SQR"},   {"trap", "TRAP"}, {"dc", "DC"}};
    unsigned i;
    if (!shape)
    {
        return NULL;
    }
    for (i = 0u; i < sizeof names / sizeof names[0]; ++i)
    {
        if (!strcmp(shape, names[i][0]))
        {
            return names[i][1];
        }
    }
    return NULL;
}
static bool dual_b_off_command(const struct object *o, const char *op)
{
    const char *mode = str(o, "mode");
    const char *shape = str(o, "shape");
    return (!strcmp(op, "gpu_out") && o->n == 2u && mode && !strcmp(mode, "z")) ||
           ((!strcmp(op, "dac_s") || !strcmp(op, "dac_g")) && o->n == 2u && mode &&
            !strcmp(mode, "off")) ||
           ((!strcmp(op, "gpu_mod") || !strcmp(op, "dac_s_mod")) && o->n == 2u && shape &&
            !strcmp(shape, "off"));
}
static bool dual_b_command(const struct object *o, const char *op, char *command, size_t cap)
{
    const char *mode = str(o, "mode");
    const char *shape = str(o, "shape");
    const char *mapped_shape = dual_b_shape(shape);
    uint32_t a = 0u, c = 0u, e = 0u, f = 0u;
    if (!strcmp(op, "gpu_out") && o->n == 2u)
    {
        if (mode && (!strcmp(mode, "z") || !strcmp(mode, "low") || !strcmp(mode, "on")))
        {
            snprintf(command, cap, "GPU OUT %s\n",
                     !strcmp(mode, "z") ? "Z" : (!strcmp(mode, "low") ? "0" : "1"));
        }
    }
    else if (!strcmp(op, "gpu_period") && o->n == 2u && num(o, "period_counts", 256u, 65503u, &a))
    {
        snprintf(command, cap, "GPU PER %u\n", (unsigned)a);
    }
    else if (!strcmp(op, "gpu_duty") && o->n == 2u && num(o, "compare_counts", 96u, 65407u, &a))
    {
        snprintf(command, cap, "GPU DUTY %u\n", (unsigned)a);
    }
    else if (!strcmp(op, "gpu_level") && o->n == 2u)
    {
        if (mode && (!strcmp(mode, "low") || !strcmp(mode, "high") || !strcmp(mode, "pwm")))
        {
            snprintf(command, cap, "GPU LEVEL %s\n",
                     !strcmp(mode, "low") ? "0" : (!strcmp(mode, "high") ? "1" : "P"));
        }
    }
    else if (!strcmp(op, "gpu_mod") && o->n == 2u && shape && !strcmp(shape, "off"))
    {
        strcpy(command, "GPU MOD OFF\n");
    }
    else if (!strcmp(op, "gpu_mod") && o->n == 6u && mapped_shape &&
             num(o, "low_counts", 96u, 65407u, &a) && num(o, "high_counts", 96u, 65407u, &c) &&
             a <= c && num(o, "period_ms", 1u, 30000u, &e) && num(o, "cycles", 1u, 30000u, &f) &&
             (uint64_t)e * f <= 30000u && strcmp(mapped_shape, "RAMP") != 0)
    {
        snprintf(command, cap, "GPU MOD %s %u %u %u %u\n", mapped_shape, (unsigned)a, (unsigned)c,
                 (unsigned)e, (unsigned)f);
    }
    else if (!strcmp(op, "gpu_mod") && o->n == 5u && shape && !strcmp(shape, "ramp") &&
             num(o, "low_counts", 96u, 65407u, &a) && num(o, "high_counts", 96u, 65407u, &c) &&
             a <= c && num(o, "period_ms", 1u, 30000u, &e))
    {
        snprintf(command, cap, "GPU MOD RAMP %u %u %u\n", (unsigned)a, (unsigned)c, (unsigned)e);
    }
    else if (!strcmp(op, "gpu_gap") && o->n == 3u && num(o, "duration_us", 1u, 5000000u, &a) &&
             num(o, "level", 0u, 1u, &c))
    {
        snprintf(command, cap, "GPU GAP %u %u\n", (unsigned)a, (unsigned)c);
    }
    else if (!strcmp(op, "gpu_blip") && o->n == 3u && mode &&
             (!strcmp(mode, "low") || !strcmp(mode, "high")) && num(o, "periods", 1u, 10000u, &a))
    {
        snprintf(command, cap, "GPU BLIP %s %u\n", !strcmp(mode, "low") ? "L" : "H", (unsigned)a);
    }
    else if (!strcmp(op, "gpu_blip") && o->n == 4u && mode && !strcmp(mode, "compare") &&
             num(o, "compare_counts", 96u, 65407u, &a) && num(o, "periods", 1u, 10000u, &c))
    {
        snprintf(command, cap, "GPU BLIP %u %u\n", (unsigned)a, (unsigned)c);
    }
    else if ((!strcmp(op, "dac_s") || !strcmp(op, "dac_g")) && o->n == 2u && mode &&
             !strcmp(mode, "off"))
    {
        snprintf(command, cap, "DAC %c OFF\n", !strcmp(op, "dac_s") ? 'S' : 'G');
    }
    else if ((!strcmp(op, "dac_s") || !strcmp(op, "dac_g")) && o->n == 2u &&
             num(o, "millivolts", 0u, 3300u, &a))
    {
        snprintf(command, cap, "DAC %c %u\n", !strcmp(op, "dac_s") ? 'S' : 'G', (unsigned)a);
    }
    else if (!strcmp(op, "dac_s_mod") && o->n == 2u && shape && !strcmp(shape, "off"))
    {
        strcpy(command, "DAC S MOD OFF\n");
    }
    else if (!strcmp(op, "dac_s_mod") && o->n == 6u && mapped_shape &&
             strcmp(mapped_shape, "RAMP") != 0 && num(o, "low_mv", 0u, 3300u, &a) &&
             num(o, "high_mv", 0u, 3300u, &c) && a <= c && num(o, "period_ms", 1u, 30000u, &e) &&
             num(o, "cycles", 1u, 30000u, &f) && (uint64_t)e * f <= 30000u)
    {
        snprintf(command, cap, "DAC S MOD %s %u %u %u %u\n", mapped_shape, (unsigned)a, (unsigned)c,
                 (unsigned)e, (unsigned)f);
    }
    return *command != '\0';
}
static bool dual_b_lease_covers(const struct bridge_device *d, const struct object *o,
                                const char *op, uint64_t now)
{
    uint32_t duration = 0u, period = 0u, cycles = 0u;
    uint64_t required = UINT64_C(100000);
    if (!d->b_source_lease_active || now >= d->b_source_lease_until_us)
    {
        return false;
    }
    if (!strcmp(op, "gpu_gap"))
    {
        if (!num(o, "duration_us", 1u, 5000000u, &duration))
        {
            return false;
        }
        required += duration;
    }
    else if (!strcmp(op, "gpu_blip"))
    {
        required += UINT64_C(150000);
    }
    else if ((!strcmp(op, "gpu_mod") || !strcmp(op, "dac_s_mod")) && str(o, "shape") &&
             strcmp(str(o, "shape"), "off") != 0)
    {
        if (!num(o, "period_ms", 1u, 30000u, &period))
        {
            return false;
        }
        if (!num(o, "cycles", 1u, 30000u, &cycles))
        {
            cycles = 1u;
        }
        required += (uint64_t)period * cycles * UINT64_C(1000);
    }
    return d->b_source_lease_until_us - now >= required;
}
static bool dual_v2_selector(const struct object *o, uint32_t *value)
{
    return num(o, "selector", 0u, 3200u, value) &&
           (*value <= 3u || (*value >= 100u && *value <= 3200u));
}
static bool dual_v2_channel(const char *name)
{
    static const char *const channels[] = {"LINE", "OUT",  "DUMMY", "CTRL",
                                           "V18",  "DACG", "DACS",  "VREF"};
    unsigned i;
    if (!name)
    {
        return false;
    }
    for (i = 0u; i < sizeof channels / sizeof channels[0]; ++i)
    {
        if (!strcmp(name, channels[i]))
        {
            return true;
        }
    }
    return false;
}
static bool dual_v2_source(const char *name, bool signal)
{
    return name &&
           (!strcmp(name, "LINE") || !strcmp(name, "OUT") || (!signal && !strcmp(name, "GPU")));
}
static bool dual_v2_command(struct bridge_device *d, const struct object *o, const char *op,
                            char *command, size_t capacity)
{
    const char *channel = str(o, "channel");
    const char *source = str(o, "source");
    const char *reference = str(o, "reference");
    const char *signal = str(o, "signal");
    const char *edge = str(o, "edge");
    uint32_t samples = 0u, sample_time = 0u, selector = 0u, duration = 0u;
    uint32_t offset = 0u, count = 0u, first = 0u;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    uint32_t trigger_ns = 0u;
#endif
    if (!strcmp(op, "v2_adc") && (o->n == 3u || o->n == 4u) && dual_v2_channel(channel) &&
        num(o, "samples", 1u, 20000u, &samples) &&
        (o->n == 3u || num(o, "sample_time", 0u, 7u, &sample_time)))
    {
        if (o->n == 3u)
        {
            snprintf(command, capacity, "ADC %s %u\n", channel, (unsigned)samples);
        }
        else
        {
            snprintf(command, capacity, "ADC %s %u %u\n", channel, (unsigned)samples,
                     (unsigned)sample_time);
        }
        d->b_v2_pending_kind = B_V2_PENDING_ADC;
    }
    else if (!strcmp(op, "v2_scope") && (o->n == 3u || o->n == 4u) && dual_v2_channel(channel) &&
             num(o, "samples", 1u, 8192u, &samples) &&
             (o->n == 3u || num(o, "sample_time", 0u, 7u, &sample_time)))
    {
        if (o->n == 3u)
        {
            snprintf(command, capacity, "SCOPE %s %u\n", channel, (unsigned)samples);
        }
        else
        {
            snprintf(command, capacity, "SCOPE %s %u %u\n", channel, (unsigned)samples,
                     (unsigned)sample_time);
        }
        d->b_v2_pending_kind = B_V2_PENDING_SCOPE;
        d->b_v2_pending_count = samples;
        d->b_v2_scope_samples = 0u;
    }
    else if (!strcmp(op, "v2_scope_dump") && o->n == 3u && num(o, "offset", 0u, 8191u, &offset) &&
             num(o, "count", 1u, 32u, &count) && offset + count <= d->b_v2_scope_samples)
    {
        snprintf(command, capacity, "SDUMP %u %u\n", (unsigned)offset, (unsigned)count);
        d->b_v2_pending_kind = B_V2_PENDING_SCOPE_DUMP;
        d->b_v2_pending_count = count;
    }
    else if (!strcmp(op, "v2_meter") && o->n == 4u && dual_v2_source(source, true) &&
             dual_v2_selector(o, &selector) && num(o, "duration_ms", 1u, 5000u, &duration))
    {
        snprintf(command, capacity, "MET %s %u %u\n", source, (unsigned)selector,
                 (unsigned)duration);
        d->b_v2_pending_kind = B_V2_PENDING_METER;
    }
    else if (!strcmp(op, "v2_capture") && o->n == 4u && dual_v2_source(source, false) &&
             dual_v2_selector(o, &selector) && num(o, "duration_ms", 1u, 5000u, &duration))
    {
        snprintf(command, capacity, "CAP %s %u %u\n", source, (unsigned)selector,
                 (unsigned)duration);
        d->b_v2_pending_kind = B_V2_PENDING_CAPTURE;
        d->b_v2_capture_samples = 0u;
        d->b_v2_scope_samples = 0u;
    }
    else if (!strcmp(op, "v2_delay") && o->n == 6u && dual_v2_source(reference, false) &&
             dual_v2_source(signal, true) && strcmp(reference, signal) != 0 && edge &&
             (!strcmp(edge, "R") || !strcmp(edge, "F")) && dual_v2_selector(o, &selector) &&
             num(o, "duration_ms", 1u, 5000u, &duration))
    {
        snprintf(command, capacity, "DLY %.4s %.4s %.1s %u %u\n", reference, signal, edge,
                 (unsigned)selector, (unsigned)duration);
        d->b_v2_pending_kind = B_V2_PENDING_DELAY;
        d->b_v2_capture_samples = 0u;
        d->b_v2_scope_samples = 0u;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    else if (!strcmp(op, "v2_watch_line_start") && o->n == 4u && dual_v2_selector(o, &selector) &&
             num(o, "trigger_ns", 0u, 100000u, &trigger_ns) &&
             num(o, "timeout_ms", 100u, 5000u, &duration))
    {
        snprintf(command, capacity, "WATCH LINE %u %u\n", (unsigned)selector, (unsigned)trigger_ns);
        d->b_v2_pending_kind = B_V2_PENDING_WATCH_START;
        d->b_v2_watch_timeout_ms = duration;
        d->b_v2_capture_samples = 0u;
        d->b_v2_scope_samples = 0u;
    }
    else if (!strcmp(op, "v2_watch_line_finish") && o->n == 1u && d->b_v2_watch_active)
    {
        strcpy(command, "WATCH?\n");
        d->b_v2_pending_kind = B_V2_PENDING_WATCH_FINISH;
    }
    else if (!strcmp(op, "v2_watch_line_stop") && o->n == 1u && d->b_v2_watch_active)
    {
        strcpy(command, "WATCH STOP\n");
        d->b_v2_pending_kind = B_V2_PENDING_WATCH_STOP;
    }
#endif
    else if (!strcmp(op, "v2_capture_dump") && o->n == 3u && num(o, "offset", 0u, 2047u, &offset) &&
             num(o, "count", 1u, 16u, &count) && offset + count <= d->b_v2_capture_samples)
    {
        snprintf(command, capacity, "DUMP %u %u\n", (unsigned)offset, (unsigned)count);
        d->b_v2_pending_kind = B_V2_PENDING_CAPTURE_DUMP;
        d->b_v2_pending_count = count;
    }
#if defined(PICO_V67_CONNECTED_A)
    else if (!strcmp(op, "v2_log_duty") && o->n == 4u && dual_v2_selector(o, &selector) &&
             num(o, "every_ms", 1u, 100u, &duration) && num(o, "samples", 1u, 4000u, &samples) &&
             (uint64_t)duration * samples <= 30000u)
    {
        snprintf(command, capacity, "LOG DUTY LINE %u %u %u\n", (unsigned)selector,
                 (unsigned)duration, (unsigned)samples);
        d->b_v2_pending_kind = B_V2_PENDING_LOG_START;
        d->b_v2_log_total = samples;
        d->b_v2_log_got = 0u;
        d->b_v2_log_interval_ms = duration;
    }
    else if (!strcmp(op, "v2_log_status") && o->n == 1u)
    {
        strcpy(command, "LOG?\n");
        d->b_v2_pending_kind = B_V2_PENDING_LOG_STATUS;
    }
    else if (!strcmp(op, "v2_log_dump") && o->n == 3u && num(o, "offset", 0u, 3999u, &offset) &&
             num(o, "count", 1u, 24u, &count) && offset + count <= d->b_v2_log_got)
    {
        snprintf(command, capacity, "LDUMP %u %u\n", (unsigned)offset, (unsigned)count);
        d->b_v2_pending_kind = B_V2_PENDING_LOG_DUMP;
        d->b_v2_pending_count = count;
    }
    else if (!strcmp(op, "v2_log_stop") && o->n == 1u)
    {
        strcpy(command, "LOG STOP\n");
        d->b_v2_pending_kind = B_V2_PENDING_LOG_STOP;
    }
#endif
    else if (!strcmp(op, "v2_events") && o->n == 1u)
    {
        strcpy(command, "EVT?\n");
        d->b_v2_pending_kind = B_V2_PENDING_EVENTS;
    }
    else if (!strcmp(op, "v2_events") && o->n == 3u && num(o, "first", 0u, INT32_MAX, &first) &&
             num(o, "count", 1u, 8u, &count))
    {
        snprintf(command, capacity, "EVT? %u %u\n", (unsigned)first, (unsigned)count);
        d->b_v2_pending_kind = B_V2_PENDING_EVENTS;
    }
    else if (o->n == 1u)
    {
        static const struct
        {
            const char *op;
            const char *command;
            uint8_t kind;
        } queries[] = {{"v2_info", "INFO?\n", B_V2_PENDING_INFO},
                       {"v2_crc", "CRC?\n", B_V2_PENDING_CRC},
                       {"v2_temp", "TEMP?\n", B_V2_PENDING_TEMP},
                       {"v2_counters", "CNT?\n", B_V2_PENDING_COUNTERS},
                       {"v2_selftest", "SELFTEST\n", B_V2_PENDING_SELFTEST}};
        unsigned i;
        for (i = 0u; i < sizeof queries / sizeof queries[0]; ++i)
        {
            if (!strcmp(op, queries[i].op))
            {
                strcpy(command, queries[i].command);
                d->b_v2_pending_kind = queries[i].kind;
                break;
            }
        }
    }
    return *command != '\0';
}
#endif
#if defined(PICO_V61_CONNECTED_V61_A)
enum connected_a_pending
{
    A_PENDING_NONE,
    A_PENDING_STATUS,
    A_PENDING_CONFIG,
    A_PENDING_PERIOD,
    A_PENDING_LIMITS,
    A_PENDING_COMMIT,
    A_PENDING_READBACK,
    A_PENDING_RUN,
    A_PENDING_HRPWM,
    A_PENDING_PRESET,
    A_PENDING_PROFILE,
    A_PENDING_PROFILE_CLEAR,
    A_PENDING_PRESET_PLAY,
    A_PENDING_CLONE_STATUS,
    A_PENDING_CLONE_CAPTURE,
    A_PENDING_CLONE_RUN,
    A_PENDING_CLONE_SYNC,
    A_PENDING_CLONE_SHIFT,
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    A_PENDING_DIAG_CONFIG,
    A_PENDING_DIAG_START,
    A_PENDING_DIAG_STATUS,
    A_PENDING_DIAG_PAGE,
    A_PENDING_DIAG_CANCEL,
    A_PENDING_CLONE_FOLLOW_RUN,
    A_PENDING_CLONE_FOLLOW_STATUS,
#endif
    A_PENDING_CLONE_TRAIN_STATUS,
    A_PENDING_CLONE_TRAIN,
    A_PENDING_CLONE_SWEEP_STATUS,
    A_PENDING_CLONE_SWEEP_CONFIG,
    A_PENDING_CLONE_SWEEP_COMMIT,
    A_PENDING_CLONE_SWEEP_RUN,
    A_PENDING_CLONE_SWEEP_CANCEL,
    A_PENDING_DAC_STATUS,
    A_PENDING_DAC_SET,
    A_PENDING_DAC_SENSE,
    A_PENDING_DAC_PULSE,
    A_PENDING_DAC_OFF,
    A_PENDING_CAMP_STATUS,
    A_PENDING_CAMP_CONFIG,
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    A_PENDING_CAMP_COMMIT_RAM,
    A_PENDING_CAMP_OFFSET,
    A_PENDING_CAMP_PWM_PLAN_US,
    A_PENDING_CAMP_OFFSET_US,
    A_PENDING_CAMP_US_PLAN_READBACK,
    A_PENDING_CAMP_US_AXIS_CONFIG,
    A_PENDING_CAMP_US_AXIS_READBACK,
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    A_PENDING_CAMP_SHAPE_PLAN,
    A_PENDING_CAMP_SHAPE_TIMING,
    A_PENDING_CAMP_SHAPE_ANCHOR,
    A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR,
    A_PENDING_CAMP_SHAPE_LATENESS,
    A_PENDING_CAMP_SHAPE_COMPILE,
    A_PENDING_CAMP_SHAPE_READBACK,
    A_PENDING_CAMP_SHAPE_ANCHOR_READBACK,
    A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR_READBACK,
    A_PENDING_CAMP_SHAPE_AXIS,
    A_PENDING_CAMP_SHAPE_AXIS_READBACK,
    A_PENDING_CAMP_SHAPE_AXIS_CLEAR,
    A_PENDING_CAMP_SHAPE_GRID_READBACK,
#endif
    A_PENDING_CAMP_PRED_LEGACY,
    A_PENDING_CAMP_PRED_MODE,
    A_PENDING_CAMP_PRED_READBACK,
    A_PENDING_CAMP_PATTERN,
    A_PENDING_CAMP_PATTERN_HIGH,
    A_PENDING_CAMP_PERIOD_STEP,
    A_PENDING_CAMP_PATTERN_READBACK,
    A_PENDING_CAMP_RULE_BEGIN,
    A_PENDING_CAMP_RULE_NODE,
    A_PENDING_CAMP_RULE_STAGE,
    A_PENDING_CAMP_RULE_NODE_READBACK,
    A_PENDING_CAMP_RULE_STAGE_READBACK,
    A_PENDING_CAMP_RULE_SUMMARY_READBACK,
    A_PENDING_CAMP_RESPONSE_BEGIN,
    A_PENDING_CAMP_RESPONSE_NODE,
    A_PENDING_CAMP_RESPONSE_NODE_READBACK,
    A_PENDING_CAMP_RESPONSE_SUMMARY_READBACK,
#endif
    A_PENDING_CAMP_RUN,
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    A_PENDING_CAMP_RUN_RAM,
    A_PENDING_US_STATUS,
    A_PENDING_US_RUN,
    A_PENDING_US_CANCEL,
    A_PENDING_PERIOD_STATUS,
    A_PENDING_PERIOD_BEGIN,
    A_PENDING_PERIOD_STEP,
    A_PENDING_PERIOD_COMMIT,
    A_PENDING_PMBUS_STATUS,
    A_PENDING_PMBUS_DRY_RUN,
    A_PENDING_TIMING_STATUS,
#endif
    A_PENDING_CAMP_CANCEL,
    A_PENDING_CAMP_LOG,
    A_PENDING_CAMP_CLEAR,
    A_PENDING_FLASH_STATUS,
    A_PENDING_FLASH_LOG,
    A_PENDING_FLASH_DIAG,
    A_PENDING_STOP
};
#if defined(PICO_V61_CONNECTED_DUAL_B)
enum dual_b_dac_pending
{
    B_DAC_PENDING_NONE,
    B_DAC_PENDING_STATUS,
    B_DAC_PENDING_TABLE_BEGIN,
    B_DAC_PENDING_TABLE_SET,
    B_DAC_PENDING_TABLE_COMMIT,
    B_DAC_PENDING_PROGRAM_BEGIN,
    B_DAC_PENDING_PROGRAM_SEGMENT,
    B_DAC_PENDING_PROGRAM_COMMIT,
    B_DAC_PENDING_PROGRAM_READBACK,
    B_DAC_PENDING_PROGRAM_RUN,
    B_DAC_PENDING_PROGRAM_STOP
};
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
enum dev_b_target_pending
{
    B_TARGET_PENDING_NONE,
    B_TARGET_PENDING_CONFIG,
    B_TARGET_PENDING_RUN,
    B_TARGET_PENDING_STATUS,
    B_TARGET_PENDING_STOP,
    B_TARGET_PENDING_ATTEMPT
};
enum dev_b_loader_mode
{
    B_LOADER_APP_NEW,
    B_LOADER_APP_OLD,
    B_LOADER_TBOOT
};
enum dev_b_loader_pending
{
    B_LOADER_PENDING_NONE,
    B_LOADER_PENDING_IDENTITY,
    B_LOADER_PENDING_SOURCE_OFF,
    B_LOADER_PENDING_BOOT_ACK,
    B_LOADER_PENDING_ENTER_DELAY,
    B_LOADER_PENDING_ENTER_ID,
    B_LOADER_PENDING_ERASE,
    B_LOADER_PENDING_WRITE,
    B_LOADER_PENDING_CRC,
    B_LOADER_PENDING_GO_ACK,
    B_LOADER_PENDING_GO_DELAY,
    B_LOADER_PENDING_GO_ID
};
#endif
#endif
static uint32_t connected_table_crc(const struct bridge_device *d, uint32_t bank)
{
    uint8_t bytes[4u + 64u * 2u];
    uint32_t index;
    put32(bytes, d->a_table_length[bank]);
    for (index = 0u; index < d->a_table_length[bank]; ++index)
    {
        put16(bytes + 4u + (size_t)index * 2u, d->a_table_values[bank][index]);
    }
    return bridge_crc32(bytes, 4u + d->a_table_length[bank] * 2u);
}
static uint32_t connected_program_crc(const struct bridge_device *d)
{
    uint8_t bytes[4u + 8u * 9u * 4u];
    uint32_t index;
    size_t at = 0u;
    put32(bytes + at, d->a_segment_count);
    at += 4u;
    for (index = 0u; index < d->a_segment_count; ++index)
    {
        const struct connected_a_segment *s = &d->a_segments[index];
        const uint32_t words[9] = {s->bank,        s->period_ms,   s->low_code,
                                   s->high_code,   s->phase,       s->interpolation,
                                   s->repetitions, s->duration_ms, d->a_table_crc[s->bank]};
        unsigned word;
        for (word = 0u; word < 9u; ++word)
        {
            put32(bytes + at, words[word]);
            at += 4u;
        }
    }
    return bridge_crc32(bytes, at);
}
static bool connected_b_ready(const struct bridge *b, uint64_t now)
{
    const struct bridge_device *d = &b->devices[BRIDGE_B];
    uint64_t age_limit;
    if (!d->opened || !d->verified || !d->running || !d->b_streaming || d->pending_start ||
        d->b_interval_ms < 10u || d->b_interval_ms > 1000u || d->b_mask != 7u ||
        !b->b_good_since_start || !b->b_start_confirmed || b->b_interlock_failed ||
        b->dropped_packets != b->b_drop_baseline || b->uart_crc_errors != b->b_crc_baseline)
    {
        return false;
    }
    age_limit = (uint64_t)d->b_interval_ms * UINT64_C(3000) + UINT64_C(500000);
    return now >= b->b_last_good_us && now - b->b_last_good_us <= age_limit;
}
#if defined(PICO_V62_CONNECTED_A)
static bool connected_b_clone_source_ready(const struct bridge *b, uint64_t now,
                                           uint32_t minimum_lease_ms)
{
    const struct bridge_device *d = &b->devices[BRIDGE_B];
    uint64_t required_us = (uint64_t)minimum_lease_ms * UINT64_C(1000);
    return d->opened && d->verified && !d->running &&
           (!d->pending || d->b_dac_pending_kind == B_DAC_PENDING_STATUS ||
            d->b_v2_pending_kind == B_V2_PENDING_METER
#if defined(PICO_V74_MEASURE)
            || d->b_v2_pending_kind == B_V2_PENDING_DELAY ||
            d->b_v2_pending_kind == B_V2_PENDING_CAPTURE
#endif
            ) &&
           !d->b_dac_program_running && d->b_source_lease_active && d->b_gpu_on &&
           now >= d->b_gpu_checked_us && now - d->b_gpu_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
           d->b_source_lease_until_us > now && d->b_source_lease_until_us - now >= required_us;
}
#if defined(PICO_V76_CONNECTED_A)
static bool connected_b_clone_source_lease_live(const struct bridge *b, uint64_t now)
{
    const struct bridge_device *d = &b->devices[BRIDGE_B];

    /* Board B enforces its own finite source lease. The Board A finite train
       must not depend on periodic host refreshes of a Pico status cache. */
    return d->opened && d->verified && !d->running && !d->b_dac_program_running &&
           d->b_source_lease_active && d->b_gpu_on && d->b_source_lease_until_us > now;
}
#endif
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
static bool dual_a_safe_for_b(const struct bridge *b, uint64_t now)
{
    const struct bridge_device *a = &b->devices[BRIDGE_A];
    return a->opened && a->verified && !a->pending && !a->running && a->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
           !a->a_campaign_active &&
#endif
           a->a_status_fresh && now >= a->a_status_checked_us &&
           now - a->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US;
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dual_a_campaign_running_for_watch(const struct bridge *b, uint64_t now)
{
    const struct bridge_device *a = &b->devices[BRIDGE_A];

    return a->opened && a->verified && !a->pending && !a->running && a->a_campaign_active &&
           a->a_campaign_ram_mode && a->a_campaign_ram_log_volatile &&
           a->a_campaign_running_checked_us != 0u && now >= a->a_campaign_running_checked_us &&
           now - a->a_campaign_running_checked_us <= BRIDGE_A_STATUS_FRESH_US;
}
#endif
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static void connected_a_rule_reset(struct bridge_device *d)
{
    d->a_rule_node_count = 0u;
    d->a_rule_stage_count = 0u;
    d->a_rule_timeout_ms = 0u;
    d->a_rule_node_mask = 0u;
    d->a_rule_node_readback_mask = 0u;
    d->a_rule_stage_mask = 0u;
    d->a_rule_stage_readback_mask = 0u;
    d->a_rule_summary_verified = false;
    memset(d->a_rule_nodes, 0, sizeof d->a_rule_nodes);
    memset(d->a_rule_stages, 0, sizeof d->a_rule_stages);
    memset(d->a_rule_pending, 0, sizeof d->a_rule_pending);
}
static uint32_t connected_a_rule_hash_word(uint32_t hash, uint32_t value)
{
    return (hash ^ value) * 16777619u;
}
static uint32_t connected_a_u32_distance(uint32_t left, uint32_t right)
{
    return left > right ? left - right : right - left;
}
static uint32_t connected_a_rule_hash(const struct bridge_device *d)
{
    uint32_t hash = 2166136261u;
    uint32_t index;
    uint32_t field_index;

    hash = connected_a_rule_hash_word(hash, d->a_rule_node_count);
    hash = connected_a_rule_hash_word(hash, d->a_rule_stage_count);
    hash = connected_a_rule_hash_word(hash, d->a_rule_timeout_ms);
    for (index = 0u; index < d->a_rule_node_count; ++index)
    {
        for (field_index = 0u; field_index < 6u; ++field_index)
            hash = connected_a_rule_hash_word(hash, d->a_rule_nodes[index][field_index]);
    }
    for (index = 0u; index < d->a_rule_stage_count; ++index)
    {
        for (field_index = 0u; field_index < 4u; ++field_index)
            hash = connected_a_rule_hash_word(hash, d->a_rule_stages[index][field_index]);
    }
    return hash;
}
static bool connected_a_rule_elements_readback_complete(const struct bridge_device *d)
{
    uint32_t nodes;
    uint32_t stages;

    if (d->a_rule_node_count == 0u)
        return true;
    if (d->a_rule_node_count > 32u || d->a_rule_stage_count == 0u || d->a_rule_stage_count > 8u)
        return false;
    nodes = d->a_rule_node_count == 32u ? UINT32_MAX : (1u << d->a_rule_node_count) - 1u;
    stages = (1u << d->a_rule_stage_count) - 1u;
    return d->a_rule_node_mask == nodes && d->a_rule_node_readback_mask == nodes &&
           (uint32_t)d->a_rule_stage_mask == stages &&
           (uint32_t)d->a_rule_stage_readback_mask == stages;
}
static bool connected_a_rule_readback_complete(const struct bridge_device *d)
{
    return connected_a_rule_elements_readback_complete(d) &&
           (d->a_rule_node_count == 0u || d->a_rule_summary_verified);
}
static void connected_a_response_reset(struct bridge_device *d)
{
    d->a_response_active = false;
    d->a_response_summary_verified = false;
    d->a_response_node_count = 0u;
    d->a_response_node_mask = 0u;
    d->a_response_readback_mask = 0u;
    memset(d->a_response_config, 0, sizeof d->a_response_config);
    memset(d->a_response_config_pending, 0, sizeof d->a_response_config_pending);
    memset(d->a_response_nodes, 0, sizeof d->a_response_nodes);
    memset(d->a_response_node_pending, 0, sizeof d->a_response_node_pending);
}
static uint32_t connected_a_response_hash(const struct bridge_device *d)
{
    uint32_t hash = 2166136261u;
    uint32_t index;
    uint32_t field_index;

    for (field_index = 0u; field_index < 4u; ++field_index)
        hash = connected_a_rule_hash_word(hash, d->a_response_config[field_index]);
    for (index = 0u; index < d->a_response_node_count; ++index)
    {
        for (field_index = 0u; field_index < 5u; ++field_index)
            hash = connected_a_rule_hash_word(hash, d->a_response_nodes[index][field_index]);
    }
    return hash;
}
static bool connected_a_response_elements_readback_complete(const struct bridge_device *d)
{
    uint32_t expected;

    if (!d->a_response_active)
        return true;
    if (d->a_response_node_count == 0u || d->a_response_node_count > 32u)
        return false;
    expected = d->a_response_node_count == 32u ? UINT32_MAX : (1u << d->a_response_node_count) - 1u;
    return d->a_response_node_mask == expected && d->a_response_readback_mask == expected;
}
static bool connected_a_response_readback_complete(const struct bridge_device *d)
{
    return connected_a_response_elements_readback_complete(d) &&
           (!d->a_response_active || d->a_response_summary_verified);
}
static bool connected_a_response_node_valid(uint32_t kind, int32_t lower, int32_t upper,
                                            uint32_t run_length, uint32_t maximum_gap_ms,
                                            uint32_t timeout_ms)
{
    if (kind == 1u)
        return lower >= 0 && lower <= upper && upper <= 7200 && run_length == 0u &&
               maximum_gap_ms == 0u;
    if (kind == 2u)
        return lower >= -7200 && lower <= upper && upper <= 7200 && run_length == 0u &&
               maximum_gap_ms == 0u;
    /* PA10 is Board A's interlock; it is not admitted as a target outcome. */
    if (kind == 4u)
        return lower >= 0 && lower <= upper && (uint32_t)upper < timeout_ms && run_length == 0u &&
               maximum_gap_ms == 0u;
    if (kind == 5u)
        return lower >= 0 && lower <= upper && upper <= 7200 && run_length >= 2u &&
               run_length <= 5000u && maximum_gap_ms >= 1u && maximum_gap_ms <= 5000u;
    return kind >= 6u && kind <= 8u && lower == 0 && upper == 0 && run_length == 0u &&
           maximum_gap_ms == 0u;
}
static void connected_a_pattern_reset(struct bridge_device *d)
{
    connected_a_rule_reset(d);
    connected_a_response_reset(d);
    d->a_predicate_mode_active = false;
    d->a_predicate_mode_verified = false;
    memset(d->a_predicate_mode_values, 0, sizeof d->a_predicate_mode_values);
    memset(d->a_predicate_mode_pending, 0, sizeof d->a_predicate_mode_pending);
    d->a_pwm_pattern_count = 0u;
    d->a_pwm_pattern_high_mask = 0u;
    d->a_pwm_pattern_period_mask = 0u;
    d->a_pwm_pattern_readback_mask = 0u;
    memset(d->a_pwm_pattern_high_min, 0, sizeof d->a_pwm_pattern_high_min);
    memset(d->a_pwm_pattern_high_max, 0, sizeof d->a_pwm_pattern_high_max);
    memset(d->a_pwm_pattern_period_min, 0, sizeof d->a_pwm_pattern_period_min);
    memset(d->a_pwm_pattern_period_max, 0, sizeof d->a_pwm_pattern_period_max);
    d->a_pwm_pending_min = 0u;
    d->a_pwm_pending_max = 0u;
}
static bool connected_a_pattern_readback_complete(const struct bridge_device *d)
{
    uint32_t all_steps;
    if (d->a_pwm_pattern_count == 0u)
        return true;
    if (d->a_pwm_pattern_count > BRIDGE_A_PWM_PATTERN_MAX_STEPS)
        return false;
    all_steps = (1u << d->a_pwm_pattern_count) - 1u;
    return (uint32_t)d->a_pwm_pattern_high_mask == all_steps &&
           (uint32_t)d->a_pwm_pattern_readback_mask == all_steps;
}
static const char *const connected_a_us_axis_names[BRIDGE_A_US_AXIS_MAX] = {
    "baseline_code", "delta_code", "delay_us", "offset_us",
    "width_us",      "gap_us",     "count",    "lease_ms"};

static void connected_a_us_axis_bounds(unsigned field_index, int32_t *minimum, int32_t *maximum)
{
    static const int32_t minima[BRIDGE_A_US_AXIS_MAX] = {1, -4093, 0, -58000, 20, 0, 1, 100};
    static const int32_t maxima[BRIDGE_A_US_AXIS_MAX] = {4094,  4093,  58000, 58000,
                                                         10000, 10000, 64,    1000};
    *minimum = minima[field_index];
    *maximum = maxima[field_index];
}

static void connected_a_us_axes_reset(struct bridge_device *d)
{
    d->a_campaign_us_axis_count = 0u;
    d->a_campaign_us_axis_readback_mask = 0u;
    memset(d->a_campaign_us_axis_field, 0, sizeof d->a_campaign_us_axis_field);
    memset(d->a_campaign_us_axis_first, 0, sizeof d->a_campaign_us_axis_first);
    memset(d->a_campaign_us_axis_step, 0, sizeof d->a_campaign_us_axis_step);
    memset(d->a_campaign_us_axis_choices, 0, sizeof d->a_campaign_us_axis_choices);
}

static bool connected_a_us_axes_readback_complete(const struct bridge_device *d)
{
    uint32_t expected;
    if (d->a_campaign_us_axis_count > BRIDGE_A_US_AXIS_MAX)
        return false;
    expected = (1u << d->a_campaign_us_axis_count) - 1u;
    return d->a_campaign_us_axis_readback_mask == expected;
}

#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
static const char *const connected_a_shape_axis_names[7] = {
    "baseline_code",     "delta_code",  "delay_us", "offset_us",
    "burst_interval_us", "burst_count", "lease_ms"};

static const char *const connected_a_shape_sweep_names[16] = {
    "kind",   "baseline_code", "delta_code",   "delay_us",         "offset_us", "width_us",
    "gap_us", "pulse_count",   "interval_us",  "burst_count",      "lease_ms",  "max_lateness_us",
    "steps",  "anchor_count",  "anchor_at_us", "anchor_delta_code"};

static const int32_t connected_a_shape_sweep_minima[16] = {1, 1, -4095, 0, -58000, 40, 0, 1,
                                                           0, 1, 100,   0, 0,      0,  0, -4095};
static const int32_t connected_a_shape_sweep_maxima[16] = {
    4, 4094, 4095, 58000, 58000, 10000, 10000, 16, 10000, 8, 1000, 10, 8, 8, 9999, 4095};

static void connected_a_shape_sweep_reset(struct bridge_device *d)
{
    d->a_shape_sweep_axis_count = 0u;
    d->a_shape_sweep_axis_readback_mask = 0u;
    d->a_shape_sweep_total = 0u;
    d->a_shape_sweep_grid_verified = false;
    memset(d->a_shape_sweep_axis_field, 0, sizeof d->a_shape_sweep_axis_field);
    memset(d->a_shape_sweep_axis_anchor, 0, sizeof d->a_shape_sweep_axis_anchor);
    memset(d->a_shape_sweep_axis_choices, 0, sizeof d->a_shape_sweep_axis_choices);
    memset(d->a_shape_sweep_axis_first, 0, sizeof d->a_shape_sweep_axis_first);
    memset(d->a_shape_sweep_axis_step, 0, sizeof d->a_shape_sweep_axis_step);
}

static bool connected_a_shape_sweep_axes_verified(const struct bridge_device *d)
{
    uint32_t expected;

    if (d->a_shape_sweep_axis_count == 0u || d->a_shape_sweep_axis_count > 8u)
        return false;
    expected = (1u << d->a_shape_sweep_axis_count) - 1u;
    return (uint32_t)d->a_shape_sweep_axis_readback_mask == expected;
}

static uint32_t connected_a_shape_sweep_product(const struct bridge_device *d)
{
    uint32_t total = 1u;
    uint32_t index;

    for (index = 0u; index < d->a_shape_sweep_axis_count; ++index)
    {
        if (d->a_shape_sweep_axis_choices[index] == 0u ||
            total > 64u / d->a_shape_sweep_axis_choices[index])
            return 0u;
        total *= d->a_shape_sweep_axis_choices[index];
    }
    return total;
}

static void connected_a_shape_reset(struct bridge_device *d)
{
    connected_a_shape_sweep_reset(d);
    d->a_shape_kind = 0u;
    d->a_shape_steps = 0u;
    d->a_shape_baseline_code = 0u;
    d->a_shape_delta_code = 0;
    d->a_shape_delay_us = 0u;
    d->a_shape_offset_us = 0;
    d->a_shape_width_us = 0u;
    d->a_shape_gap_us = 0u;
    d->a_shape_pulse_count = 0u;
    d->a_shape_interval_us = 0u;
    d->a_shape_burst_count = 0u;
    d->a_shape_lease_ms = 0u;
    d->a_shape_max_lateness_us = 0u;
    d->a_shape_anchor_count = 0u;
    d->a_shape_events = 0u;
    d->a_shape_anchor_readback_mask = 0u;
    d->a_shape_anchor_config_mask = 0u;
    d->a_shape_staged = false;
    d->a_shape_compiled = false;
    d->a_shape_plan_verified = false;
    memset(d->a_shape_anchor_at_us, 0, sizeof d->a_shape_anchor_at_us);
    memset(d->a_shape_anchor_delta_code, 0, sizeof d->a_shape_anchor_delta_code);
}

static void connected_a_shape_invalidate(struct bridge_device *d)
{
    connected_a_shape_sweep_reset(d);
    d->a_shape_compiled = false;
    d->a_shape_plan_verified = false;
    d->a_shape_events = 0u;
    d->a_shape_anchor_readback_mask = 0u;
    d->a_campaign_plan_seen = false;
    d->a_campaign_us_plan = false;
    d->a_campaign_us_plan_verified = false;
    d->a_campaign_ram_mode = false;
    d->a_campaign_ram_committed = false;
    connected_a_us_axes_reset(d);
    connected_a_pattern_reset(d);
}

static uint32_t connected_a_shape_events(const struct bridge_device *d)
{
    uint32_t points_per_pulse;
    uint32_t points;
    int64_t action;
    int64_t first;
    uint64_t period;
    uint64_t last;

    if (!d->a_shape_staged || d->a_shape_pulse_count < 1u || d->a_shape_pulse_count > 16u ||
        d->a_shape_burst_count < 1u || d->a_shape_burst_count > 8u || d->a_shape_width_us < 40u ||
        d->a_shape_width_us > 10000u || d->a_shape_gap_us > 10000u ||
        d->a_shape_interval_us > 10000u ||
        (d->a_shape_pulse_count == 1u && d->a_shape_gap_us != 0u) ||
        (d->a_shape_pulse_count > 1u && d->a_shape_gap_us < 20u) ||
        (d->a_shape_burst_count == 1u && d->a_shape_interval_us != 0u) ||
        (d->a_shape_burst_count > 1u && d->a_shape_interval_us < 20u) ||
        d->a_shape_baseline_code < 1u || d->a_shape_baseline_code > 4094u)
        return 0u;
    action = (int64_t)d->a_shape_baseline_code + d->a_shape_delta_code;
    if (d->a_shape_kind == 1u)
    {
        if (d->a_shape_steps != 0u || d->a_shape_anchor_count != 0u || d->a_shape_delta_code == 0 ||
            action < 1 || action > 4094)
            return 0u;
        points_per_pulse = 1u;
    }
    else if (d->a_shape_kind == 2u || d->a_shape_kind == 3u)
    {
        uint32_t divisor;
        uint32_t amplitude;
        amplitude = (uint32_t)(d->a_shape_delta_code < 0 ? -(int64_t)d->a_shape_delta_code
                                                         : d->a_shape_delta_code);
        divisor = d->a_shape_kind == 2u ? d->a_shape_steps : 2u * d->a_shape_steps;
        if (d->a_shape_steps < 2u || d->a_shape_steps > 8u || d->a_shape_anchor_count != 0u ||
            amplitude < d->a_shape_steps || action < 1 || action > 4094 || divisor == 0u ||
            d->a_shape_width_us % divisor != 0u || d->a_shape_width_us / divisor < 20u)
            return 0u;
        points_per_pulse = divisor;
    }
    else if (d->a_shape_kind == 4u)
    {
        uint32_t index;
        if (d->a_shape_steps != 0u || d->a_shape_anchor_count < 1u ||
            d->a_shape_anchor_count > 8u || d->a_shape_anchor_at_us[0] != 0u)
            return 0u;
        for (index = 0u; index < d->a_shape_anchor_count; ++index)
        {
            if (d->a_shape_anchor_at_us[index] >= d->a_shape_width_us ||
                (index > 0u &&
                 (d->a_shape_anchor_at_us[index] <= d->a_shape_anchor_at_us[index - 1u] ||
                  d->a_shape_anchor_at_us[index] - d->a_shape_anchor_at_us[index - 1u] < 20u)))
                return 0u;
            action = (int64_t)d->a_shape_baseline_code + d->a_shape_delta_code +
                     d->a_shape_anchor_delta_code[index];
            if (action < 1 || action > 4094)
                return 0u;
        }
        if (d->a_shape_width_us - d->a_shape_anchor_at_us[d->a_shape_anchor_count - 1u] < 20u)
            return 0u;
        points_per_pulse = d->a_shape_anchor_count;
    }
    else
        return 0u;
    points = d->a_shape_pulse_count * points_per_pulse + d->a_shape_pulse_count - 1u;
    if (points > 32u || (points + 1u) * d->a_shape_burst_count > 128u)
        return 0u;
    first = (int64_t)d->a_shape_delay_us + d->a_shape_offset_us;
    if (first < 100)
        return 0u;
    period = (uint64_t)d->a_shape_pulse_count * d->a_shape_width_us +
             (uint64_t)(d->a_shape_pulse_count - 1u) * d->a_shape_gap_us;
    last = (uint64_t)first + (uint64_t)d->a_shape_burst_count * period +
           (uint64_t)(d->a_shape_burst_count - 1u) * d->a_shape_interval_us;
    if (last > 59000u)
        return 0u;
    return (points + 1u) * d->a_shape_burst_count;
}

static const char *connected_a_shape_axis_name(unsigned index)
{
    return index < 7u ? connected_a_shape_axis_names[index] : NULL;
}

static void connected_a_shape_axis_bounds(unsigned index, int32_t *minimum, int32_t *maximum)
{
    static const int32_t minima[7] = {1, -4093, 0, -58000, 0, 1, 100};
    static const int32_t maxima[7] = {4094, 4093, 58000, 58000, 10000, 8, 1000};
    *minimum = minima[index];
    *maximum = maxima[index];
}

static bool connected_a_shape_readback_complete(const struct bridge_device *d)
{
    uint32_t expected;
    if (!d->a_shape_compiled)
        return true;
    if (!d->a_shape_plan_verified || d->a_shape_anchor_count > 8u)
        return false;
    expected = (1u << d->a_shape_anchor_count) - 1u;
    return ((uint32_t)d->a_shape_anchor_readback_mask & expected) == expected;
}
#endif

static bool connected_a_us_response_has_sense_node(const struct bridge_device *d)
{
    uint32_t index;
    if (!d->a_response_active || d->a_response_node_count > 32u)
        return false;
    for (index = 0u; index < d->a_response_node_count; ++index)
    {
        uint32_t kind = d->a_response_nodes[index][0];
        if ((d->a_response_node_mask & (1u << index)) != 0u &&
            (kind == 1u || kind == 2u || kind == 5u))
            return true;
    }
    return false;
}
#endif
static void connected_a_invalidate(struct bridge_device *d)
{
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    d->a_period_step_count = 0u;
    d->a_period_steps_staged = 0u;
    d->a_period_last_end = 0u;
    d->a_period_lease_periods = 0u;
    d->a_period_minimum_code = 0u;
    d->a_period_maximum_code = 0u;
    d->a_period_pending_end = 0u;
    d->a_period_ready = false;
    d->a_diag_id = 0u;
    d->a_diag_interval_ms = 0u;
    d->a_diag_expected = 0u;
    d->a_diag_low_code = 0u;
    d->a_diag_high_code = 0u;
    d->a_diag_count = 0u;
    d->a_diag_crc = 0u;
    d->a_diag_below = 0u;
    d->a_diag_above = 0u;
    d->a_diag_pending_page = 0u;
    d->a_diag_next_page = 0u;
    d->a_diag_state = 0u;
    d->a_diag_configured = false;
    d->a_diag_running = false;
    d->a_diag_terminal = false;
    d->a_diag_counts_valid = false;
    memset(d->a_diag_code, 0, sizeof d->a_diag_code);
    memset(d->a_diag_tick_ms, 0, sizeof d->a_diag_tick_ms);
    connected_a_pattern_reset(d);
    d->a_campaign_plan_seen = false;
    d->a_campaign_us_plan = false;
    d->a_campaign_us_plan_verified = false;
    d->a_campaign_us_baseline_code = 0u;
    d->a_campaign_us_delta_code = 0;
    d->a_campaign_us_delay_us = 0u;
    d->a_campaign_us_offset_us = 0;
    d->a_campaign_us_width_us = 0u;
    d->a_campaign_us_gap_us = 0u;
    d->a_campaign_us_count = 0u;
    d->a_campaign_us_lease_ms = 0u;
    connected_a_us_axes_reset(d);
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    connected_a_shape_reset(d);
#endif
    d->a_campaign_active = false;
    d->a_campaign_running_checked_us = 0u;
    d->a_campaign_ram_mode = false;
    d->a_campaign_ram_committed = false;
    d->a_campaign_ram_log_volatile = false;
    d->a_campaign_ram_flash_used = 0u;
    d->a_us_count = 0u;
    d->a_us_applied = 0u;
    d->a_us_terminal = 0u;
    d->a_us_supported = false;
    d->a_us_active = false;
#endif
    d->a_status_safe = false;
    d->a_status_fresh = false;
    d->a_pa10_high = false;
    d->a_output_unwired = false;
    d->a_status_checked_us = 0u;
    d->a_program_ready = false;
    d->a_program_readback = false;
    d->a_table_committed_mask = 0u;
    memset(d->a_table_length, 0, sizeof d->a_table_length);
    memset(d->a_table_written, 0, sizeof d->a_table_written);
    memset(d->a_table_crc, 0, sizeof d->a_table_crc);
    d->a_segment_count = 0u;
    d->a_segment_written_mask = 0u;
    d->a_program_crc = 0u;
    d->a_program_duration_ms = 0u;
    d->a_preset_code = 0u;
    d->a_preset_mode = 0u;
    d->a_preset_confirmed = false;
    d->a_preset_readback = false;
}
static bool connected_a_command(struct bridge *b, struct bridge_device *d, const struct object *o,
                                const char *op, char *command, size_t capacity, uint64_t now)
{
    uint32_t a, c, e, f, g, h, i, j, k;
    uint32_t total;
    unsigned index;
    bool unwired_program = !strcmp(op, "run_program_unwired");
    bool wired_program = !strcmp(op, "run_program");
    bool unwired_hrpwm = !strcmp(op, "run_hrpwm_unwired");
    bool wired_hrpwm = !strcmp(op, "run_hrpwm");
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    int32_t us_delta, us_offset;
    uint32_t us_baseline, us_delay, us_width, us_gap, us_count, us_lease, us_ack;
    int32_t us_first;
    uint64_t us_end;
    const struct bridge_device *us_source = &b->devices[BRIDGE_B];
    bool follow_identity = !strcmp(op, "clone_follow_unwired");
    bool follow_extend = !strcmp(op, "clone_follow_extend_unwired");
#endif
#if defined(PICO_V62_CONNECTED_A)
    bool clone_sync = false;
    bool clone_shift = false;
#if defined(PICO_V75_CONNECTED_A)
    clone_sync = !strcmp(op, "clone_sync_unwired");
    clone_shift = !strcmp(op, "clone_shift_unwired");
#endif
    bool clone_unwired = !strcmp(op, "clone_run_unwired") || clone_sync || clone_shift;
    bool clone_wired = !strcmp(op, "clone_run");
#endif
    d->a_pending_kind = A_PENDING_NONE;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (d->a_us_active && strcmp(op, "a_us_status") != 0 && strcmp(op, "a_us_cancel") != 0)
        return false;
    if (!strcmp(op, "a_period_status") && o->n == 1u)
    {
        strcpy(command, "FI_PERIOD?\n");
        d->a_pending_kind = A_PENDING_PERIOD_STATUS;
        return true;
    }
    if (!strcmp(op, "a_pmbus_status") && o->n == 1u)
    {
        strcpy(command, "FI_PMBUS?\n");
        d->a_pending_kind = A_PENDING_PMBUS_STATUS;
        return true;
    }
    if (!strcmp(op, "a_timing_status") && o->n == 1u)
    {
        strcpy(command, "CNT?\n");
        d->a_pending_kind = A_PENDING_TIMING_STATUS;
        return true;
    }
    if (!d->running && !d->a_campaign_active && !d->a_diag_running && d->a_status_safe &&
        d->a_status_fresh && now >= d->a_status_checked_us &&
        now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US)
    {
        if (!strcmp(op, "a_period_begin") && o->n == 7u &&
            num(o, "background_code", 1u, 4094u, &a) && num(o, "post_code", 1u, 4094u, &c) &&
            num(o, "lease_periods", 3u, 1026u, &e) && num(o, "step_count", 1u, 32u, &f) &&
            num(o, "minimum_code", 1u, 4094u, &g) && num(o, "maximum_code", g, 4094u, &h) &&
            a >= g && a <= h && c == a)
        {
            snprintf(command, capacity, "FI_PERIOD_BEGIN %u %u %u %u %u %u\n", (unsigned)a,
                     (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h);
            d->a_period_step_count = f;
            d->a_period_steps_staged = 0u;
            d->a_period_last_end = 0u;
            d->a_period_lease_periods = e;
            d->a_period_minimum_code = g;
            d->a_period_maximum_code = h;
            d->a_period_ready = false;
            d->a_pending_kind = A_PENDING_PERIOD_BEGIN;
            return true;
        }
        if (!strcmp(op, "a_period_step") && o->n == 5u && d->a_period_step_count > 0u &&
            !d->a_period_ready && num(o, "index", 0u, d->a_period_step_count - 1u, &a) &&
            num(o, "start_period", 0u, 1023u, &c) && num(o, "end_period", 1u, 1024u, &e) &&
            num(o, "duty_code", d->a_period_minimum_code, d->a_period_maximum_code, &f) &&
            a == d->a_period_steps_staged && c == d->a_period_last_end && e > c &&
            e + 2u <= d->a_period_lease_periods && d->a_period_counts >= 256u &&
            d->a_period_counts <= 65503u && (uint64_t)e * d->a_period_counts <= UINT64_C(43520000))
        {
            snprintf(command, capacity, "FI_PERIOD_STEP %u %u %u %u\n", (unsigned)a, (unsigned)c,
                     (unsigned)e, (unsigned)f);
            d->a_period_pending_end = e;
            d->a_pending_kind = A_PENDING_PERIOD_STEP;
            return true;
        }
        if (!strcmp(op, "a_period_commit") && o->n == 1u && d->a_period_step_count > 0u &&
            d->a_period_steps_staged == d->a_period_step_count && d->a_period_last_end > 0u &&
            d->a_period_last_end + 2u <= d->a_period_lease_periods && !d->a_period_ready)
        {
            strcpy(command, "FI_PERIOD_COMMIT\n");
            d->a_pending_kind = A_PENDING_PERIOD_COMMIT;
            return true;
        }
        if (!strcmp(op, "a_pmbus_dry_run") && o->n == 1u)
        {
            strcpy(command, "FI_PMBUS_DRYRUN\n");
            d->a_pending_kind = A_PENDING_PMBUS_DRY_RUN;
            return true;
        }
    }
    if (!strcmp(op, "a_us_status") && o->n == 1u && !d->a_campaign_active &&
        (!d->running || d->a_us_active))
    {
        strcpy(command, "FI_US?\n");
        d->a_pending_kind = A_PENDING_US_STATUS;
        return true;
    }
    if (!strcmp(op, "a_us_cancel") && o->n == 1u && d->a_us_active && d->running)
    {
        strcpy(command, "FI_US_CANCEL\n");
        d->a_pending_kind = A_PENDING_US_CANCEL;
        return true;
    }
    if (!strcmp(op, "a_us_run_unwired") && o->n == 10u && !d->running && !d->a_campaign_active &&
        d->a_us_supported && d->a_status_safe && d->a_status_fresh && d->a_pa10_high &&
        now >= d->a_status_checked_us && now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "ack_reduced_protection", 1u, 1u, &us_ack) &&
        num(o, "baseline_code", 1u, 4094u, &us_baseline) &&
        dev_i32_num(o, "delta_code", -4093, 4093, &us_delta) &&
        num(o, "delay_us", 0u, 58000u, &us_delay) &&
        dev_i32_num(o, "offset_us", -58000, 58000, &us_offset) &&
        num(o, "width_us", 20u, 10000u, &us_width) && num(o, "gap_us", 0u, 10000u, &us_gap) &&
        num(o, "count", 1u, 64u, &us_count) && num(o, "lease_ms", 100u, 1000u, &us_lease) &&
        d->a_period_counts >= 256u && d->a_min_counts >= 96u &&
        (int32_t)us_baseline + us_delta >= 1 && (int32_t)us_baseline + us_delta <= 4094 &&
        (us_baseline * d->a_period_counts + 2047u) / 4095u >= d->a_min_counts &&
        (us_baseline * d->a_period_counts + 2047u) / 4095u <= d->a_max_counts &&
        ((uint32_t)((int32_t)us_baseline + us_delta) * d->a_period_counts + 2047u) / 4095u >=
            d->a_min_counts &&
        ((uint32_t)((int32_t)us_baseline + us_delta) * d->a_period_counts + 2047u) / 4095u <=
            d->a_max_counts &&
        (us_count == 1u || us_gap >= 20u) && us_source->b_v2_watch_active && !us_source->pending &&
        !us_source->b_target_sim_active && us_source->b_v2_watch_deadline_us > now &&
        us_source->b_v2_watch_deadline_us - now >= UINT64_C(150000) &&
        connected_b_clone_source_ready(b, now, us_lease + 100u))
    {
        us_first = (int32_t)us_delay + us_offset;
        us_end = us_first >= 100 ? (uint64_t)us_first + us_width +
                                       (uint64_t)(us_count - 1u) * (us_width + us_gap)
                                 : UINT64_MAX;
        if (us_end <= UINT64_C(59000))
        {
            snprintf(command, capacity, "FI_US_RUN_UNWIRED 1 %u %d %u %d %u %u %u %u\n",
                     (unsigned)us_baseline, (int)us_delta, (unsigned)us_delay, (int)us_offset,
                     (unsigned)us_width, (unsigned)us_gap, (unsigned)us_count, (unsigned)us_lease);
            d->a_pending_kind = A_PENDING_US_RUN;
            d->a_us_count = us_count;
            d->a_us_active = true;
            d->a_status_safe = false;
            d->a_status_fresh = false;
            d->running = true;
            d->a_output_mode = 5u;
            d->a_output_unwired = true;
            return true;
        }
    }
    if (d->a_diag_running && strcmp(op, "a_diag_status") != 0 && strcmp(op, "a_diag_cancel") != 0)
        return false;
    if (!strcmp(op, "a_diag_config") && o->n == 5u && !d->running && !d->a_campaign_active &&
        d->a_status_safe && d->a_status_fresh && num(o, "interval_ms", 10u, 100u, &a) &&
        num(o, "count", 2u, 32u, &c) && num(o, "low_code", 0u, 4095u, &e) &&
        num(o, "high_code", e, 4095u, &f))
    {
        snprintf(command, capacity, "FI_DIAG_CFG SENSE %u %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e, (unsigned)f);
        d->a_diag_interval_ms = a;
        d->a_diag_expected = c;
        d->a_diag_low_code = e;
        d->a_diag_high_code = f;
        d->a_diag_configured = false;
        d->a_diag_terminal = false;
        d->a_diag_next_page = 0u;
        d->a_pending_kind = A_PENDING_DIAG_CONFIG;
        return true;
    }
    if (!strcmp(op, "a_diag_start") && o->n == 1u && !d->running && !d->a_campaign_active &&
        d->a_diag_configured && d->a_status_safe && d->a_status_fresh)
    {
        strcpy(command, "FI_DIAG_START\n");
        d->a_pending_kind = A_PENDING_DIAG_START;
        return true;
    }
    if (!strcmp(op, "a_diag_status") && o->n == 1u && !d->running && !d->a_campaign_active)
    {
        strcpy(command, "FI_DIAG?\n");
        d->a_pending_kind = A_PENDING_DIAG_STATUS;
        return true;
    }
    if (!strcmp(op, "a_diag_page") && o->n == 2u && !d->running && !d->a_campaign_active &&
        d->a_diag_terminal && d->a_diag_count > 0u && num(o, "page", 0u, 3u, &a) &&
        a == d->a_diag_next_page && a * 8u < d->a_diag_count)
    {
        snprintf(command, capacity, "FI_DIAG_PAGE %u\n", (unsigned)a);
        d->a_diag_pending_page = a;
        d->a_pending_kind = A_PENDING_DIAG_PAGE;
        return true;
    }
    if (!strcmp(op, "a_diag_cancel") && o->n == 1u && !d->running && !d->a_campaign_active &&
        d->a_diag_running)
    {
        strcpy(command, "FI_DIAG_CANCEL\n");
        d->a_pending_kind = A_PENDING_DIAG_CANCEL;
        return true;
    }
#endif
#if defined(PICO_V78_CONNECTED_A)
    if (!strcmp(op, "clone_sweep_status") && o->n == 1u)
    {
        strcpy(command, "FI_CLONE_SWEEP?\n");
        d->a_pending_kind = A_PENDING_CLONE_SWEEP_STATUS;
        return true;
    }
    if (!strcmp(op, "clone_sweep_base_unwired") && o->n == 10u && !d->running && d->a_status_safe &&
        d->a_status_fresh && num(o, "duration_ms", 1u, 3u, &a) &&
        num(o, "delta_counts", 96u, 4096u, &c) && num(o, "delay_ms", 0u, 4000u, &e) &&
        num(o, "width_ms", 1u, 4000u, &f) && num(o, "interval_ms", 0u, 4000u, &g) &&
        num(o, "count", 1u, 64u, &h) && num(o, "lease_ms", 100u, 30000u, &i) &&
        num(o, "ack_reduced_protection", 1u, 1u, &j))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")) &&
            (h == 1u || g > 0u) && e + h * f + (h - 1u) * g + 5u <= i)
        {
            snprintf(command, capacity, "FI_CLONE_SWEEP_BASE_UNWIRED %u %s%u %u %u %u %u %u 1\n",
                     (unsigned)a, !strcmp(direction, "down") ? "-" : "", (unsigned)c, (unsigned)e,
                     (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i);
            d->a_pending_kind = A_PENDING_CLONE_SWEEP_CONFIG;
            d->a_status_fresh = false;
            return true;
        }
    }
    if (!strcmp(op, "clone_sweep_predicate") && o->n == 4u && !d->running && d->a_status_safe &&
        num(o, "sense_min_mv", 0u, 6600u, &a) && num(o, "sense_max_mv", a, 6600u, &c) &&
        num(o, "cooldown_ms", 10u, 5000u, &e))
    {
        snprintf(command, capacity, "FI_CLONE_SWEEP_PRED %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        d->a_pending_kind = A_PENDING_CLONE_SWEEP_CONFIG;
        return true;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (!strcmp(op, "clone_sweep_predicate_mode") && o->n == 5u && !d->running &&
        d->a_status_safe && num(o, "sense_min_mv", 0u, 6600u, &a) &&
        num(o, "sense_max_mv", a, 6600u, &c) && num(o, "cooldown_ms", 10u, 5000u, &e))
    {
        const char *mode = str(o, "mode");
        if (mode && (!strcmp(mode, "inside") || !strcmp(mode, "outside") ||
                     !strcmp(mode, "at_least") || !strcmp(mode, "at_most")))
        {
            snprintf(command, capacity, "FI_CLONE_SWEEP_PRED_MODE %s %u %u %u\n", mode, (unsigned)a,
                     (unsigned)c, (unsigned)e);
            d->a_pending_kind = A_PENDING_CLONE_SWEEP_CONFIG;
            return true;
        }
    }
#endif
    if (!strcmp(op, "clone_sweep_axis") && o->n == 7u && !d->running && d->a_status_safe &&
        num(o, "field", 1u, 6u, &a) && num(o, "first", 0u, 30000u, &c) &&
        num(o, "step", 0u, 30000u, &e) && num(o, "choices", 1u, 64u, &f))
    {
        const char *first_direction = str(o, "first_direction");
        const char *step_direction = str(o, "step_direction");
        if (first_direction && step_direction &&
            (!strcmp(first_direction, "up") || !strcmp(first_direction, "down")) &&
            (!strcmp(step_direction, "up") || !strcmp(step_direction, "down")) &&
            (a == 1u || strcmp(first_direction, "up") == 0))
        {
            snprintf(command, capacity, "FI_CLONE_SWEEP_AXIS %u %s%u %s%u %u\n", (unsigned)a,
                     !strcmp(first_direction, "down") && c != 0u ? "-" : "", (unsigned)c,
                     !strcmp(step_direction, "down") && e != 0u ? "-" : "", (unsigned)e,
                     (unsigned)f);
            d->a_pending_kind = A_PENDING_CLONE_SWEEP_CONFIG;
            return true;
        }
    }
    if (!strcmp(op, "clone_sweep_commit") && o->n == 1u && !d->running && d->a_status_safe)
    {
        strcpy(command, "FI_CLONE_SWEEP_COMMIT\n");
        d->a_pending_kind = A_PENDING_CLONE_SWEEP_COMMIT;
        return true;
    }
    if (!strcmp(op, "clone_sweep_run_unwired") && o->n == 2u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_pa10_high && now >= d->a_status_checked_us &&
        now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "ack_reduced_protection", 1u, 1u, &a) &&
        connected_b_clone_source_ready(b, now, 1000u))
    {
        strcpy(command, "FI_CLONE_SWEEP_RUN_UNWIRED 1\n");
        d->a_pending_kind = A_PENDING_CLONE_SWEEP_RUN;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        d->running = true;
        d->a_output_mode = 4u;
        d->a_output_unwired = true;
        return true;
    }
    if (!strcmp(op, "clone_sweep_cancel") && o->n == 1u)
    {
        strcpy(command, "FI_CLONE_SWEEP_CANCEL\n");
        d->a_pending_kind = A_PENDING_CLONE_SWEEP_CANCEL;
        return true;
    }
#endif
#if defined(PICO_V63_CONNECTED_A)
    if (!strcmp(op, "a_dac_status") && o->n == 1u)
    {
        strcpy(command, "FI_DAC?\n");
        d->a_pending_kind = A_PENDING_DAC_STATUS;
        return true;
    }
    if (!strcmp(op, "a_dac_off") && o->n == 1u)
    {
        strcpy(command, "FI_DAC_OFF\n");
        d->a_pending_kind = A_PENDING_DAC_OFF;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        return true;
    }
    if (!strcmp(op, "a_dac_set_unwired") && o->n == 4u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_pa10_high && num(o, "millivolts", 200u, 3000u, &a) &&
        num(o, "lease_ms", 100u, 30000u, &c) && num(o, "ack_reduced_protection", 1u, 1u, &e))
    {
        snprintf(command, capacity, "FI_DAC_SET_UNWIRED %u %u 1\n", (unsigned)a, (unsigned)c);
        d->a_pending_kind = A_PENDING_DAC_SET;
        d->a_pending_value = a;
        d->a_pending_lease_ms = c;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        return true;
    }
    if (!strcmp(op, "a_dac_sense_unwired") && o->n == 10u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_pa10_high && num(o, "source_max_mv", 100u, 3200u, &c) &&
        num(o, "baseline_mv", 200u, 3000u, &e) && num(o, "gain_q16", 0u, 131072u, &f) &&
        num(o, "offset_mv", 0u, 1000u, &g) && num(o, "delay_samples", 0u, 64u, &h) &&
        num(o, "sample_ms", 1u, 100u, &i) && num(o, "lease_ms", 100u, 30000u, &j) &&
        num(o, "ack_reduced_protection", 1u, 1u, &k))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            snprintf(command, capacity, "FI_DAC_SENSE_RAW_UNWIRED %u %u %u %u %s%u %u %u %u 1\n",
                     0u, (unsigned)c, (unsigned)e, (unsigned)f,
                     !strcmp(direction, "down") && g != 0u ? "-" : "", (unsigned)g, (unsigned)h,
                     (unsigned)i, (unsigned)j);
            d->a_pending_kind = A_PENDING_DAC_SENSE;
            d->a_pending_value = e;
            d->a_pending_lease_ms = j;
            d->a_status_safe = false;
            d->a_status_fresh = false;
            return true;
        }
    }
#if defined(PICO_V64_CONNECTED_A)
    if (!strcmp(op, "a_dac_pulse_unwired") && o->n == 10u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_pa10_high && num(o, "baseline_mv", 200u, 3000u, &a) &&
        num(o, "delta_mv", 0u, 3000u, &c) && num(o, "delay_ms", 0u, 4000u, &e) &&
        num(o, "width_ms", 1u, 4000u, &f) && num(o, "interval_ms", 0u, 4000u, &g) &&
        num(o, "count", 1u, 64u, &h) && num(o, "lease_ms", 100u, 4000u, &i) &&
        num(o, "ack_reduced_protection", 1u, 1u, &j))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            snprintf(command, capacity, "FI_DAC_PULSE_UNWIRED %u %s%u %u %u %u %u %u 1\n",
                     (unsigned)a, !strcmp(direction, "down") && c != 0u ? "-" : "", (unsigned)c,
                     (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i);
            d->a_pending_kind = A_PENDING_DAC_PULSE;
            d->a_pending_value = h;
            d->a_pending_lease_ms = i;
            d->a_status_safe = false;
            d->a_status_fresh = false;
            return true;
        }
    }
#endif
#if defined(PICO_V65_CONNECTED_A)
    if (!strcmp(op, "a_campaign_status") && o->n == 1u)
    {
        strcpy(command, "FI_CAMP?\n");
        d->a_pending_kind = A_PENDING_CAMP_STATUS;
        return true;
    }
    if (!strcmp(op, "a_campaign_log") && o->n == 2u && num(o, "index", 0u, 127u, &a))
    {
        snprintf(command, capacity, "FI_LOG? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_LOG;
        d->a_pending_value = a;
        return true;
    }
    if (!strcmp(op, "a_campaign_cancel") && o->n == 1u)
    {
        strcpy(command, "FI_CAMP_CANCEL\n");
        d->a_pending_kind = A_PENDING_CAMP_CANCEL;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        return true;
    }
    if (!strcmp(op, "a_campaign_clear") && o->n == 1u && !d->running && d->a_status_safe &&
        d->a_status_fresh)
    {
        strcpy(command, "FI_LOG_CLEAR\n");
        d->a_pending_kind = A_PENDING_CAMP_CLEAR;
        return true;
    }
    if (!strcmp(op, "a_campaign_plan") && o->n == 9u && !d->running && d->a_status_safe &&
        d->a_status_fresh && num(o, "baseline_mv", 200u, 3000u, &a) &&
        num(o, "delta_mv", 0u, 3000u, &c) && num(o, "delay_ms", 0u, 4000u, &e) &&
        num(o, "width_ms", 1u, 4000u, &f) && num(o, "interval_ms", 0u, 4000u, &g) &&
        num(o, "count", 1u, 64u, &h) && num(o, "lease_ms", 100u, 4000u, &i))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            snprintf(command, capacity, "FI_CAMP_PLAN %u %s%u %u %u %u %u %u\n", (unsigned)a,
                     !strcmp(direction, "down") && c != 0u ? "-" : "", (unsigned)c, (unsigned)e,
                     (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i);
            d->a_pending_kind = A_PENDING_CAMP_CONFIG;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            connected_a_pattern_reset(d);
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
            connected_a_shape_reset(d);
#endif
            d->a_campaign_plan_seen = true;
            d->a_campaign_us_plan = false;
            d->a_campaign_us_plan_verified = false;
            connected_a_us_axes_reset(d);
#endif
            return true;
        }
    }
#if defined(PICO_V67_CONNECTED_A)
    if (!strcmp(op, "a_campaign_pwm_plan") && o->n == 9u && !d->running && d->a_status_safe &&
        d->a_status_fresh && num(o, "baseline_code", 1u, 4094u, &a) &&
        num(o, "delta_code", 0u, 4093u, &c) && num(o, "delay_ms", 0u, 4000u, &e) &&
        num(o, "width_ms", 1u, 4000u, &f) && num(o, "interval_ms", 0u, 4000u, &g) &&
        num(o, "count", 1u, 64u, &h) && num(o, "lease_ms", 100u, 4000u, &i))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            snprintf(command, capacity, "FI_CAMP_PWM_PLAN %u %s%u %u %u %u %u %u\n", (unsigned)a,
                     !strcmp(direction, "down") && c != 0u ? "-" : "", (unsigned)c, (unsigned)e,
                     (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i);
            d->a_pending_kind = A_PENDING_CAMP_CONFIG;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            connected_a_pattern_reset(d);
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
            connected_a_shape_reset(d);
#endif
            d->a_campaign_plan_seen = true;
            d->a_campaign_us_plan = false;
            d->a_campaign_us_plan_verified = false;
            connected_a_us_axes_reset(d);
#endif
            return true;
        }
    }
#endif
#if defined(PICO_V68_CONNECTED_A)
    if (!strcmp(op, "a_campaign_point") && o->n == 4u && !d->running && d->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_fresh && num(o, "at_ms", 1u, 3999u, &a) && num(o, "delta", 0u, 4093u, &c))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            snprintf(command, capacity, "FI_CAMP_POINT %u %s%u\n", (unsigned)a,
                     !strcmp(direction, "down") && c != 0u ? "-" : "", (unsigned)c);
            d->a_pending_kind = A_PENDING_CAMP_CONFIG;
            return true;
        }
    }
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    if (!strcmp(op, "a_campaign_shape_plan") && o->n == 8u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh &&
        num(o, "kind", 1u, 4u, &a) && num(o, "baseline_code", 1u, 4094u, &c) &&
        dev_i32_num(o, "delta_code", -4095, 4095, &us_delta) &&
        num(o, "delay_us", 0u, 58000u, &e) &&
        dev_i32_num(o, "offset_us", -58000, 58000, &us_offset) &&
        num(o, "width_us", 40u, 10000u, &f) && num(o, "lease_ms", 100u, 1000u, &g))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_PLAN %u %u %d %u %d %u %u\n", (unsigned)a,
                 (unsigned)c, (int)us_delta, (unsigned)e, (int)us_offset, (unsigned)f, (unsigned)g);
        connected_a_shape_reset(d);
        connected_a_shape_invalidate(d);
        d->a_shape_staged = true;
        d->a_shape_kind = a;
        d->a_shape_baseline_code = c;
        d->a_shape_delta_code = us_delta;
        d->a_shape_delay_us = e;
        d->a_shape_offset_us = us_offset;
        d->a_shape_width_us = f;
        d->a_shape_lease_ms = g;
        d->a_shape_pulse_count = 1u;
        d->a_shape_burst_count = 1u;
        d->a_shape_steps = (a == 2u || a == 3u) ? 2u : 0u;
        d->a_shape_max_lateness_us = 10u;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_PLAN;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_timing") && o->n == 6u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_staged &&
        num(o, "pulse_count", 1u, 16u, &a) && num(o, "gap_us", 0u, 10000u, &c) &&
        num(o, "burst_count", 1u, 8u, &e) && num(o, "interval_us", 0u, 10000u, &f) &&
        num(o, "steps", 0u, 8u, &g))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_TIMING %u %u %u %u %u\n", (unsigned)a,
                 (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g);
        connected_a_shape_invalidate(d);
        d->a_shape_pulse_count = a;
        d->a_shape_gap_us = c;
        d->a_shape_burst_count = e;
        d->a_shape_interval_us = f;
        d->a_shape_steps = g;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_TIMING;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_anchor") && o->n == 4u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_staged &&
        d->a_shape_kind == 4u && num(o, "index", 0u, 7u, &a) && num(o, "at_us", 0u, 9999u, &c) &&
        dev_i32_num(o, "delta_code", -4095, 4095, &us_delta) && a <= d->a_shape_anchor_count &&
        c < d->a_shape_width_us && (a != 0u || c == 0u) &&
        (a == 0u ||
         (c > d->a_shape_anchor_at_us[a - 1u] && c - d->a_shape_anchor_at_us[a - 1u] >= 20u)))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_ANCHOR %u %u %d\n", (unsigned)a, (unsigned)c,
                 (int)us_delta);
        connected_a_shape_invalidate(d);
        d->a_shape_anchor_at_us[a] = c;
        d->a_shape_anchor_delta_code[a] = us_delta;
        d->a_shape_anchor_config_mask |= (uint8_t)(1u << a);
        if (a == d->a_shape_anchor_count)
            d->a_shape_anchor_count++;
        d->a_pending_value = a;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_ANCHOR;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_dormant_anchor") && o->n == 4u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_staged &&
        num(o, "index", 0u, 7u, &a) && a >= d->a_shape_anchor_count &&
        num(o, "at_us", 0u, 9999u, &c) && c < d->a_shape_width_us &&
        dev_i32_num(o, "delta_code", -4095, 4095, &us_delta))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_DORMANT_ANCHOR %u %u %d\n", (unsigned)a,
                 (unsigned)c, (int)us_delta);
        connected_a_shape_invalidate(d);
        d->a_shape_anchor_at_us[a] = c;
        d->a_shape_anchor_delta_code[a] = us_delta;
        d->a_shape_anchor_config_mask |= (uint8_t)(1u << a);
        d->a_pending_value = a;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_lateness") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_staged &&
        num(o, "max_lateness_us", 0u, 10u, &a))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_LATENESS_US %u\n", (unsigned)a);
        connected_a_shape_invalidate(d);
        d->a_shape_max_lateness_us = a;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_LATENESS;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_compile") && o->n == 1u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_staged)
    {
        uint32_t events = connected_a_shape_events(d);
        if (events == 0u)
            return false;
        strcpy(command, "FI_CAMP_SHAPE_COMPILE\n");
        connected_a_shape_invalidate(d);
        d->a_shape_compiled = true;
        d->a_shape_events = events;
        d->a_campaign_plan_seen = true;
        d->a_campaign_us_plan = true;
        d->a_campaign_us_baseline_code = d->a_shape_baseline_code;
        d->a_campaign_us_offset_us = d->a_shape_offset_us;
        d->a_campaign_us_lease_ms = d->a_shape_lease_ms;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_COMPILE;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_readback") && o->n == 1u && !d->running &&
        !d->a_campaign_active && d->a_shape_compiled && d->a_campaign_plan_seen)
    {
        strcpy(command, "FI_CAMP_SHAPE?\n");
        d->a_shape_plan_verified = false;
        d->a_campaign_us_plan_verified = false;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_READBACK;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_anchor_readback") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_shape_compiled && d->a_campaign_plan_seen &&
        d->a_shape_kind == 4u && d->a_shape_anchor_count > 0u &&
        num(o, "index", 0u, d->a_shape_anchor_count - 1u, &a))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_ANCHOR? %u\n", (unsigned)a);
        d->a_shape_anchor_readback_mask &= (uint8_t)~(1u << a);
        d->a_pending_value = a;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_ANCHOR_READBACK;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_dormant_anchor_readback") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_shape_staged && num(o, "index", 0u, 7u, &a) &&
        a >= d->a_shape_anchor_count && (d->a_shape_anchor_config_mask & (1u << a)) != 0u)
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_DORMANT_ANCHOR? %u\n", (unsigned)a);
        d->a_shape_anchor_readback_mask &= (uint8_t)~(1u << a);
        d->a_pending_value = a;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR_READBACK;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_axis") && o->n == 6u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_compiled &&
        d->a_shape_plan_verified && connected_a_shape_readback_complete(d) &&
        d->a_campaign_us_axis_count == 0u && d->a_shape_sweep_axis_count < 8u &&
        num(o, "anchor_index", 0u, 7u, &a) && num(o, "choices", 1u, 32u, &c))
    {
        const char *name = str(o, "field");
        uint32_t field_id;
        uint32_t index;
        uint32_t configured_anchor_prefix = 0u;
        uint32_t total;
        int32_t first;
        int32_t step;
        int64_t last;

        if (name == NULL)
            return false;
        for (field_id = 1u; field_id <= 16u; ++field_id)
        {
            if (strcmp(name, connected_a_shape_sweep_names[field_id - 1u]) == 0)
                break;
        }
        if (field_id > 16u ||
            !dev_i32_num(o, "first", connected_a_shape_sweep_minima[field_id - 1u],
                         connected_a_shape_sweep_maxima[field_id - 1u], &first) ||
            !dev_i32_num(o, "step",
                         connected_a_shape_sweep_minima[field_id - 1u] -
                             connected_a_shape_sweep_maxima[field_id - 1u],
                         connected_a_shape_sweep_maxima[field_id - 1u] -
                             connected_a_shape_sweep_minima[field_id - 1u],
                         &step))
            return false;
        if ((field_id != 15u && field_id != 16u && a != 0u) || (c == 1u && step != 0) ||
            (c > 1u && step == 0))
            return false;
        last = (int64_t)first + (int64_t)step * (int64_t)(c - 1u);
        if (last < connected_a_shape_sweep_minima[field_id - 1u] ||
            last > connected_a_shape_sweep_maxima[field_id - 1u])
            return false;
        while (configured_anchor_prefix < 8u &&
               (d->a_shape_anchor_config_mask & (1u << configured_anchor_prefix)) != 0u)
            configured_anchor_prefix++;
        total = c;
        for (index = 0u; index < d->a_shape_sweep_axis_count; ++index)
        {
            if ((uint32_t)d->a_shape_sweep_axis_field[index] == field_id &&
                (uint32_t)d->a_shape_sweep_axis_anchor[index] == a)
                return false;
            if (total > 64u / d->a_shape_sweep_axis_choices[index])
                return false;
            total *= d->a_shape_sweep_axis_choices[index];
        }
        if (field_id == 14u)
        {
            if ((uint32_t)(last > first ? last : first) > configured_anchor_prefix)
                return false;
        }
        if ((field_id == 15u || field_id == 16u) &&
            (a >= configured_anchor_prefix || (d->a_shape_anchor_config_mask & (1u << a)) == 0u))
            return false;
        snprintf(command, capacity, "FI_CAMP_SHAPE_AXIS %u %u %d %d %u\n", (unsigned)field_id,
                 (unsigned)a, (int)first, (int)step, (unsigned)c);
        index = d->a_shape_sweep_axis_count;
        d->a_shape_sweep_axis_field[index] = (uint8_t)field_id;
        d->a_shape_sweep_axis_anchor[index] = (uint8_t)a;
        d->a_shape_sweep_axis_first[index] = first;
        d->a_shape_sweep_axis_step[index] = step;
        d->a_shape_sweep_axis_choices[index] = (uint8_t)c;
        d->a_shape_sweep_axis_count++;
        d->a_shape_sweep_grid_verified = false;
        d->a_campaign_ram_committed = false;
        d->a_pending_value = index;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_AXIS;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_axis_readback") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_shape_compiled && d->a_shape_sweep_axis_count > 0u &&
        num(o, "index", 0u, d->a_shape_sweep_axis_count - 1u, &a))
    {
        snprintf(command, capacity, "FI_CAMP_SHAPE_AXIS? %u\n", (unsigned)a);
        d->a_shape_sweep_axis_readback_mask &= (uint8_t)~(1u << a);
        d->a_pending_value = a;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_AXIS_READBACK;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_axis_clear") && o->n == 1u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_shape_compiled)
    {
        strcpy(command, "FI_CAMP_SHAPE_AXIS_CLEAR\n");
        connected_a_shape_sweep_reset(d);
        d->a_campaign_ram_committed = false;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_AXIS_CLEAR;
        return true;
    }
    if (!strcmp(op, "a_campaign_shape_grid_readback") && o->n == 1u && !d->running &&
        !d->a_campaign_active && d->a_campaign_ram_committed &&
        connected_a_shape_sweep_axes_verified(d))
    {
        strcpy(command, "FI_CAMP_SHAPE_GRID?\n");
        d->a_shape_sweep_grid_verified = false;
        d->a_pending_kind = A_PENDING_CAMP_SHAPE_GRID_READBACK;
        return true;
    }
#endif
    if (!strcmp(op, "a_campaign_pwm_plan_us") && o->n == 8u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh &&
        num(o, "baseline_code", 1u, 4094u, &us_baseline) &&
        dev_i32_num(o, "delta_code", -4093, 4093, &us_delta) &&
        num(o, "delay_us", 0u, 58000u, &us_delay) && num(o, "width_us", 20u, 10000u, &us_width) &&
        num(o, "gap_us", 0u, 10000u, &us_gap) && num(o, "count", 1u, 64u, &us_count) &&
        num(o, "lease_ms", 100u, 1000u, &us_lease) && (int32_t)us_baseline + us_delta >= 1 &&
        (int32_t)us_baseline + us_delta <= 4094 && (us_count == 1u || us_gap >= 20u))
    {
        snprintf(command, capacity, "FI_CAMP_PWM_PLAN_US %u %d %u %u %u %u %u\n",
                 (unsigned)us_baseline, (int)us_delta, (unsigned)us_delay, (unsigned)us_width,
                 (unsigned)us_gap, (unsigned)us_count, (unsigned)us_lease);
        d->a_pending_kind = A_PENDING_CAMP_PWM_PLAN_US;
        connected_a_pattern_reset(d);
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        connected_a_shape_reset(d);
#endif
        d->a_campaign_plan_seen = true;
        d->a_campaign_us_plan = true;
        d->a_campaign_us_plan_verified = false;
        d->a_campaign_us_baseline_code = us_baseline;
        d->a_campaign_us_delta_code = us_delta;
        d->a_campaign_us_delay_us = us_delay;
        d->a_campaign_us_offset_us = 0;
        d->a_campaign_us_width_us = us_width;
        d->a_campaign_us_gap_us = us_gap;
        d->a_campaign_us_count = us_count;
        d->a_campaign_us_lease_ms = us_lease;
        d->a_campaign_ram_mode = false;
        d->a_campaign_ram_committed = false;
        connected_a_us_axes_reset(d);
        return true;
    }
    if (!strcmp(op, "a_campaign_offset_us") && o->n == 2u && !d->running && !d->a_campaign_active &&
        d->a_status_safe && d->a_status_fresh && d->a_campaign_plan_seen && d->a_campaign_us_plan &&
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        !d->a_shape_compiled &&
#endif
        dev_i32_num(o, "offset_us", -58000, 58000, &us_offset))
    {
        snprintf(command, capacity, "FI_CAMP_OFFSET_US %d\n", (int)us_offset);
        d->a_pending_kind = A_PENDING_CAMP_OFFSET_US;
        d->a_campaign_us_offset_us = us_offset;
        d->a_campaign_us_plan_verified = false;
        d->a_campaign_ram_committed = false;
        return true;
    }
    if (!strcmp(op, "a_campaign_us_plan_readback") && o->n == 1u && !d->running &&
        !d->a_campaign_active && d->a_campaign_plan_seen && d->a_campaign_us_plan
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        && !d->a_shape_compiled
#endif
    )
    {
        strcpy(command, "FI_CAMP_US_PLAN?\n");
        d->a_pending_kind = A_PENDING_CAMP_US_PLAN_READBACK;
        d->a_campaign_us_plan_verified = false;
        return true;
    }
    if (!strcmp(op, "a_campaign_axis") && o->n == 7u && !d->running && !d->a_campaign_active &&
        d->a_status_safe && d->a_status_fresh && d->a_campaign_plan_seen && d->a_campaign_us_plan &&
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        d->a_shape_sweep_axis_count == 0u &&
#endif
        d->a_campaign_us_axis_count < BRIDGE_A_US_AXIS_MAX && num(o, "first", 0u, 58000u, &a) &&
        num(o, "step", 0u, 116000u, &c) && num(o, "choices", 1u, 32u, &e))
    {
        const char *field = str(o, "field");
        const char *first_direction = str(o, "first_direction");
        const char *step_direction = str(o, "step_direction");
        int32_t minimum, maximum, first, step;
        int64_t last;
        uint32_t total = e;
        unsigned field_index;
        unsigned prior;

        if (field == NULL || first_direction == NULL || step_direction == NULL ||
            (strcmp(first_direction, "up") != 0 && strcmp(first_direction, "down") != 0) ||
            (strcmp(step_direction, "up") != 0 && strcmp(step_direction, "down") != 0) ||
            (a == 0u && strcmp(first_direction, "down") == 0) ||
            (c == 0u && strcmp(step_direction, "down") == 0))
            return false;
        for (field_index = 0u;
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
             field_index < (d->a_shape_compiled ? 7u : BRIDGE_A_US_AXIS_MAX);
#else
             field_index < BRIDGE_A_US_AXIS_MAX;
#endif
             ++field_index)
        {
            if (strcmp(field,
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
                       d->a_shape_compiled ? connected_a_shape_axis_name(field_index) :
#endif
                                           connected_a_us_axis_names[field_index]) == 0)
                break;
        }
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        if (field_index == (d->a_shape_compiled ? 7u : BRIDGE_A_US_AXIS_MAX) ||
            (d->a_shape_compiled && field_index == 1u &&
             (d->a_shape_kind != 1u || d->a_shape_pulse_count != 1u)))
            return false;
        if (d->a_shape_compiled)
            connected_a_shape_axis_bounds(field_index, &minimum, &maximum);
        else
#endif
            if (field_index == BRIDGE_A_US_AXIS_MAX)
            return false;
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        if (!d->a_shape_compiled)
#endif
            connected_a_us_axis_bounds(field_index, &minimum, &maximum);
        first = strcmp(first_direction, "down") == 0 ? -(int32_t)a : (int32_t)a;
        step = strcmp(step_direction, "down") == 0 ? -(int32_t)c : (int32_t)c;
        last = (int64_t)first + (int64_t)step * (int64_t)(e - 1u);
        if (first < minimum || first > maximum || step < minimum - maximum ||
            step > maximum - minimum || (e > 1u && step == 0) || last < minimum || last > maximum)
            return false;
        for (prior = 0u; prior < d->a_campaign_us_axis_count; ++prior)
        {
            if (d->a_campaign_us_axis_field[prior] == field_index ||
                total > 500u / d->a_campaign_us_axis_choices[prior])
                return false;
            total *= d->a_campaign_us_axis_choices[prior];
        }
        snprintf(command, capacity, "FI_CAMP_AXIS %s %d %d %u\n", field, (int)first, (int)step,
                 (unsigned)e);
        d->a_pending_kind = A_PENDING_CAMP_US_AXIS_CONFIG;
        d->a_campaign_us_axis_field[d->a_campaign_us_axis_count] = (uint8_t)field_index;
        d->a_campaign_us_axis_first[d->a_campaign_us_axis_count] = first;
        d->a_campaign_us_axis_step[d->a_campaign_us_axis_count] = step;
        d->a_campaign_us_axis_choices[d->a_campaign_us_axis_count] = e;
        ++d->a_campaign_us_axis_count;
        return true;
    }
    if (!strcmp(op, "a_campaign_us_axis_readback") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_campaign_plan_seen && d->a_campaign_us_plan &&
        d->a_campaign_us_axis_count > 0u &&
        num(o, "index", 0u, d->a_campaign_us_axis_count - 1u, &a))
    {
        snprintf(command, capacity, "FI_CAMP_US_AXIS? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_US_AXIS_READBACK;
        d->a_pending_value = a;
        d->a_campaign_us_axis_readback_mask &= (uint8_t)~(1u << a);
        return true;
    }
    if (!strcmp(op, "a_campaign_offset") && o->n == 2u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_campaign_plan_seen && !d->a_campaign_us_plan &&
        num(o, "offset_ms", 0u, 2147u, &a))
    {
        snprintf(command, capacity, "FI_CAMP_OFFSET %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_OFFSET;
        d->a_pending_value = a;
        return true;
    }
#endif
    if (!strcmp(op, "a_campaign_axis") && o->n == 7u && !d->running && d->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_fresh && num(o, "first", 0u, 4000u, &a) && num(o, "step", 0u, 4000u, &c) &&
        num(o, "choices", 1u, 32u, &e))
    {
        const char *field = str(o, "field");
        const char *first_dir = str(o, "first_direction");
        const char *step_dir = str(o, "step_direction");
        if (field && first_dir && step_dir &&
            (!strcmp(field, "baseline_mv") || !strcmp(field, "delta_mv") ||
#if defined(PICO_V67_CONNECTED_A)
             !strcmp(field, "baseline_code") || !strcmp(field, "delta_code") ||
#endif
             !strcmp(field, "delay_ms") || !strcmp(field, "width_ms") ||
             !strcmp(field, "interval_ms") || !strcmp(field, "count")
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
             || !strcmp(field, "lease_ms") || !strcmp(field, "offset_ms")
#endif
                 ) &&
            (!strcmp(first_dir, "up") || !strcmp(first_dir, "down")) &&
            (!strcmp(step_dir, "up") || !strcmp(step_dir, "down")) &&
            (strcmp(field, "offset_ms") != 0 ||
             (!strcmp(first_dir, "up") && a <= 2147u && c <= 2147u &&
              (!strcmp(step_dir, "up") ? a + c * (e - 1u) <= 2147u : c * (e - 1u) <= a))))
        {
            snprintf(command, capacity, "FI_CAMP_AXIS %s %s%u %s%u %u\n", field,
                     !strcmp(first_dir, "down") && a != 0u ? "-" : "", (unsigned)a,
                     !strcmp(step_dir, "down") && c != 0u ? "-" : "", (unsigned)c, (unsigned)e);
            d->a_pending_kind = A_PENDING_CAMP_CONFIG;
            return true;
        }
    }
#if defined(PICO_V69_CONNECTED_A)
    if (!strcmp(op, "a_campaign_axis_point") && o->n == 8u && !d->running && d->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_fresh && num(o, "index", 0u, 31u, &a) && num(o, "first", 0u, 4093u, &c) &&
        num(o, "step", 0u, 4093u, &e) && num(o, "choices", 1u, 32u, &f))
    {
        const char *field = str(o, "field");
        const char *first_dir = str(o, "first_direction");
        const char *step_dir = str(o, "step_direction");
        if (field && first_dir && step_dir &&
            (!strcmp(field, "delta_code") || !strcmp(field, "delta_mv") ||
             !strcmp(field, "at_ms")) &&
            (!strcmp(first_dir, "up") || !strcmp(first_dir, "down")) &&
            (!strcmp(step_dir, "up") || !strcmp(step_dir, "down")) &&
            ((strcmp(field, "at_ms") != 0) ||
             (a > 0u && c > 0u && c <= 3999u && e <= 3999u && !strcmp(first_dir, "up"))))
        {
            snprintf(command, capacity, "FI_CAMP_AXIS_POINT %u %s %s%u %s%u %u\n", (unsigned)a,
                     field, !strcmp(first_dir, "down") && c != 0u ? "-" : "", (unsigned)c,
                     !strcmp(step_dir, "down") && e != 0u ? "-" : "", (unsigned)e, (unsigned)f);
            d->a_pending_kind = A_PENDING_CAMP_CONFIG;
            return true;
        }
    }
#endif
#if defined(PICO_V71_CONNECTED_A)
    if (!strcmp(op, "a_campaign_trigger_sense") && o->n == 4u && !d->running && d->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_fresh && num(o, "minimum_mv", 0u, 7200u, &a) &&
        num(o, "maximum_mv", a, 7200u, &c) && num(o, "timeout_ms", 1u, 5000u, &e))
    {
        snprintf(command, capacity, "FI_CAMP_TRIG_SENSE %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        d->a_pending_kind = A_PENDING_CAMP_CONFIG;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        connected_a_pattern_reset(d);
#endif
        return true;
    }
#endif
#if defined(PICO_V73_CONNECTED_A)
    if (!strcmp(op, "a_campaign_trigger_pwm_high") && o->n == 4u && !d->running &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_safe && d->a_status_fresh && num(o, "minimum_ticks", 1u, 2046u, &a) &&
        num(o, "maximum_ticks", a, 2046u, &c) && num(o, "timeout_ms", 1u, 5000u, &e))
    {
        snprintf(command, capacity, "FI_CAMP_TRIG_PWM_HIGH %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        d->a_pending_kind = A_PENDING_CAMP_CONFIG;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        connected_a_pattern_reset(d);
#endif
        return true;
    }
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (!strcmp(op, "a_campaign_trigger_pwm_pattern") && o->n == 3u && !d->running &&
        !d->a_campaign_us_plan && d->a_status_safe && d->a_status_fresh &&
        num(o, "steps", 1u, BRIDGE_A_PWM_PATTERN_MAX_STEPS, &a) &&
        num(o, "timeout_ms", 1u, 5000u, &c))
    {
        snprintf(command, capacity, "FI_CAMP_TRIG_PWM_PATTERN %u %u\n", (unsigned)a, (unsigned)c);
        d->a_pending_kind = A_PENDING_CAMP_PATTERN;
        d->a_pending_value = a;
        connected_a_pattern_reset(d);
        return true;
    }
    if (!strcmp(op, "a_campaign_trigger_pwm_step") && o->n == 4u && !d->running &&
        !d->a_campaign_us_plan && d->a_status_safe && d->a_status_fresh &&
        d->a_pwm_pattern_count > 0u && num(o, "index", 0u, d->a_pwm_pattern_count - 1u, &a) &&
        num(o, "minimum_ticks", 1u, 2046u, &c) && num(o, "maximum_ticks", c, 2046u, &e) &&
        (!(d->a_pwm_pattern_period_mask & (1u << a)) || c < d->a_pwm_pattern_period_max[a]))
    {
        snprintf(command, capacity, "FI_CAMP_TRIG_PWM_STEP %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        d->a_pending_kind = A_PENDING_CAMP_PATTERN_HIGH;
        d->a_pending_value = a;
        d->a_pwm_pending_min = c;
        d->a_pwm_pending_max = e;
        return true;
    }
    if (!strcmp(op, "a_campaign_trigger_pwm_period_step") && o->n == 4u && !d->running &&
        !d->a_campaign_us_plan && d->a_status_safe && d->a_status_fresh &&
        d->a_pwm_pattern_count > 0u && num(o, "index", 0u, d->a_pwm_pattern_count - 1u, &a) &&
        (d->a_pwm_pattern_high_mask & (1u << a)) && num(o, "minimum_period_ticks", 8u, 2046u, &c) &&
        num(o, "maximum_period_ticks", c, 2046u, &e) && d->a_pwm_pattern_high_min[a] < e)
    {
        snprintf(command, capacity, "FI_CAMP_TRIG_PWM_PERIOD_STEP %u %u %u\n", (unsigned)a,
                 (unsigned)c, (unsigned)e);
        d->a_pending_kind = A_PENDING_CAMP_PERIOD_STEP;
        d->a_pending_value = a;
        d->a_pwm_pending_min = c;
        d->a_pwm_pending_max = e;
        return true;
    }
    if (!strcmp(op, "a_campaign_trigger_pwm_step_readback") && o->n == 2u && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_pwm_pattern_count > 0u &&
        num(o, "index", 0u, d->a_pwm_pattern_count - 1u, &a) &&
        (d->a_pwm_pattern_high_mask & (1u << a)))
    {
        snprintf(command, capacity, "FI_CAMP_TRIG_PWM_STEP? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_PATTERN_READBACK;
        d->a_pending_value = a;
        return true;
    }
    if (!strcmp(op, "a_campaign_rule_begin") && o->n == 4u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_campaign_plan_seen && num(o, "nodes", 1u, 32u, &a) &&
        num(o, "stages", 1u, 8u, &c) && num(o, "timeout_ms", 1u, 5000u, &e))
    {
        snprintf(command, capacity, "FI_CAMP_RULE_BEGIN %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        connected_a_pattern_reset(d);
        d->a_rule_pending[0] = a;
        d->a_rule_pending[1] = c;
        d->a_rule_pending[2] = e;
        d->a_pending_kind = A_PENDING_CAMP_RULE_BEGIN;
        return true;
    }
    if (!strcmp(op, "a_campaign_rule_node") && o->n == 8u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_rule_node_count > 0u &&
        num(o, "index", 0u, d->a_rule_node_count - 1u, &a) && num(o, "kind", 1u, 17u, &c) &&
        num(o, "lo", 0u, 2147483647u, &e) && num(o, "hi", 0u, 2147483647u, &f) &&
        num(o, "aux_lo", 0u, 2147483647u, &g) && num(o, "aux_hi", 0u, 2147483647u, &h) &&
        num(o, "age_ms", 0u, 5000u, &i) &&
        (c != 3u || (e != 0u && e <= 7u && (f & ~e) == 0u && g == 0u && h == 0u && i == 0u)) &&
        (c != 16u || (e <= f && f <= 10000u && g == 0u && h == 0u)) &&
        (c != 17u ||
         (e <= f && f <= 10000u && g >= 2u && g <= 5000u && h >= 1u && h <= 5000u && i == 0u)))
    {
        snprintf(command, capacity, "FI_CAMP_RULE_NODE %u %u %u %u %u %u %u\n", (unsigned)a,
                 (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i);
        d->a_pending_kind = A_PENDING_CAMP_RULE_NODE;
        d->a_pending_value = a;
        d->a_rule_pending[0] = c;
        d->a_rule_pending[1] = e;
        d->a_rule_pending[2] = f;
        d->a_rule_pending[3] = g;
        d->a_rule_pending[4] = h;
        d->a_rule_pending[5] = i;
        return true;
    }
    if (!strcmp(op, "a_campaign_rule_stage") && o->n == 6u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_rule_stage_count > 0u &&
        num(o, "index", 0u, d->a_rule_stage_count - 1u, &a) && num(o, "first", 0u, 31u, &c) &&
        num(o, "count", 1u, 32u, &e) && num(o, "min_ms", 0u, 5000u, &f) &&
        num(o, "max_ms", f, 5000u, &g))
    {
        snprintf(command, capacity, "FI_CAMP_RULE_STAGE %u %u %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e, (unsigned)f, (unsigned)g);
        d->a_pending_kind = A_PENDING_CAMP_RULE_STAGE;
        d->a_pending_value = a;
        d->a_rule_pending[0] = c;
        d->a_rule_pending[1] = e;
        d->a_rule_pending[2] = f;
        d->a_rule_pending[3] = g;
        return true;
    }
    if (!strcmp(op, "a_campaign_rule_node_readback") && o->n == 2u && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_rule_node_count > 0u &&
        num(o, "index", 0u, d->a_rule_node_count - 1u, &a) &&
        (d->a_rule_node_mask & (1u << a)) != 0u)
    {
        snprintf(command, capacity, "FI_CAMP_RULE_NODE? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_RULE_NODE_READBACK;
        d->a_pending_value = a;
        return true;
    }
    if (!strcmp(op, "a_campaign_rule_stage_readback") && o->n == 2u && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_rule_stage_count > 0u &&
        num(o, "index", 0u, d->a_rule_stage_count - 1u, &a) &&
        (d->a_rule_stage_mask & (1u << a)) != 0u)
    {
        snprintf(command, capacity, "FI_CAMP_RULE_STAGE? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_RULE_STAGE_READBACK;
        d->a_pending_value = a;
        return true;
    }
    if (!strcmp(op, "a_campaign_rule_readback") && o->n == 1u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_rule_node_count > 0u &&
        connected_a_rule_elements_readback_complete(d))
    {
        strcpy(command, "FI_CAMP_RULE?\n");
        d->a_pending_kind = A_PENDING_CAMP_RULE_SUMMARY_READBACK;
        return true;
    }
#endif
    if (!strcmp(op, "a_campaign_predicate") && o->n == 5u && !d->running && d->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_fresh && num(o, "minimum_mv", 0u, 7200u, &a) &&
        num(o, "maximum_mv", a, 7200u, &c) && num(o, "cooldown_ms", 0u, 10000u, &e) &&
        num(o, "timeout_ms", 1u, 5000u, &f))
    {
        snprintf(command, capacity, "FI_CAMP_PRED %u %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e, (unsigned)f);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        d->a_pending_kind = A_PENDING_CAMP_PRED_LEGACY;
#else
        d->a_pending_kind = A_PENDING_CAMP_CONFIG;
#endif
        return true;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (!strcmp(op, "a_campaign_predicate_mode") && o->n == 6u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_campaign_plan_seen && !d->a_campaign_us_plan &&
        !d->a_response_active && num(o, "mode", 1u, 4u, &a) &&
        num(o, "minimum_mv", 0u, 7200u, &c) && num(o, "maximum_mv", c, 7200u, &e) &&
        num(o, "cooldown_ms", 0u, 10000u, &f) && num(o, "timeout_ms", 1u, 5000u, &g))
    {
        snprintf(command, capacity, "FI_CAMP_PRED_MODE %u %u %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e, (unsigned)f, (unsigned)g);
        d->a_predicate_mode_pending[0] = a;
        d->a_predicate_mode_pending[1] = c;
        d->a_predicate_mode_pending[2] = e;
        d->a_predicate_mode_pending[3] = f;
        d->a_predicate_mode_pending[4] = g;
        d->a_pending_kind = A_PENDING_CAMP_PRED_MODE;
        d->a_predicate_mode_verified = false;
        return true;
    }
    if (!strcmp(op, "a_campaign_predicate_mode_readback") && o->n == 1u && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_predicate_mode_active)
    {
        strcpy(command, "FI_CAMP_PRED?\n");
        d->a_pending_kind = A_PENDING_CAMP_PRED_READBACK;
        return true;
    }
    if (!strcmp(op, "a_campaign_response_begin") && o->n == 7u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_campaign_plan_seen && num(o, "nodes", 1u, 32u, &a) &&
        num(o, "window_start_ms", 0u, 4999u, &c) && num(o, "window_end_ms", c, 4999u, &e) &&
        num(o, "timeout_ms", e + 1u, 5000u, &f) && num(o, "cooldown_ms", 0u, 10000u, &g) &&
        num(o, "active_watchdog_ms", f, 5000u, &h))
    {
        snprintf(command, capacity, "FI_CAMP_RESPONSE_BEGIN %u %u %u %u %u %u\n", (unsigned)a,
                 (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h);
        d->a_response_config_pending[0] = a;
        d->a_response_config_pending[1] = c;
        d->a_response_config_pending[2] = e;
        d->a_response_config_pending[3] = f;
        d->a_response_config_pending[4] = g;
        d->a_response_config_pending[5] = h;
        d->a_pending_kind = A_PENDING_CAMP_RESPONSE_BEGIN;
        return true;
    }
    if (!strcmp(op, "a_campaign_response_node") && (o->n == 7u || o->n == 9u) && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_response_active &&
        d->a_response_node_count > 0u && num(o, "index", 0u, d->a_response_node_count - 1u, &a) &&
        num(o, "kind", 1u, 8u, &c) && num(o, "lower", 0u, 7200u, &e) &&
        num(o, "upper", 0u, 7200u, &f) && num(o, "run_length", 0u, 5000u, &g) &&
        num(o, "maximum_gap_ms", 0u, 5000u, &h))
    {
        const char *lower_direction = str(o, "lower_direction");
        const char *upper_direction = str(o, "upper_direction");
        int32_t lower = (int32_t)e;
        int32_t upper = (int32_t)f;

        if (o->n == 9u)
        {
            if (c != 2u || lower_direction == NULL || upper_direction == NULL ||
                (strcmp(lower_direction, "up") != 0 && strcmp(lower_direction, "down") != 0) ||
                (strcmp(upper_direction, "up") != 0 && strcmp(upper_direction, "down") != 0))
                return false;
            if (strcmp(lower_direction, "down") == 0)
                lower = -lower;
            if (strcmp(upper_direction, "down") == 0)
                upper = -upper;
        }
        if (!connected_a_response_node_valid(c, lower, upper, g, h, d->a_response_config[3]))
            return false;
        snprintf(command, capacity, "FI_CAMP_RESPONSE_NODE %u %u %d %d %u %u\n", (unsigned)a,
                 (unsigned)c, (int)lower, (int)upper, (unsigned)g, (unsigned)h);
        d->a_pending_value = a;
        d->a_response_node_pending[0] = c;
        d->a_response_node_pending[1] = (uint32_t)lower;
        d->a_response_node_pending[2] = (uint32_t)upper;
        d->a_response_node_pending[3] = g;
        d->a_response_node_pending[4] = h;
        d->a_pending_kind = A_PENDING_CAMP_RESPONSE_NODE;
        return true;
    }
    if (!strcmp(op, "a_campaign_response_node_readback") && o->n == 2u && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_response_active &&
        d->a_response_node_count > 0u && num(o, "index", 0u, d->a_response_node_count - 1u, &a) &&
        (d->a_response_node_mask & (1u << a)) != 0u)
    {
        snprintf(command, capacity, "FI_CAMP_RESPONSE_NODE? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CAMP_RESPONSE_NODE_READBACK;
        d->a_pending_value = a;
        return true;
    }
    if (!strcmp(op, "a_campaign_response_readback") && o->n == 1u && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_response_active &&
        connected_a_response_elements_readback_complete(d))
    {
        strcpy(command, "FI_CAMP_RESPONSE?\n");
        d->a_pending_kind = A_PENDING_CAMP_RESPONSE_SUMMARY_READBACK;
        return true;
    }
#endif
    if (!strcmp(op, "a_campaign_commit") && o->n == 1u && !d->running && d->a_status_safe &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        !d->a_campaign_us_plan &&
#endif
        d->a_status_fresh)
    {
        strcpy(command, "FI_CAMP_COMMIT\n");
        d->a_pending_kind = A_PENDING_CAMP_CONFIG;
        return true;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (!strcmp(op, "a_campaign_commit_ram_unwired") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_campaign_plan_seen &&
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        connected_a_shape_readback_complete(d) &&
        (d->a_shape_sweep_axis_count == 0u ||
         (d->a_campaign_us_axis_count == 0u && connected_a_shape_sweep_axes_verified(d) &&
          d->a_shape_anchor_readback_mask == d->a_shape_anchor_config_mask)) &&
#endif
        (!d->a_campaign_us_plan || d->a_campaign_us_plan_verified) &&
        (!d->a_campaign_us_plan || connected_a_us_axes_readback_complete(d)) &&
        (!d->a_campaign_us_plan ||
         (d->a_rule_node_count > 0u && connected_a_us_response_has_sense_node(d))) &&
        num(o, "ack_reduced_protection", 1u, 1u, &a) && connected_a_pattern_readback_complete(d) &&
        connected_a_rule_readback_complete(d) &&
        (!d->a_predicate_mode_active || d->a_predicate_mode_verified) &&
        connected_a_response_readback_complete(d))
    {
        strcpy(command, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n");
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        d->a_shape_sweep_grid_verified = false;
#endif
        d->a_pending_kind = A_PENDING_CAMP_COMMIT_RAM;
        return true;
    }
    if (!strcmp(op, "a_campaign_run_ram_unwired") && o->n == 2u && !d->running &&
        !d->a_campaign_active && d->a_status_safe && d->a_status_fresh && d->a_pa10_high &&
        d->a_campaign_ram_mode && d->a_campaign_ram_committed && d->a_campaign_plan_seen &&
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        connected_a_shape_readback_complete(d) &&
        (d->a_shape_sweep_axis_count == 0u ||
         (d->a_campaign_us_axis_count == 0u && connected_a_shape_sweep_axes_verified(d) &&
          d->a_shape_anchor_readback_mask == d->a_shape_anchor_config_mask &&
          d->a_shape_sweep_grid_verified &&
          d->a_shape_sweep_total == connected_a_shape_sweep_product(d))) &&
#endif
        (!d->a_campaign_us_plan || d->a_campaign_us_plan_verified) &&
        (!d->a_campaign_us_plan || connected_a_us_axes_readback_complete(d)) &&
        (!d->a_campaign_us_plan ||
         (d->a_rule_node_count > 0u && connected_a_us_response_has_sense_node(d))) &&
        num(o, "ack_reduced_protection", 1u, 1u, &a) && connected_a_pattern_readback_complete(d) &&
        connected_a_rule_readback_complete(d) &&
        (!d->a_predicate_mode_active || d->a_predicate_mode_verified) &&
        connected_a_response_readback_complete(d))
    {
        strcpy(command, "FI_CAMP_RUN_RAM_UNWIRED 1\n");
        d->a_pending_kind = A_PENDING_CAMP_RUN_RAM;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        d->a_campaign_active = true;
        d->a_campaign_running_checked_us = 0u;
        return true;
    }
#endif
    if (!strcmp(op, "a_campaign_run_unwired") && o->n == 2u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_pa10_high && num(o, "ack_reduced_protection", 1u, 1u, &a)
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        && !d->a_campaign_ram_mode && !d->a_campaign_us_plan && d->a_campaign_plan_seen &&
        connected_a_pattern_readback_complete(d) && connected_a_rule_readback_complete(d) &&
        (!d->a_predicate_mode_active || d->a_predicate_mode_verified) &&
        connected_a_response_readback_complete(d)
#endif
    )
    {
        strcpy(command, "FI_CAMP_RUN_UNWIRED 1\n");
        d->a_pending_kind = A_PENDING_CAMP_RUN;
        d->a_status_safe = false;
        d->a_status_fresh = false;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        d->a_campaign_active = true;
#endif
        return true;
    }
#if defined(PICO_V66_CONNECTED_A)
    if (!strcmp(op, "a_flash_status") && o->n == 1u)
    {
        strcpy(command, "FI_FLASH?\n");
        d->a_pending_kind = A_PENDING_FLASH_STATUS;
        return true;
    }
    if (!strcmp(op, "a_flash_diag") && o->n == 1u)
    {
        strcpy(command, "FI_FLASH_DIAG?\n");
        d->a_pending_kind = A_PENDING_FLASH_DIAG;
        return true;
    }
    if (!strcmp(op, "a_flash_log") && o->n == 2u && num(o, "index", 0u, 2047u, &a))
    {
        snprintf(command, capacity, "FI_FLASH_LOG? %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_FLASH_LOG;
        d->a_pending_value = a;
        return true;
    }
#endif
#endif
#endif
#if defined(PICO_V62_CONNECTED_A)
#if defined(PICO_V76_CONNECTED_A)
    if (!strcmp(op, "clone_train_status") && o->n == 1u)
    {
        strcpy(command, "FI_CLONE_TRAIN?\n");
        d->a_pending_kind = A_PENDING_CLONE_TRAIN_STATUS;
        return true;
    }
    if (!strcmp(op, "clone_train_unwired") && o->n == 10u && !d->running && d->a_status_safe &&
        d->a_status_fresh && d->a_pa10_high && now >= d->a_status_checked_us &&
        now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "duration_ms", 1u, 3u, &a) && num(o, "delta_counts", 96u, 4096u, &c) &&
        num(o, "delay_ms", 0u, 4000u, &e) && num(o, "width_ms", 1u, 4000u, &f) &&
        num(o, "interval_ms", 0u, 4000u, &g) && num(o, "count", 1u, 64u, &h) &&
        num(o, "lease_ms", 100u, 30000u, &i) && num(o, "ack_reduced_protection", 1u, 1u, &j) &&
        (h == 1u || g > 0u) && e + h * f + (h - 1u) * g + 5u <= i &&
        connected_b_clone_source_ready(b, now, i + 100u))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            d->a_pending_delta_down = !strcmp(direction, "down");
            snprintf(command, capacity, "FI_CLONE_TRAIN_UNWIRED %u %s%u %u %u %u %u %u 1\n",
                     (unsigned)a, d->a_pending_delta_down ? "-" : "", (unsigned)c, (unsigned)e,
                     (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i);
            d->a_pending_kind = A_PENDING_CLONE_TRAIN;
            d->a_pending_value = c;
            d->a_pending_lease_ms = i;
            d->a_train_delay_ms = e;
            d->a_train_width_ms = f;
            d->a_train_interval_ms = g;
            d->a_train_count = h;
            d->a_status_safe = false;
            d->a_status_fresh = false;
            d->running = true;
            d->a_output_mode = 4u;
            d->a_output_unwired = true;
            return true;
        }
    }
#endif
    if (!strcmp(op, "clone_status") && o->n == 1u && !d->running)
    {
        strcpy(command, "FI_CLONE?\n");
        d->a_pending_kind = A_PENDING_CLONE_STATUS;
        return true;
    }
    if (!strcmp(op, "clone_capture") && o->n == 2u && !d->running && d->a_status_safe &&
        d->a_status_fresh && num(o, "duration_ms", 1u, 3u, &a))
    {
        snprintf(command, capacity, "FI_CLONE_CAPTURE %u\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_CLONE_CAPTURE;
        return true;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (!strcmp(op, "clone_follow_status") && o->n == 1u && d->a_follow_pending[0] != 0u &&
        (!d->running || d->a_output_mode == 3u))
    {
        strcpy(command, "FI_CLONE_FOLLOW?\n");
        d->a_pending_kind = A_PENDING_CLONE_FOLLOW_STATUS;
        return true;
    }
    j = 0u;
    if (((follow_identity && o->n == 8u) || (follow_extend && o->n == 9u)) && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_pa10_high && now >= d->a_status_checked_us &&
        now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "capture_ms", 1u, 3u, &a) && num(o, "period_min_ticks", 8u, 2046u, &c) &&
        num(o, "period_max_ticks", c, 2046u, &e) && num(o, "high_min_ticks", 3u, c - 3u, &f) &&
        num(o, "high_max_ticks", f, c - 3u, &g) && num(o, "lease_ms", 100u, 30000u, &h) &&
        num(o, "ack_reduced_protection", 1u, 1u, &i) && e + g - f + 4u <= 2046u &&
        (!follow_extend ||
         (num(o, "extend_counts", 96u, 65280u, &j) && j + 96u <= ((c - g) * 32u) / 2u)) &&
        connected_b_clone_source_ready(b, now, h + 100u))
    {
        if (follow_extend)
            snprintf(command, capacity, "FI_CLONE_FOLLOW_EXTEND_UNWIRED %u %u %u %u %u %u %u 1\n",
                     (unsigned)a, (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)j,
                     (unsigned)h);
        else
            snprintf(command, capacity, "FI_CLONE_FOLLOW_UNWIRED %u %u %u %u %u %u 1\n",
                     (unsigned)a, (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h);
        d->a_follow_pending[0] = a;
        d->a_follow_pending[1] = c;
        d->a_follow_pending[2] = e;
        d->a_follow_pending[3] = f;
        d->a_follow_pending[4] = g;
        d->a_follow_pending[5] = h;
        d->a_follow_pending[6] = j;
        d->a_pending_lease_ms = h;
        d->a_pending_kind = A_PENDING_CLONE_FOLLOW_RUN;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        d->running = true;
        d->a_output_mode = 3u;
        d->a_output_unwired = true;
        return true;
    }
#endif
    if ((clone_wired || clone_unwired) && o->n == (clone_unwired ? 6u : 5u) && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_pa10_high == clone_unwired &&
        now >= d->a_status_checked_us && now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "duration_ms", 1u, 3u, &a) &&
        num(o, "delta_counts", clone_shift ? 96u : 0u, clone_sync ? 0u : 4096u, &c) &&
        num(o, "lease_ms", 100u, 30000u, &e) && connected_b_clone_source_ready(b, now, e + 100u) &&
        (!clone_unwired || num(o, "ack_reduced_protection", 1u, 1u, &f)))
    {
        const char *direction = str(o, "direction");
        if (direction && (!strcmp(direction, "up") || !strcmp(direction, "down")))
        {
            d->a_pending_delta_down = !strcmp(direction, "down");
            snprintf(command, capacity, "FI_CLONE_%s%s %u %s%u %u%s\n",
                     clone_sync ? "SYNC" : (clone_shift ? "SHIFT" : "RUN"),
                     clone_unwired ? "_UNWIRED" : "", (unsigned)a,
                     d->a_pending_delta_down && c != 0u ? "-" : "", (unsigned)c, (unsigned)e,
                     clone_unwired ? " 1" : "");
            d->a_pending_kind = clone_sync    ? A_PENDING_CLONE_SYNC
                                : clone_shift ? A_PENDING_CLONE_SHIFT
                                              : A_PENDING_CLONE_RUN;
            d->a_pending_value = c;
            d->a_pending_lease_ms = e;
            d->a_status_safe = false;
            d->a_status_fresh = false;
            d->running = true;
            d->a_output_mode = 3u;
            d->a_output_unwired = clone_unwired;
            return true;
        }
    }
#endif
    if (!strcmp(op, "profile_status") && o->n == 1u && !d->running)
    {
        strcpy(command, "PROFILE?\n");
        d->a_pending_kind = A_PENDING_PROFILE;
        return true;
    }
    if (!strcmp(op, "program_status") && o->n == 1u && d->a_output_mode != 2u)
    {
        strcpy(command, "PROGRAM?\n");
        d->a_pending_kind = A_PENDING_READBACK;
        return true;
    }
    if (!strcmp(op, "play_unwired") && o->n == 3u && !d->running && d->a_preset_confirmed &&
        d->a_preset_readback && d->a_status_safe && d->a_status_fresh && d->a_pa10_high &&
        now >= d->a_status_checked_us && now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        connected_b_ready(b, now) && num(o, "lease_ms", 100u, 30000u, &a) &&
        num(o, "ack_reduced_protection", 1u, 1u, &e) &&
        (d->a_preset_mode == 1u ||
         (d->a_preset_mode == 2u && d->a_program_ready && a >= d->a_program_duration_ms)))
    {
        snprintf(command, capacity, "PLAY_UNWIRED %u 1\n", (unsigned)a);
        d->a_pending_kind = A_PENDING_PRESET_PLAY;
        d->a_pending_lease_ms = a;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        d->running = true;
        d->a_output_mode = d->a_preset_mode == 1u ? 2u : 1u;
        d->a_output_unwired = true;
        return true;
    }
    if ((wired_program || unwired_program) && o->n == (unwired_program ? 4u : 3u) && !d->running &&
        d->a_program_ready && d->a_program_readback && d->a_status_safe && d->a_status_fresh &&
        d->a_pa10_high == unwired_program && now >= d->a_status_checked_us &&
        now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        (!unwired_program || num(o, "ack_reduced_protection", 1u, 1u, &e)) &&
        connected_b_ready(b, now) && num(o, "lease_ms", 100u, 30000u, &a) &&
        num(o, "program_crc", 0u, UINT32_MAX, &c) && c == d->a_program_crc &&
        a >= d->a_program_duration_ms)
    {
        snprintf(command, capacity, "RUN_PROGRAM%s %u%s\n", unwired_program ? "_UNWIRED" : "",
                 (unsigned)a, unwired_program ? " 1" : "");
        d->a_pending_kind = A_PENDING_RUN;
        d->a_program_readback = false;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        d->running = true;
        d->a_output_mode = 1u;
        d->a_output_unwired = unwired_program;
        return true;
    }
    if ((wired_hrpwm || unwired_hrpwm) && o->n == (unwired_hrpwm ? 4u : 3u) && !d->running &&
        d->a_status_safe && d->a_status_fresh && d->a_pa10_high == unwired_hrpwm &&
        now >= d->a_status_checked_us && now - d->a_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        (!unwired_hrpwm || num(o, "ack_reduced_protection", 1u, 1u, &e)) &&
        d->a_period_counts >= 256u && d->a_min_counts >= 96u && connected_b_ready(b, now) &&
        num(o, "duty_code", 0u, 4095u, &a) && num(o, "lease_ms", 100u, 30000u, &c) &&
        (a * d->a_period_counts + 2047u) / 4095u >= d->a_min_counts &&
        (a * d->a_period_counts + 2047u) / 4095u <= d->a_max_counts)
    {
        snprintf(command, capacity, "RUN_HRPWM%s %u %u%s\n", unwired_hrpwm ? "_UNWIRED" : "",
                 (unsigned)a, (unsigned)c, unwired_hrpwm ? " 1" : "");
        d->a_pending_kind = A_PENDING_HRPWM;
        d->a_pending_value = a;
        d->a_pending_lease_ms = c;
        d->a_status_safe = false;
        d->a_status_fresh = false;
        d->running = true;
        d->a_output_mode = 2u;
        d->a_output_unwired = unwired_hrpwm;
        return true;
    }
    if (d->running || !d->a_status_safe)
    {
        return false;
    }
    if (!strcmp(op, "profile_clear") && o->n == 1u)
    {
        strcpy(command, "PROFILE_CLEAR\n");
        d->a_pending_kind = A_PENDING_PROFILE_CLEAR;
        d->a_status_fresh = false;
        return true;
    }
    if (!strcmp(op, "preset_hrpwm") && o->n == 2u && d->a_period_counts >= 256u &&
        d->a_min_counts >= 96u && num(o, "duty_code", 0u, 4095u, &a) &&
        (a * d->a_period_counts + 2047u) / 4095u >= d->a_min_counts &&
        (a * d->a_period_counts + 2047u) / 4095u <= d->a_max_counts)
    {
        snprintf(command, capacity, "PRESET HRPWM %u\n", (unsigned)a);
        d->a_preset_code = a;
        d->a_preset_mode = 1u;
        d->a_preset_confirmed = false;
        d->a_preset_readback = false;
        d->a_pending_kind = A_PENDING_PRESET;
        d->a_status_fresh = false;
        return true;
    }
    if (!strcmp(op, "preset_program") && o->n == 1u && d->a_program_ready && d->a_program_readback)
    {
        strcpy(command, "PRESET PROGRAM\n");
        d->a_preset_mode = 2u;
        d->a_preset_confirmed = false;
        d->a_preset_readback = false;
        d->a_pending_kind = A_PENDING_PRESET;
        d->a_status_fresh = false;
        return true;
    }
    if (!strcmp(op, "set_period") && o->n == 2u && num(o, "period_counts", 256u, 65503u, &a))
    {
        snprintf(command, capacity, "PER %u\n", (unsigned)a);
        d->a_period_counts = a;
        d->a_min_counts = 0u;
        d->a_max_counts = 0u;
        connected_a_invalidate(d);
        d->a_status_safe = true;
        d->a_pending_kind = A_PENDING_PERIOD;
        d->a_pending_value = a;
        return true;
    }
    if (!strcmp(op, "set_limits") && o->n == 3u && d->a_period_counts >= 256u &&
        num(o, "min_counts", 96u, d->a_period_counts - 96u, &a) &&
        num(o, "max_counts", a, d->a_period_counts - 96u, &c))
    {
        snprintf(command, capacity, "LIM %u %u\n", (unsigned)a, (unsigned)c);
        d->a_min_counts = a;
        d->a_max_counts = c;
        connected_a_invalidate(d);
        d->a_status_safe = true;
        d->a_pending_kind = A_PENDING_LIMITS;
        d->a_status_fresh = false;
        return true;
    }
    if (d->a_min_counts < 96u || d->a_max_counts < d->a_min_counts)
    {
        return false;
    }
    if (!strcmp(op, "table_begin") && o->n == 3u && num(o, "bank", 0u, 3u, &a) &&
        num(o, "length", 2u, 64u, &c))
    {
        snprintf(command, capacity, "WAVE_TABLE_BEGIN %u %u\n", (unsigned)a, (unsigned)c);
        d->a_table_length[a] = c;
        d->a_table_written[a] = 0u;
        d->a_table_crc[a] = 0u;
        d->a_table_committed_mask &= ~(1u << a);
        d->a_program_ready = false;
        d->a_program_readback = false;
    }
    else if (!strcmp(op, "table_set") && o->n == 4u && num(o, "bank", 0u, 3u, &a) &&
             d->a_table_length[a] >= 2u && num(o, "index", 0u, d->a_table_length[a] - 1u, &c) &&
             num(o, "value", 0u, 4095u, &e))
    {
        snprintf(command, capacity, "WAVE_TABLE_SET %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        d->a_table_values[a][c] = (uint16_t)e;
        d->a_table_written[a] |= UINT64_C(1) << c;
        d->a_table_committed_mask &= ~(1u << a);
        d->a_program_ready = false;
        d->a_program_readback = false;
    }
    else if (!strcmp(op, "table_commit") && o->n == 3u && num(o, "bank", 0u, 3u, &a) &&
             d->a_table_length[a] >= 2u && num(o, "crc", 0u, UINT32_MAX, &c) &&
             d->a_table_written[a] ==
                 (d->a_table_length[a] == 64u
                      ? UINT64_MAX
                      : ((UINT64_C(1) << d->a_table_length[a]) - UINT64_C(1))) &&
             connected_table_crc(d, a) == c)
    {
        snprintf(command, capacity, "WAVE_TABLE_COMMIT %u %u\n", (unsigned)a, (unsigned)c);
        d->a_table_committed_mask |= 1u << a;
        d->a_table_crc[a] = c;
        d->a_program_ready = false;
        d->a_program_readback = false;
    }
    else if (!strcmp(op, "program_begin") && o->n == 2u && num(o, "segments", 1u, 8u, &a))
    {
        snprintf(command, capacity, "PROGRAM_BEGIN %u\n", (unsigned)a);
        d->a_segment_count = a;
        d->a_segment_written_mask = 0u;
        d->a_program_ready = false;
        d->a_program_readback = false;
    }
    else if (!strcmp(op, "program_segment") && o->n == 10u && d->a_segment_count >= 1u &&
             num(o, "index", 0u, d->a_segment_count - 1u, &a) &&
             !(d->a_segment_written_mask & (1u << a)) && num(o, "bank", 0u, 3u, &c) &&
             (d->a_table_committed_mask & (1u << c)) && num(o, "period_ms", 20u, 10000u, &e) &&
             num(o, "low_code", 128u, 3967u, &f) && num(o, "high_code", f, 3967u, &g) &&
             num(o, "phase", 0u, 65535u, &h) && num(o, "interpolation", 0u, 2u, &i) &&
             num(o, "repetitions", 1u, 1500u, &j) && num(o, "duration_ms", 1u, 30000u, &k) &&
             k <= e * j && (f * d->a_period_counts + 2047u) / 4095u >= d->a_min_counts &&
             (g * d->a_period_counts + 2047u) / 4095u <= d->a_max_counts)
    {
        snprintf(command, capacity, "PROGRAM_SEG %u %u %u %u %u %u %u %u %u\n", (unsigned)a,
                 (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i,
                 (unsigned)j, (unsigned)k);
        d->a_segment_written_mask |= 1u << a;
        d->a_segments[a].bank = c;
        d->a_segments[a].period_ms = e;
        d->a_segments[a].low_code = f;
        d->a_segments[a].high_code = g;
        d->a_segments[a].phase = h;
        d->a_segments[a].interpolation = i;
        d->a_segments[a].repetitions = j;
        d->a_segments[a].duration_ms = k;
        d->a_program_ready = false;
        d->a_program_readback = false;
    }
    else if (!strcmp(op, "program_commit") && o->n == 1u && d->a_segment_count >= 1u &&
             d->a_segment_written_mask == ((1u << d->a_segment_count) - 1u))
    {
        total = 0u;
        for (index = 0u; index < d->a_segment_count; ++index)
        {
            if (d->a_segments[index].duration_ms > 30000u - total)
            {
                return false;
            }
            total += d->a_segments[index].duration_ms;
        }
        snprintf(command, capacity, "PROGRAM_COMMIT\n");
        d->a_program_duration_ms = total;
        d->a_program_crc = connected_program_crc(d);
        d->a_program_ready = false;
        d->a_program_readback = false;
        d->a_preset_confirmed = false;
        d->a_preset_readback = false;
        d->a_pending_kind = A_PENDING_COMMIT;
        d->a_status_fresh = false;
        return true;
    }
    if (*command)
    {
        d->a_pending_kind = A_PENDING_CONFIG;
        d->a_status_fresh = false;
        d->a_preset_confirmed = false;
        d->a_preset_readback = false;
        return true;
    }
    return false;
}
#if defined(PICO_V61_CONNECTED_DUAL_B)
static bool dual_b_dac_command(const struct bridge *b, struct bridge_device *d,
                               const struct object *o, const char *op, char *command,
                               size_t capacity, uint64_t now)
{
    uint32_t a, c, e, f, g, h, i, j, k;
    uint32_t total;
    unsigned index;
    if (!strcmp(op, "dac_s_program_status") && o->n == 1u)
    {
        strcpy(command, "DAC_S_PROGRAM?\n");
        d->b_dac_pending_kind = B_DAC_PENDING_PROGRAM_READBACK;
        return true;
    }
    if (!strcmp(op, "dac_s_run_program") && o->n == 3u && dual_a_safe_for_b(b, now) &&
        !d->b_dac_program_running && !d->b_source_lease_active && d->b_dac_program_ready &&
        d->b_dac_program_readback && d->b_source_safe && now >= d->b_status_checked_us &&
        now - d->b_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "lease_ms", 100u, 30000u, &a) && num(o, "program_crc", 0u, UINT32_MAX, &c) &&
        c == d->a_program_crc && a >= d->a_program_duration_ms)
    {
        snprintf(command, capacity, "DAC_S_RUN_PROGRAM %u\n", (unsigned)a);
        d->b_dac_pending_kind = B_DAC_PENDING_PROGRAM_RUN;
        d->b_dac_pending_lease_ms = a;
        d->b_dac_program_running = true;
        d->b_source_safe = false;
        d->b_dac_program_readback = false;
        return true;
    }
    if (d->b_dac_program_running || d->b_source_lease_active)
    {
        return false;
    }
    if (!strcmp(op, "dac_s_table_begin") && o->n == 3u && num(o, "bank", 0u, 3u, &a) &&
        num(o, "length", 2u, 64u, &c))
    {
        snprintf(command, capacity, "DAC_S_WAVE_TABLE_BEGIN %u %u\n", (unsigned)a, (unsigned)c);
        d->a_table_length[a] = c;
        d->a_table_written[a] = 0u;
        d->a_table_crc[a] = 0u;
        d->a_table_committed_mask &= ~(1u << a);
        d->b_dac_pending_kind = B_DAC_PENDING_TABLE_BEGIN;
        d->b_dac_pending_bank = a;
        d->b_dac_program_ready = false;
    }
    else if (!strcmp(op, "dac_s_table_set") && o->n == 4u && num(o, "bank", 0u, 3u, &a) &&
             d->a_table_length[a] >= 2u && num(o, "index", 0u, d->a_table_length[a] - 1u, &c) &&
             num(o, "value", 0u, 4095u, &e))
    {
        snprintf(command, capacity, "DAC_S_WAVE_TABLE_SET %u %u %u\n", (unsigned)a, (unsigned)c,
                 (unsigned)e);
        d->a_table_values[a][c] = (uint16_t)e;
        d->a_table_written[a] |= UINT64_C(1) << c;
        d->a_table_committed_mask &= ~(1u << a);
        d->b_dac_pending_kind = B_DAC_PENDING_TABLE_SET;
        d->b_dac_pending_bank = a;
        d->b_dac_pending_index = c;
        d->b_dac_pending_value = e;
        d->b_dac_program_ready = false;
    }
    else if (!strcmp(op, "dac_s_table_commit") && o->n == 3u && num(o, "bank", 0u, 3u, &a) &&
             d->a_table_length[a] >= 2u && num(o, "crc", 0u, UINT32_MAX, &c) &&
             d->a_table_written[a] ==
                 (d->a_table_length[a] == 64u
                      ? UINT64_MAX
                      : ((UINT64_C(1) << d->a_table_length[a]) - UINT64_C(1))) &&
             connected_table_crc(d, a) == c)
    {
        snprintf(command, capacity, "DAC_S_WAVE_TABLE_COMMIT %u %u\n", (unsigned)a, (unsigned)c);
        d->a_table_committed_mask |= 1u << a;
        d->a_table_crc[a] = c;
        d->b_dac_pending_kind = B_DAC_PENDING_TABLE_COMMIT;
        d->b_dac_pending_bank = a;
        d->b_dac_program_ready = false;
    }
    else if (!strcmp(op, "dac_s_program_begin") && o->n == 2u && num(o, "segments", 1u, 8u, &a))
    {
        snprintf(command, capacity, "DAC_S_PROGRAM_BEGIN %u\n", (unsigned)a);
        d->a_segment_count = a;
        d->a_segment_written_mask = 0u;
        d->b_dac_pending_kind = B_DAC_PENDING_PROGRAM_BEGIN;
        d->b_dac_program_ready = false;
    }
    else if (!strcmp(op, "dac_s_program_segment") && o->n == 10u && d->a_segment_count >= 1u &&
             num(o, "index", 0u, d->a_segment_count - 1u, &a) &&
             !(d->a_segment_written_mask & (1u << a)) && num(o, "bank", 0u, 3u, &c) &&
             (d->a_table_committed_mask & (1u << c)) && num(o, "period_ms", 20u, 10000u, &e) &&
             num(o, "low_code", 128u, 3967u, &f) && num(o, "high_code", f, 3967u, &g) &&
             num(o, "phase", 0u, 65535u, &h) && num(o, "interpolation", 0u, 2u, &i) &&
             num(o, "repetitions", 1u, 1500u, &j) && num(o, "duration_ms", 1u, 30000u, &k) &&
             k <= e * j)
    {
        snprintf(command, capacity, "DAC_S_PROGRAM_SEG %u %u %u %u %u %u %u %u %u\n", (unsigned)a,
                 (unsigned)c, (unsigned)e, (unsigned)f, (unsigned)g, (unsigned)h, (unsigned)i,
                 (unsigned)j, (unsigned)k);
        d->a_segment_written_mask |= 1u << a;
        d->a_segments[a].bank = c;
        d->a_segments[a].period_ms = e;
        d->a_segments[a].low_code = f;
        d->a_segments[a].high_code = g;
        d->a_segments[a].phase = h;
        d->a_segments[a].interpolation = i;
        d->a_segments[a].repetitions = j;
        d->a_segments[a].duration_ms = k;
        d->b_dac_pending_kind = B_DAC_PENDING_PROGRAM_SEGMENT;
        d->b_dac_pending_index = a;
        d->b_dac_program_ready = false;
    }
    else if (!strcmp(op, "dac_s_program_commit") && o->n == 1u && d->a_segment_count >= 1u &&
             d->a_segment_written_mask == ((1u << d->a_segment_count) - 1u))
    {
        total = 0u;
        for (index = 0u; index < d->a_segment_count; ++index)
        {
            if (d->a_segments[index].duration_ms > 30000u - total)
            {
                return false;
            }
            total += d->a_segments[index].duration_ms;
        }
        strcpy(command, "DAC_S_PROGRAM_COMMIT\n");
        d->a_program_duration_ms = total;
        d->a_program_crc = connected_program_crc(d);
        d->b_dac_pending_kind = B_DAC_PENDING_PROGRAM_COMMIT;
        d->b_dac_program_ready = false;
    }
    if (*command)
    {
        d->b_dac_program_readback = false;
        d->b_source_safe = false;
    }
    return *command != '\0';
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dev_b_target_command(const struct bridge *b, struct bridge_device *d,
                                 const struct object *o, const char *op, char *command,
                                 size_t capacity, uint64_t now)
{
    uint32_t period_min, period_max, high_min, high_max, matches, releases;
    uint32_t success, baseline, response, lease, index;
    if (!strcmp(op, "target_sim_status") && o->n == 1u && !d->running)
    {
        strcpy(command, "TARGET_SIM?\n");
        d->b_target_sim_pending_kind = B_TARGET_PENDING_STATUS;
        return true;
    }
    if (!strcmp(op, "target_sim_attempt") && o->n == 2u && !d->running &&
        num(o, "index", 0u, 63u, &index))
    {
        snprintf(command, capacity, "TARGET_SIM_ATTEMPT? %u\n", (unsigned)index);
        d->b_target_sim_pending_index = index;
        d->b_target_sim_pending_kind = B_TARGET_PENDING_ATTEMPT;
        return true;
    }
    if (!strcmp(op, "target_sim_stop") && o->n == 1u && !d->running)
    {
        strcpy(command, "TARGET_SIM_STOP\n");
        d->b_target_sim_pending_kind = B_TARGET_PENDING_STOP;
        return true;
    }
    if (!strcmp(op, "target_sim_config") && o->n == 10u && !d->running && !d->b_target_sim_active &&
        !d->b_dac_program_running && !d->b_source_lease_active && !dual_b_measurement_pending(b) &&
        d->b_source_safe && now >= d->b_status_checked_us &&
        now - d->b_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "period_min_ticks", 8u, 4095u, &period_min) &&
        num(o, "period_max_ticks", period_min, 4095u, &period_max) &&
        num(o, "high_min_ticks", 1u, 2046u, &high_min) &&
        num(o, "high_max_ticks", high_min, 2046u, &high_max) && high_max < period_min &&
        num(o, "match_periods", 1u, 1024u, &matches) &&
        num(o, "release_periods", 1u, 1024u, &releases) &&
        num(o, "success_attempt", 1u, 64u, &success) &&
        num(o, "baseline_mv", 0u, 3300u, &baseline) && num(o, "response_mv", 0u, 3300u, &response))
    {
        snprintf(command, capacity, "TARGET_SIM_CONFIG %u %u %u %u %u %u %u %u %u\n",
                 (unsigned)period_min, (unsigned)period_max, (unsigned)high_min, (unsigned)high_max,
                 (unsigned)matches, (unsigned)releases, (unsigned)success, (unsigned)baseline,
                 (unsigned)response);
        d->b_target_sim_baseline_mv = baseline;
        d->b_target_sim_pending_kind = B_TARGET_PENDING_CONFIG;
        d->b_target_sim_configured = false;
        return true;
    }
    if (!strcmp(op, "target_sim_run") && o->n == 2u && !d->running && !d->b_target_sim_active &&
        d->b_target_sim_configured && !d->b_dac_program_running && !d->b_source_lease_active &&
        !dual_b_measurement_pending(b) && dual_a_safe_for_b(b, now) && d->b_source_safe &&
        now >= d->b_status_checked_us && now - d->b_status_checked_us <= BRIDGE_A_STATUS_FRESH_US &&
        num(o, "lease_ms", 100u, 30000u, &lease))
    {
        snprintf(command, capacity, "TARGET_SIM_RUN %u\n", (unsigned)lease);
        d->b_target_sim_pending_lease_ms = lease;
        d->b_target_sim_pending_kind = B_TARGET_PENDING_RUN;
        d->b_source_safe = false;
        return true;
    }
    return false;
}
#endif
#endif
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dev_b_loader_command(struct bridge *b, struct bridge_device *d, const struct object *o,
                                 const char *op, char *command, size_t capacity, uint64_t now);
#endif
static int device_by_session(struct bridge *b, uint32_t s)
{
    int i;
    for (i = 0; i < 2; ++i)
    {
        if (b->devices[i].opened && b->devices[i].session == s)
        {
            return i;
        }
    }
    return -1;
}
static void tx(struct bridge *b, unsigned dev, const char *s)
{
    if (b->uart_send)
    {
        b->uart_send(b->context, dev, s, strlen(s));
    }
}
static void stop_device(struct bridge *b, unsigned i)
{
    struct bridge_device *d = &b->devices[i];
#if defined(PICO_V61_CONNECTED_V61_A)
    if (i == BRIDGE_A &&
        (d->running
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
         || d->a_campaign_active || d->a_diag_running || d->a_pending_kind == A_PENDING_DIAG_START
#endif
         ))
    {
        tx(b, i, "STOP\n");
        connected_a_invalidate(d);
    }
#endif
    if (i == BRIDGE_B && d->verified && d->running)
    {
        tx(b, i, "ACQ STOP\n");
    }
#if defined(PICO_V61_CONNECTED_DUAL_B)
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (i == BRIDGE_B && d->verified &&
        (d->b_v2_watch_active || d->b_v2_pending_kind == B_V2_PENDING_WATCH_START ||
         d->b_v2_pending_kind == B_V2_PENDING_WATCH_FINISH))
    {
        tx(b, i, "WATCH STOP\n");
        d->b_v2_watch_active = false;
    }
    if (i == BRIDGE_B && d->verified && d->b_target_sim_active)
    {
        tx(b, i, "TARGET_SIM_STOP\n");
        d->b_target_sim_active = false;
    }
#endif
    if (i == BRIDGE_B && d->verified && d->b_dac_program_running)
    {
        tx(b, i, "DAC_S_STOP\n");
        d->b_dac_program_running = false;
    }
    if (i == BRIDGE_B && d->verified && d->b_source_lease_active)
    {
        tx(b, i, "SOURCE_LEASE 0\n");
        d->b_source_lease_active = false;
    }
#endif
    d->running = false;
#if defined(PICO_V61_CONNECTED_V61_A)
    if (i == BRIDGE_A)
    {
        d->a_output_mode = 0u;
    }
#endif
}
#if defined(PICO_V61_CONNECTED_V61_A)
static void connected_a_abort(struct bridge *b)
{
    struct bridge_device *d = &b->devices[BRIDGE_A];
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    bool paired_us_watch = d->a_us_active && b->devices[BRIDGE_B].b_v2_watch_active;
#endif
    if (d->opened &&
        (d->running
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
         || d->a_campaign_active || d->a_diag_running || d->a_pending_kind == A_PENDING_DIAG_START
#endif
         ))
    {
        stop_device(b, BRIDGE_A);
        d->pending = false;
        d->verified = false;
        connected_a_invalidate(d);
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (paired_us_watch)
    {
        /* Preserve B's session/sequence until its caller receives an error.
           Request A/B cutoff now; their independent leases bound UART failure. */
        stop_device(b, BRIDGE_B);
        b->devices[BRIDGE_B].pending = false;
        b->devices[BRIDGE_B].verified = false;
    }
#endif
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static void connected_b_watch_abort_a(struct bridge *b, unsigned di)
{
    const struct bridge_device *d = &b->devices[BRIDGE_B];

    if (di == BRIDGE_B &&
        (d->b_v2_watch_active || d->b_v2_pending_kind == B_V2_PENDING_WATCH_START ||
         d->b_v2_pending_kind == B_V2_PENDING_WATCH_FINISH))
    {
        connected_a_abort(b);
    }
}
#endif
static void connected_uart_malformed(struct bridge *b, unsigned di)
{
    if (di == BRIDGE_A)
    {
        connected_a_abort(b);
        b->devices[BRIDGE_A].verified = false;
        connected_a_invalidate(&b->devices[BRIDGE_A]);
    }
    else
    {
        b->b_interlock_failed = true;
        connected_a_abort(b);
    }
}
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dev_b_loader_set_baud(struct bridge *b, uint32_t baud);
#endif
static void reset_device(struct bridge *b, unsigned i)
{
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (i == BRIDGE_A && b->devices[BRIDGE_A].a_us_active)
        connected_a_abort(b);
    connected_b_watch_abort_a(b, i);
#endif
    stop_device(b, i);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (i == BRIDGE_B && b->devices[i].b_loader_probe_115200)
    {
        (void)dev_b_loader_set_baud(b, 921600u);
    }
#endif
    memset(&b->devices[i], 0, sizeof b->devices[i]);
}
#if defined(PICO_V61_CONNECTED_DUAL_B)
static bool local_request(struct bridge *b, const struct object *o, const char *op,
                          uint32_t session, uint32_t sequence)
{
    char answer[256];
    unsigned action = 0u;
    uint32_t a = 0u;
    uint32_t b_arg = 0u;
    const char *channel = str(o, "channel");
    const char *mode = str(o, "mode");
    if (strcmp(op, "pico_gpio") != 0 && strcmp(op, "pico_adc") != 0 && strcmp(op, "pico_pwm") != 0
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        && strcmp(op, "pico_observer_arm") != 0 &&
        strcmp(op, "pico_observer_snapshot") != 0 &&
        strcmp(op, "pico_observer_status") != 0 &&
        strcmp(op, "pico_observer_cancel") != 0 && strcmp(op, "pico_observer_raw") != 0 &&
        strcmp(op, "pico_observer_edges") != 0
#endif
    )
    {
        return false;
    }
    if (!b->local_op)
    {
        error(b, session, sequence, "unsupported_local_hardware");
        return true;
    }
    if (!strcmp(op, "pico_gpio") && o->n == 1u)
    {
        action = BRIDGE_LOCAL_GPIO;
    }
    else if (!strcmp(op, "pico_adc") && o->n == 3u && num(o, "samples", 8u, 256u, &a) && channel)
    {
        if (!strcmp(channel, "dummy"))
        {
            action = BRIDGE_LOCAL_ADC_DUMMY;
        }
        else if (!strcmp(channel, "line"))
        {
            action = BRIDGE_LOCAL_ADC_LINE;
        }
        else if (!strcmp(channel, "ctrl"))
        {
            action = BRIDGE_LOCAL_ADC_CTRL;
        }
    }
    else if (!strcmp(op, "pico_pwm") && mode)
    {
        if (!strcmp(mode, "off") && o->n == 2u)
        {
            action = BRIDGE_LOCAL_PWM_OFF;
        }
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    else if (!strcmp(op, "pico_observer_arm") && o->n == 3u &&
             num(o, "rate_mhz", 75u, 150u, &a) && (a == 75u || a == 150u) &&
             num(o, "duration_us", 1u, a == 75u ? 13981u : 6990u, &b_arg))
    {
        action = BRIDGE_LOCAL_OBSERVER_ARM;
    }
    else if (!strcmp(op, "pico_observer_snapshot") && o->n == 3u &&
             num(o, "rate_mhz", 75u, 150u, &a) && (a == 75u || a == 150u) &&
             num(o, "duration_us", 1u, a == 75u ? 13981u : 6990u, &b_arg))
    {
        action = BRIDGE_LOCAL_OBSERVER_SNAPSHOT;
    }
    else if (!strcmp(op, "pico_observer_status") && o->n == 1u)
    {
        action = BRIDGE_LOCAL_OBSERVER_STATUS;
    }
    else if (!strcmp(op, "pico_observer_cancel") && o->n == 1u)
    {
        action = BRIDGE_LOCAL_OBSERVER_CANCEL;
    }
    else if (!strcmp(op, "pico_observer_raw") && o->n == 3u &&
             num(o, "offset", 0u, 65535u, &a) && num(o, "count", 1u, 16u, &b_arg))
    {
        action = BRIDGE_LOCAL_OBSERVER_RAW_PAGE;
    }
    else if (!strcmp(op, "pico_observer_edges") && o->n == 3u &&
             num(o, "offset", 0u, 1048575u, &a) && num(o, "count", 1u, 8u, &b_arg))
    {
        action = BRIDGE_LOCAL_OBSERVER_EDGE_PAGE;
    }
#endif
    if (action == 0u)
    {
        error(b, session, sequence, "unsupported_or_invalid_operation");
        return true;
    }
    if (!b->local_op(b->local_context, action, a, b_arg, answer, sizeof answer))
    {
        error(b, session, sequence, "local_hardware_error");
        return true;
    }
    enqueue(b, BRIDGE_RESPONSE, session, sequence, answer);
    return true;
}
#endif
static void request(struct bridge *b, const uint8_t *frame, size_t n, uint64_t now)
{
    uint32_t s = get32(frame + 8), q = get32(frame + 12);
    struct object o;
    char json[BRIDGE_MAX_PAYLOAD + 1u];
    const char *op;
    int di;
    struct bridge_device *d;
    char command[128];
    /* A full output queue cannot return a reply. Leave the request sequence
       and device state intact so no UART action occurs without a response. */
    if (b->q_count >= BRIDGE_QUEUE_SIZE)
    {
        ++b->dropped_packets;
        return;
    }
    memcpy(json, frame + 20, n);
    json[n] = 0;
    if (memchr(json, 0, n) || !parse(json, &o))
    {
        error(b, s, q, "invalid_json");
        return;
    }
    op = str(&o, "op");
    if (!op)
    {
        error(b, s, q, "missing_op");
        return;
    }
    if (s == 0)
    {
        if (q != b->control_next)
        {
            error(b, s, q, "sequence");
            return;
        }
        if (b->control_next == UINT32_MAX)
        {
            error(b, s, q, "control_sequence_exhausted");
            return;
        }
        ++b->control_next;
        if (!strcmp(op, "hello") && o.n == 1)
        {
            char p[768];
            snprintf(p, sizeof p,
                     "{\"ok\":true,\"firmware\":\"pico_v61\",\"version\":61,\"protocol\":1,\"boot_"
                     "id\":\"%016" PRIx64 "\",\"max_payload\":2048,\"queue_capacity\":32,\"session_"
                     "limit\":128,\"a_" HELLO_A_FIELDS HELLO_ROLE_FIELDS
                     "kind\":\"pico_line_processing_us\"}",
                     b->boot_id);
            enqueue(b, BRIDGE_RESPONSE, s, q, p);
            return;
        }
        if (!strcmp(op, "diagnostics") && o.n == 1)
        {
            char p[768];
            uint64_t elapsed = now - b->start_us;
            snprintf(p, sizeof p,
                     "{\"ok\":true,\"uptime_us\":%" PRIu64 ",\"usb_rx_bytes\":%" PRIu64
                     ",\"usb_tx_bytes\":%" PRIu64 ",\"dropped_packets\":%" PRIu64
                     ",\"crc_errors\":%" PRIu64 ",\"framing_errors\":%" PRIu64
                     ",\"uart_errors\":%" PRIu64 ",\"uart_crc_errors\":%" PRIu64
                     ",\"usb_disconnects\":%" PRIu64
                     ",\"queue_occupancy\":%u,\"queue_capacity\":32,\"a_rx_bytes\":%" PRIu64
                     ",\"b_rx_bytes\":%" PRIu64 ",\"elapsed_us\":%" PRIu64 "}",
                     now, b->usb_rx_bytes, b->usb_tx_bytes, b->dropped_packets, b->crc_errors,
                     b->framing_errors, b->uart_errors, b->uart_crc_errors, b->usb_disconnects,
                     b->q_count, b->devices[0].rx_bytes, b->devices[1].rx_bytes, elapsed);
            enqueue(b, BRIDGE_RESPONSE, s, q, p);
            return;
        }
#if defined(PICO_V62_CONNECTED_A)
        if (!strcmp(op, "clone_guard") && o.n == 1u)
        {
            char p[512];
            const struct bridge_device *a = &b->devices[BRIDGE_A];
            const struct bridge_device *source = &b->devices[BRIDGE_B];
            snprintf(
                p, sizeof p,
                "{\"ok\":true,\"a_safe\":%u,\"a_fresh\":%u,\"a_pa10_high\":%u,"
                "\"a_status_age_us\":%" PRIu64 ",\"b_open\":%u,\"b_verified\":%u,"
                "\"b_running\":%u,\"b_pending\":%u,\"b_gpu_on\":%u,"
                "\"b_gpu_age_us\":%" PRIu64 ",\"b_lease\":%u,"
                "\"b_lease_left_us\":%" PRIu64 ",\"b_interlock_failed\":%u,"
                "\"ready_600ms\":%u}",
                (unsigned)a->a_status_safe, (unsigned)a->a_status_fresh, (unsigned)a->a_pa10_high,
                now >= a->a_status_checked_us ? now - a->a_status_checked_us : UINT64_MAX,
                (unsigned)source->opened, (unsigned)source->verified, (unsigned)source->running,
                (unsigned)source->pending, (unsigned)source->b_gpu_on,
                now >= source->b_gpu_checked_us ? now - source->b_gpu_checked_us : UINT64_MAX,
                (unsigned)source->b_source_lease_active,
                source->b_source_lease_until_us > now ? source->b_source_lease_until_us - now : 0u,
                (unsigned)b->b_interlock_failed,
                (unsigned)connected_b_clone_source_ready(b, now, 600u));
            enqueue(b, BRIDGE_RESPONSE, s, q, p);
            return;
        }
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
        if (local_request(b, &o, op, s, q))
        {
            return;
        }
#endif
        error(b, s, q, "unsupported_control");
        return;
    }
    di = device_by_session(b, s);
    if (!strcmp(op, "open"))
    {
        const char *name = str(&o, "device");
        unsigned dev;
        unsigned i;
        if (o.n != 2 || q != 0 || !name || (strcmp(name, "A") != 0 && strcmp(name, "B") != 0))
        {
            error(b, s, q, "invalid_open");
            return;
        }
        dev = !strcmp(name, "A") ? BRIDGE_A : BRIDGE_B;
        if (b->devices[dev].opened || di >= 0)
        {
            error(b, s, q, "device_busy");
            return;
        }
        for (i = 0; i < b->used_count; ++i)
        {
            if (b->used_sessions[i] == s)
            {
                error(b, s, q, "session_reused");
                return;
            }
        }
        if (b->used_count >= BRIDGE_MAX_SESSIONS_PER_BOOT)
        {
            error(b, s, q, "session_budget");
            return;
        }
        b->used_sessions[b->used_count++] = s;
        d = &b->devices[dev];
        memset(d, 0, sizeof *d);
        d->opened = true;
        d->session = s;
        d->next_request = 1;
        d->last_request_us = now;
        d->opening = true;
        d->pending = true;
        d->pending_sequence = q;
        d->deadline_us = now + BRIDGE_TIMEOUT_US;
        tx(b, dev, "ID?\n");
        return;
    }
    if (di < 0)
    {
        error(b, s, q, "unknown_session");
        return;
    }
    d = &b->devices[di];
    if (q != d->next_request)
    {
        error(b, s, q, "sequence");
        return;
    }
    if (q >= BRIDGE_MAX_SESSION_REQUESTS)
    {
        error(b, s, q, "request_budget");
        return;
    }
    ++d->next_request;
#if defined(PICO_V61_CONNECTED_V61_A)
    if (di != BRIDGE_A)
    {
        d->last_request_us = now;
    }
#else
    d->last_request_us = now;
#endif
    if (!strcmp(op, "close") && o.n == 1)
    {
        reset_device(b, (unsigned)di);
        enqueue(b, BRIDGE_RESPONSE, s, q, "{\"ok\":true,\"closed\":true}");
        return;
    }
    if (!strcmp(op, "keepalive") && o.n == 1)
    {
#if defined(PICO_V61_CONNECTED_V61_A)
        if (di == BRIDGE_A)
        {
            d->last_request_us = now;
        }
#endif
        enqueue(b, BRIDGE_RESPONSE, s, q, "{\"ok\":true,\"lease_ms\":5000}");
        return;
    }
#if defined(PICO_V61_CONNECTED_V61_A)
    if (di == BRIDGE_A && !strcmp(op, "stop") && o.n == 1u)
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        bool us_watch_stop = d->a_us_active && b->devices[BRIDGE_B].b_v2_watch_active;
#endif
        if (d->pending)
        {
            /* A's untagged UART replies cannot distinguish an old response
               from STOP's response. Send the abort but never claim an ACK. */
            tx(b, BRIDGE_A, "STOP\n");
            d->pending = false;
            d->running = false;
            d->a_output_mode = 0u;
            d->verified = false;
            connected_a_invalidate(d);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            if (us_watch_stop)
            {
                stop_device(b, BRIDGE_B);
                b->devices[BRIDGE_B].pending = false;
                b->devices[BRIDGE_B].verified = false;
            }
#endif
            error(b, s, q, "stop_sent_unconfirmed");
            return;
        }
        d->pending = true;
        d->pending_sequence = q;
        d->deadline_us = now + BRIDGE_TIMEOUT_US;
        d->a_pending_kind = A_PENDING_STOP;
        d->running = false;
        d->a_output_mode = 0u;
        connected_a_invalidate(d);
        tx(b, BRIDGE_A, "STOP\n");
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        if (us_watch_stop)
        {
            stop_device(b, BRIDGE_B);
            b->devices[BRIDGE_B].pending = false;
            b->devices[BRIDGE_B].verified = false;
        }
#endif
        return;
    }
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (di == BRIDGE_B && !strcmp(op, "v2_watch_line_stop") && o.n == 1u && d->pending &&
        (d->b_v2_watch_active || d->b_v2_pending_kind == B_V2_PENDING_WATCH_START ||
         d->b_v2_pending_kind == B_V2_PENDING_WATCH_FINISH))
    {
        connected_a_abort(b);
        reset_device(b, BRIDGE_B);
        error(b, s, q, "stop_sent_unconfirmed");
        return;
    }
    if (di == BRIDGE_B && !strcmp(op, "v2_watch_line_stop") && o.n == 1u && d->b_v2_watch_active &&
        b->devices[BRIDGE_A].a_us_active)
    {
        connected_a_abort(b);
        reset_device(b, BRIDGE_B);
        error(b, s, q, "a_us_aborted_by_watch_stop");
        return;
    }
    if (di == BRIDGE_B && !strcmp(op, "target_sim_stop") && o.n == 1u && !d->running && d->pending)
    {
        tx(b, BRIDGE_B, "TARGET_SIM_STOP\n");
        d->pending = false;
        d->verified = false;
        d->b_target_sim_active = false;
        d->b_source_lease_active = false;
        error(b, s, q, "stop_sent_unconfirmed");
        return;
    }
#endif
    if (di == BRIDGE_B && !strcmp(op, "dac_s_stop") && o.n == 1u && !d->running)
    {
        if (d->pending)
        {
            tx(b, BRIDGE_B, "DAC_S_STOP\n");
            d->pending = false;
            d->verified = false;
            d->b_dac_program_running = false;
            d->b_source_lease_active = false;
            error(b, s, q, "stop_sent_unconfirmed");
            return;
        }
        if (!d->verified)
        {
            error(b, s, q, "unverified_device");
            return;
        }
        d->pending = true;
        d->pending_sequence = q;
        d->deadline_us = now + BRIDGE_TIMEOUT_US;
        d->b_dac_pending_kind = B_DAC_PENDING_PROGRAM_STOP;
        d->b_dac_program_running = false;
        d->b_source_safe = false;
        tx(b, BRIDGE_B, "DAC_S_STOP\n");
        return;
    }
#endif
    if (d->pending)
    {
        error(b, s, q, "transaction_busy");
        return;
    }
    if (!d->verified)
    {
        error(b, s, q, "unverified_device");
        return;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (di == BRIDGE_B && d->b_loader_mode != B_LOADER_APP_NEW &&
        strncmp(op, "b_loader_", 9u) != 0 &&
        !(d->b_loader_mode == B_LOADER_APP_OLD && o.n == 2u && !strcmp(op, "query") &&
          str(&o, "query") &&
          (!strcmp(str(&o, "query"), "status") || !strcmp(str(&o, "query"), "identity"))))
    {
        error(b, s, q, "loader_restricted_identity");
        return;
    }
    if (di == BRIDGE_B && d->b_v2_watch_active && strcmp(op, "v2_watch_line_finish") != 0 &&
        strcmp(op, "v2_watch_line_stop") != 0 &&
        !(o.n == 2u && !strcmp(op, "query") && str(&o, "query") &&
          (!strcmp(str(&o, "query"), "status") || !strcmp(str(&o, "query"), "identity"))))
    {
        error(b, s, q, "watch_active");
        return;
    }
    if (di == BRIDGE_B && d->b_v2_watch_active && b->devices[BRIDGE_A].a_us_active &&
        !strcmp(op, "v2_watch_line_finish"))
    {
        error(b, s, q, "a_us_active");
        return;
    }
    if (di == BRIDGE_A && d->a_us_active && strcmp(op, "a_us_status") != 0 &&
        strcmp(op, "a_us_cancel") != 0)
    {
        error(b, s, q, "a_us_active");
        return;
    }
    if (di == BRIDGE_B && d->b_target_sim_active && strcmp(op, "target_sim_status") != 0 &&
        strcmp(op, "target_sim_attempt") != 0 && strcmp(op, "target_sim_stop") != 0 &&
        !(o.n == 2u && !strcmp(op, "query") && str(&o, "query") &&
          (!strcmp(str(&o, "query"), "status") || !strcmp(str(&o, "query"), "identity"))))
    {
        error(b, s, q, "target_sim_active");
        return;
    }
#endif
    memset(command, 0, sizeof command);
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (di == BRIDGE_B)
    {
        d->b_dac_pending_kind = B_DAC_PENDING_NONE;
        d->b_v2_pending_kind = B_V2_PENDING_NONE;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        d->b_target_sim_pending_kind = B_TARGET_PENDING_NONE;
        d->b_loader_pending_kind = B_LOADER_PENDING_NONE;
#endif
    }
#endif
    if (!strcmp(op, "query") && o.n == 2)
    {
        const char *query = str(&o, "query");
        if (query)
        {
            if (!strcmp(query, "identity"))
            {
                strcpy(command, "ID?\n");
            }
            else if (!strcmp(query, "status"))
            {
                strcpy(command, "ST?\n");
#if defined(PICO_V61_CONNECTED_V61_A)
                if (di == BRIDGE_A)
                {
                    d->a_pending_kind = A_PENDING_STATUS;
                }
#if defined(PICO_V61_CONNECTED_DUAL_B)
                else
                {
                    d->b_dac_pending_kind = B_DAC_PENDING_STATUS;
                }
#endif
#endif
            }
            else if (!strcmp(query, "capabilities"))
            {
                strcpy(command, "CAPS?\n");
            }
            else if (!strcmp(query, "health") && di == BRIDGE_B)
            {
                strcpy(command, "HEALTH?\n");
            }
            else if (!strcmp(query, "acq_status") && di == BRIDGE_B)
            {
                strcpy(command, "ACQ STATUS?\n");
            }
        }
    }
    else if (di == BRIDGE_B && !strcmp(op, "configure") && o.n == 4)
    {
        uint32_t mask, interval, oversample;
        if (!d->running && num(&o, "mask", 1, 7, &mask) &&
            num(&o, "interval_ms", 10, 10000, &interval) &&
            num(&o, "oversample", 1, 16, &oversample))
        {
            snprintf(command, sizeof command, "ACQ CONFIG %u %u %u\n", (unsigned)mask,
                     (unsigned)interval, (unsigned)oversample);
#if defined(PICO_V61_CONNECTED_V61_A)
            d->b_pending_interval_ms = interval;
            d->b_pending_mask = mask;
            d->b_pending_samples = oversample;
#endif
        }
    }
    else if (di == BRIDGE_B && !strcmp(op, "channel_config") && o.n == 2)
    {
        uint32_t channel;
        if (num(&o, "channel", 0, 2, &channel))
        {
            snprintf(command, sizeof command, "ACQ CHANNEL? %u\n", (unsigned)channel);
        }
    }
    else if (di == BRIDGE_B && !strcmp(op, "channel") && o.n == 4)
    {
        uint32_t channel, lo, hi;
        if (!d->running && num(&o, "channel", 0, 2, &channel) && num(&o, "low_mv", 0, 3300, &lo) &&
            num(&o, "high_mv", 0, 3300, &hi) && lo < hi)
        {
            snprintf(command, sizeof command, "ACQ CHANNEL %u %u %u\n", (unsigned)channel,
                     (unsigned)lo, (unsigned)hi);
        }
    }
    else if (di == BRIDGE_B && !strcmp(op, "start") && o.n == 4)
    {
        const char *mode = str(&o, "mode");
        uint32_t frames, duration;
        if (!d->running && mode && num(&o, "duration_ms", 10, 120000, &duration) &&
            num(&o, "frames", 0, 100000, &frames) &&
#if defined(PICO_V61_CONNECTED_DUAL_B)
            !d->b_source_lease_active && !d->b_dac_program_running &&
            !dual_b_measurement_pending(b) &&
#endif
            ((!strcmp(mode, "finite") && frames > 0) || (!strcmp(mode, "stream") && frames == 0)))
        {
            snprintf(command, sizeof command, "ACQ START %s %u %u\n", mode, (unsigned)frames,
                     (unsigned)duration);
            d->running = true;
#if defined(PICO_V61_CONNECTED_V61_A)
            d->b_pending_stream = !strcmp(mode, "stream");
            d->b_pending_frames = frames;
            d->b_pending_duration_ms = duration;
            d->b_streaming = false;
            b->b_good_since_start = false;
            b->b_start_confirmed = false;
            b->b_interlock_failed = false;
            b->b_expected_seq = 0u;
            b->b_drop_baseline = b->dropped_packets;
            b->b_crc_baseline = b->uart_crc_errors;
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
            d->b_source_safe = false;
#endif
        }
    }
    else if (di == BRIDGE_B && !strcmp(op, "stop") && o.n == 1)
    {
        strcpy(command, "ACQ STOP\n");
        d->running = false;
    }
#if defined(PICO_V61_CONNECTED_DUAL_B)
    else if (di == BRIDGE_B && !strncmp(op, "v2_", 3u))
    {
        bool clone_meter = false;
        bool clone_capture = false;
        bool clone_log_read = false;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        bool watch_start = !strcmp(op, "v2_watch_line_start");
        bool watch_release =
            !strcmp(op, "v2_watch_line_finish") || !strcmp(op, "v2_watch_line_stop");
        uint32_t watch_timeout_ms = 0u;
        bool watch_ready =
            !watch_start ||
            (o.n == 4u && num(&o, "timeout_ms", 100u, 5000u, &watch_timeout_ms) &&
             (dual_a_safe_for_b(b, now) || dual_a_campaign_running_for_watch(b, now)) &&
             d->b_source_lease_active && d->b_gpu_on && now >= d->b_gpu_checked_us &&
             now - d->b_gpu_checked_us <= BRIDGE_A_STATUS_FRESH_US && !d->b_v2_watch_active &&
             !d->b_target_sim_active && d->b_source_lease_until_us > now &&
             d->b_source_lease_until_us - now >=
                 ((uint64_t)watch_timeout_ms + UINT64_C(100)) * UINT64_C(1000));
#endif
#if defined(PICO_V76_CONNECTED_A)
        clone_log_read = b->devices[BRIDGE_A].running && b->devices[BRIDGE_A].a_output_mode == 4u &&
                         (!strcmp(op, "v2_log_status") || !strcmp(op, "v2_log_dump"));
#endif
#if defined(PICO_V62_CONNECTED_A)
        uint32_t duration_ms = 0u;
        clone_meter = b->devices[BRIDGE_A].running && b->devices[BRIDGE_A].a_output_mode == 3u &&
                      !strcmp(op, "v2_meter") && str(&o, "source") &&
                      !strcmp(str(&o, "source"), "LINE") &&
                      num(&o, "duration_ms", 1u, 50u, &duration_ms) &&
                      connected_b_clone_source_ready(b, now, duration_ms + 100u);
#endif
#if defined(PICO_V74_MEASURE)
        if (b->devices[BRIDGE_A].running &&
            (b->devices[BRIDGE_A].a_output_mode == 3u
#if defined(PICO_V76_CONNECTED_A)
             || b->devices[BRIDGE_A].a_output_mode == 4u
#endif
             ) &&
            num(&o, "duration_ms", 1u, 200u, &duration_ms) &&
#if defined(PICO_V76_CONNECTED_A)
            (b->devices[BRIDGE_A].a_output_mode == 4u
                 ? connected_b_clone_source_lease_live(b, now)
                 : connected_b_clone_source_ready(b, now, duration_ms + 100u)))
#else
            connected_b_clone_source_ready(b, now, duration_ms + 100u))
#endif
        {
            if ((!strcmp(op, "v2_delay") && str(&o, "reference") &&
                 !strcmp(str(&o, "reference"), "GPU") && str(&o, "signal") &&
                 !strcmp(str(&o, "signal"), "LINE") && str(&o, "edge") &&
                 (!strcmp(str(&o, "edge"), "R") || !strcmp(str(&o, "edge"), "F"))) ||
                (!strcmp(op, "v2_capture") && str(&o, "source") &&
                 !strcmp(str(&o, "source"), "LINE")))
            {
                clone_capture = true;
            }
        }
#endif
        if (!d->running &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            (!d->b_dac_program_running || watch_start || watch_release) && watch_ready &&
#else
            !d->b_dac_program_running &&
#endif
            (!b->devices[BRIDGE_A].running || clone_meter || clone_capture || clone_log_read
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
             || watch_start || watch_release
#endif
             ) &&
            !dual_b_measurement_pending(b))
        {
            (void)dual_v2_command(d, &o, op, command, sizeof command);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            if (d->b_v2_pending_kind == B_V2_PENDING_WATCH_START)
            {
                d->b_v2_watch_deadline_us =
                    now + (uint64_t)d->b_v2_watch_timeout_ms * UINT64_C(1000);
            }
#endif
        }
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    else if (di == BRIDGE_B && !strncmp(op, "b_loader_", 9u))
    {
        (void)dev_b_loader_command(b, d, &o, op, command, sizeof command, now);
    }
    else if (di == BRIDGE_B && !strncmp(op, "target_sim_", 11u))
    {
        (void)dev_b_target_command(b, d, &o, op, command, sizeof command, now);
    }
#endif
    else if (di == BRIDGE_B && !strcmp(op, "source_lease") && o.n == 2u)
    {
        uint32_t lease;
        if (!d->running && !d->b_dac_program_running && !dual_b_measurement_pending(b) &&
            num(&o, "lease_ms", 0u, 30000u, &lease) && (lease == 0u || lease >= 100u) &&
            (lease == 0u || dual_a_safe_for_b(b, now)))
        {
            snprintf(command, sizeof command, "SOURCE_LEASE %u\n", (unsigned)lease);
            d->b_source_lease_pending = true;
            d->b_source_lease_pending_ms = lease;
            d->b_source_safe = false;
        }
    }
    else if (di == BRIDGE_B && !d->running && !d->b_dac_program_running &&
             !dual_b_measurement_pending(b) &&
             (dual_b_off_command(&o, op) ||
              (dual_a_safe_for_b(b, now) && dual_b_lease_covers(d, &o, op, now))))
    {
        (void)dual_b_command(&o, op, command, sizeof command);
        if (*command)
        {
            d->b_source_safe = false;
        }
    }
    else if (di == BRIDGE_B && !d->running && !b->devices[BRIDGE_A].running &&
             !dual_b_measurement_pending(b))
    {
        (void)dual_b_dac_command(b, d, &o, op, command, sizeof command, now);
    }
#endif
#if defined(PICO_V61_CONNECTED_V61_A)
    else if (di == BRIDGE_A)
    {
        (void)connected_a_command(b, d, &o, op, command, sizeof command, now);
    }
#endif
    if (!*command)
    {
        error(b, s, q, "unsupported_or_invalid_operation");
        return;
    }
    d->pending = true;
    d->pending_start = !strncmp(command, "ACQ START ", 10);
    d->pending_sequence = q;
    d->deadline_us = now + BRIDGE_TIMEOUT_US;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (di == BRIDGE_B && d->b_loader_pending_kind == B_LOADER_PENDING_ERASE)
    {
        d->deadline_us = now + UINT64_C(15000000);
    }
    else if (di == BRIDGE_B && d->b_loader_pending_kind == B_LOADER_PENDING_CRC)
    {
        d->deadline_us = now + UINT64_C(5000000);
    }
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (di == BRIDGE_B && !strncmp(command, "GPU GAP ", 8u))
    {
        uint32_t duration;
        if (num(&o, "duration_us", 1u, 5000000u, &duration))
        {
            d->deadline_us += duration;
        }
    }
    if (di == BRIDGE_B && (d->b_v2_pending_kind == B_V2_PENDING_METER ||
                           d->b_v2_pending_kind == B_V2_PENDING_CAPTURE ||
                           d->b_v2_pending_kind == B_V2_PENDING_DELAY))
    {
        uint32_t duration;
        if (num(&o, "duration_ms", 1u, 5000u, &duration))
        {
            d->deadline_us += (uint64_t)duration * UINT64_C(1000);
        }
    }
#endif
    tx(b, (unsigned)di, command);
}
void bridge_init(struct bridge *b, uint64_t boot, uint64_t now,
                 void (*send)(void *, unsigned, const char *, size_t), void *context)
{
    memset(b, 0, sizeof *b);
    b->boot_id = boot;
    b->start_us = now;
    b->uart_send = send;
    b->context = context;
}
void bridge_usb_feed(struct bridge *b, const uint8_t *p, size_t n, uint64_t now)
{
    size_t i;
    uint8_t *f;
    size_t len;
    b->usb_rx_bytes += n;
    b->last_usb_us = now;
    for (i = 0; i < n; ++i)
    {
        if (b->incoming_size >= sizeof b->incoming)
        {
            b->incoming_size = 0;
            ++b->framing_errors;
        }
        b->incoming[b->incoming_size++] = p[i];
        while (b->incoming_size >= 4 && memcmp(b->incoming, "D61!", 4) != 0)
        {
            memmove(b->incoming, b->incoming + 1, --b->incoming_size);
            ++b->framing_errors;
        }
        if (b->incoming_size < 20)
        {
            continue;
        }
        f = b->incoming;
        len = get16(f + 16);
        if (f[4] != 1 || f[5] != BRIDGE_REQUEST || get16(f + 6) || get16(f + 18) ||
            len > BRIDGE_MAX_PAYLOAD)
        {
            b->incoming_size = 0;
            ++b->framing_errors;
            continue;
        }
        if (b->incoming_size < len + 24)
        {
            continue;
        }
        if (get32(f + 20 + len) != bridge_crc32(f, 20 + len))
        {
            ++b->crc_errors;
            error(b, get32(f + 8), get32(f + 12), "crc");
        }
        else
        {
            request(b, f, len, now);
        }
        b->incoming_size = 0;
    }
}
static bool token_matches(const char *line, const char *token)
{
    const char *p = strstr(line, token);
    if (!p || (p != line && p[-1] != ' '))
    {
        return false;
    }
    p += strlen(token);
    return *p == ' ' || *p == '\r' || *p == '\n' || !*p;
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool connected_a_campaign_storage(const char *line, bool *known, bool *ram,
                                         bool *log_volatile)
{
    const char *marker = strstr(line, " storage=");
    const char *tail;
    static const char ram_marker[] = " storage=ram volatile=1";
    static const char flash_marker[] = " storage=flash volatile=0";
    static const char log_volatile_zero[] = " log_volatile=0";
    static const char log_volatile_one[] = " log_volatile=1";

    *known = false;
    *ram = false;
    *log_volatile = false;
    if (marker == NULL)
        return strstr(line, "storage=") == NULL && strstr(line, "volatile=") == NULL &&
               strstr(line, "log_volatile=") == NULL;
    if (strstr(marker + 1, " storage=") != NULL)
        return false;
    if (strncmp(marker, ram_marker, sizeof ram_marker - 1u) == 0)
    {
        tail = marker + sizeof ram_marker - 1u;
        *ram = true;
    }
    else if (strncmp(marker, flash_marker, sizeof flash_marker - 1u) == 0)
        tail = marker + sizeof flash_marker - 1u;
    else
        return false;
    if (strncmp(tail, log_volatile_one, sizeof log_volatile_one - 1u) == 0)
    {
        tail += sizeof log_volatile_one - 1u;
        *log_volatile = true;
    }
    else if (strncmp(tail, log_volatile_zero, sizeof log_volatile_zero - 1u) == 0)
        tail += sizeof log_volatile_zero - 1u;
    else
        return false;
    if (!((*tail == '\n' && tail[1] == '\0') ||
          (*tail == '\r' && tail[1] == '\n' && tail[2] == '\0')))
        return false;
    *known = true;
    return true;
}
#endif
static bool identity_matches(unsigned di, const char *line)
{
#if defined(PICO_V61_CONNECTED_LEGACY_A)
    return !strncmp(line, "OK ", 3) &&
           token_matches(line, di == BRIDGE_A ? "fw=dutbus" : "fw=monitor_v61") &&
           token_matches(line, di == BRIDGE_A ? "ver=3" : "ver=61");
#elif defined(PICO_V61_CONNECTED_V61_A)
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (di == BRIDGE_B)
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        if (!strncmp(line, "OK ", 3u) && token_matches(line, "fw=tboot") &&
            token_matches(line, "ver=1"))
        {
            return true;
        }
        return !strncmp(line, "OK ", 3u) && token_matches(line, "fw=tester") &&
               token_matches(line, "ver=3") && token_matches(line, "profile=dual_mode") &&
               token_matches(line, "acq=1") &&
               (token_matches(line, "ext=" CONNECTED_B_EXTENSION) ||
                token_matches(line, "ext=connected_b_v61"));
#else
        return !strncmp(line, "OK ", 3) && token_matches(line, "fw=tester") &&
               token_matches(line, "ver=3") && token_matches(line, "ext=" CONNECTED_B_EXTENSION) &&
               token_matches(line, "profile=dual_mode") && token_matches(line, "acq=1");
#endif
    }
#endif
    return !strncmp(line, "OK ", 3) &&
           token_matches(line, di == BRIDGE_A ? "fw=dutbus" : "fw=monitor_v61") &&
           token_matches(line, di == BRIDGE_A ? "ver=3" : "ver=61") &&
           (di != BRIDGE_A || (token_matches(line, "ext=" CONNECTED_A_EXTENSION) &&
                               token_matches(line, "profile=connected_hrtim")));
#else
    return !strncmp(line, "OK ", 3) &&
           token_matches(line, di == BRIDGE_A ? "fw=lab_v61" : "fw=monitor_v61") &&
           token_matches(line, "ver=61");
#endif
}
#if defined(PICO_V61_CONNECTED_V61_A)
static bool connected_ok(const char *line)
{
    return !strncmp(line, "OK ", 3u) || !strncmp(line, "OK\n", 3u) || !strncmp(line, "OK\r\n", 4u);
}
static bool connected_u32_token(const char *line, const char *key, uint32_t *value)
{
    const char *p = strstr(line, key);
    uint32_t result = 0u;
    unsigned digit;
    if (!p || (p != line && p[-1] != ' '))
    {
        return false;
    }
    p += strlen(key);
    if (*p < '0' || *p > '9')
    {
        return false;
    }
    do
    {
        digit = (unsigned)(*p++ - '0');
        if (result > (UINT32_MAX - digit) / 10u)
        {
            return false;
        }
        result = result * 10u + digit;
    } while (*p >= '0' && *p <= '9');
    if (*p != ' ' && *p != '\r' && *p != '\n' && *p != '\0')
    {
        return false;
    }
    while ((p = strstr(p, key)) != NULL)
    {
        if (p == line || p[-1] == ' ')
        {
            return false;
        }
        ++p;
    }
    *value = result;
    return true;
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool connected_i32_bounded_token(const char *line, const char *key, uint32_t maximum_abs,
                                        int32_t *value)
{
    const char *p = strstr(line, key);
    uint32_t magnitude = 0u;
    unsigned digit;
    bool negative = false;

    if (!p || (p != line && p[-1] != ' '))
        return false;
    p += strlen(key);
    if (*p == '-')
    {
        negative = true;
        ++p;
    }
    if (*p < '0' || *p > '9')
        return false;
    do
    {
        digit = (unsigned)(*p++ - '0');
        if (magnitude > (maximum_abs - digit) / 10u)
            return false;
        magnitude = magnitude * 10u + digit;
    } while (*p >= '0' && *p <= '9');
    if (*p != ' ' && *p != '\r' && *p != '\n' && *p != '\0')
        return false;
    while ((p = strstr(p, key)) != NULL)
    {
        if (p == line || p[-1] == ' ')
            return false;
        ++p;
    }
    *value = negative ? -(int32_t)magnitude : (int32_t)magnitude;
    return true;
}
static bool connected_i32_response_token(const char *line, const char *key, int32_t *value)
{
    return connected_i32_bounded_token(line, key, 7200u, value);
}
static bool dev_b_loader_record_identity(struct bridge_device *d, const char *line)
{
    uint32_t page_size, app, length;
    if (!identity_matches(BRIDGE_B, line))
    {
        return false;
    }
    if (token_matches(line, "fw=tboot"))
    {
        if (!connected_u32_token(line, "psz=", &page_size) ||
            (page_size != 2048u && page_size != 4096u) ||
            !connected_u32_token(line, "app=", &app) || app > 1u ||
            !connected_u32_token(line, "len=", &length) || length > BRIDGE_B_LOADER_APP_MAX - 8u)
        {
            return false;
        }
        d->b_loader_mode = B_LOADER_TBOOT;
        d->b_loader_page_size = page_size;
    }
    else if (token_matches(line, "ext=" CONNECTED_B_EXTENSION))
    {
        d->b_loader_mode = B_LOADER_APP_NEW;
    }
    else
    {
        d->b_loader_mode = B_LOADER_APP_OLD;
    }
    return true;
}
static bool dev_b_loader_set_baud(struct bridge *b, uint32_t baud)
{
    char answer[48];
    return b->local_op != NULL && (baud == 115200u || baud == 921600u) &&
           b->local_op(b->local_context, BRIDGE_LOCAL_B_BAUD, baud, 0u, answer, sizeof answer);
}
static uint32_t dev_b_loader_crc_update(uint32_t state, const uint8_t *bytes, size_t count)
{
    size_t i;
    unsigned bit;
    for (i = 0u; i < count; ++i)
    {
        state ^= bytes[i];
        for (bit = 0u; bit < 8u; ++bit)
        {
            state = (state >> 1u) ^ ((0u - (state & 1u)) & UINT32_C(0xedb88320));
        }
    }
    return state;
}
static int dev_b_loader_hex_nibble(char value)
{
    if (value >= '0' && value <= '9')
    {
        return value - '0';
    }
    if (value >= 'A' && value <= 'F')
    {
        return value - 'A' + 10;
    }
    return -1;
}
static bool dev_b_loader_command(struct bridge *b, struct bridge_device *d, const struct object *o,
                                 const char *op, char *command, size_t capacity, uint64_t now)
{
    uint32_t size, offset, expected_crc;
    const char *data = str(o, "data");
    size_t chars, count, i;
    if (!strcmp(op, "b_loader_identity") && o->n == 1u)
    {
        strcpy(command, "ID?\n");
        d->b_loader_pending_kind = B_LOADER_PENDING_IDENTITY;
        return true;
    }
    if (!strcmp(op, "b_loader_enter") && o->n == 1u)
    {
        if (d->b_loader_mode == B_LOADER_TBOOT)
        {
            strcpy(command, "ID?\n");
            d->b_loader_pending_kind = B_LOADER_PENDING_ENTER_ID;
            return true;
        }
        if (!d->running && !d->b_target_sim_active && !d->b_dac_program_running &&
            d->b_source_safe && now >= d->b_status_checked_us &&
            now - d->b_status_checked_us <= BRIDGE_A_STATUS_FRESH_US && dual_a_safe_for_b(b, now))
        {
            strcpy(command, "SOURCE_LEASE 0\n");
            d->b_loader_pending_kind = B_LOADER_PENDING_SOURCE_OFF;
            d->b_source_safe = false;
            return true;
        }
        return false;
    }
    if (d->b_loader_mode != B_LOADER_TBOOT)
    {
        return false;
    }
    if (!strcmp(op, "b_loader_erase") && o->n == 2u &&
        num(o, "size", 0x208u, BRIDGE_B_LOADER_APP_MAX - 8u, &size) && (size & 7u) == 0u &&
        dual_a_safe_for_b(b, now))
    {
        snprintf(command, capacity, "ERASE %u\n", (unsigned)size);
        d->b_loader_pending_size = size;
        d->b_loader_pending_kind = B_LOADER_PENDING_ERASE;
        return true;
    }
    if (!strcmp(op, "b_loader_write") && o->n == 3u && d->b_loader_image_size >= 0x208u &&
        dual_a_safe_for_b(b, now) &&
        num(o, "offset", d->b_loader_next_offset, d->b_loader_next_offset, &offset) &&
        (offset & 7u) == 0u && data != NULL)
    {
        chars = strlen(data);
        count = chars / 2u;
        if (chars == 0u || (chars & 1u) != 0u || count > BRIDGE_B_LOADER_CHUNK_MAX ||
            (count & 7u) != 0u || offset > d->b_loader_image_size ||
            count > d->b_loader_image_size - offset)
        {
            return false;
        }
        for (i = 0u; i < count; ++i)
        {
            int high = dev_b_loader_hex_nibble(data[i * 2u]);
            int low = dev_b_loader_hex_nibble(data[i * 2u + 1u]);
            if (high < 0 || low < 0)
            {
                return false;
            }
            d->b_loader_pending_data[i] = (uint8_t)(((unsigned)high << 4u) | (unsigned)low);
        }
        if (offset == 0u)
        {
            uint32_t stack, reset, payload_len, mark;
            if (count < 40u)
            {
                return false;
            }
            stack = get32(d->b_loader_pending_data);
            reset = get32(d->b_loader_pending_data + 4u);
            payload_len = get32(d->b_loader_pending_data + 32u);
            mark = get32(d->b_loader_pending_data + 36u);
            if (stack < 0x20000100u || stack > 0x20020000u || (stack & 3u) != 0u ||
                payload_len != d->b_loader_image_size - 8u || mark != UINT32_C(0x32545354) ||
                (reset & 1u) == 0u || reset < UINT32_C(0x08002000) ||
                reset >= UINT32_C(0x08002000) + payload_len)
            {
                return false;
            }
        }
        snprintf(command, capacity, "W %X %s\n", (unsigned)offset, data);
        d->b_loader_pending_offset = offset;
        d->b_loader_pending_size = (uint32_t)count;
        d->b_loader_pending_kind = B_LOADER_PENDING_WRITE;
        return true;
    }
    if (!strcmp(op, "b_loader_crc") && o->n == 3u && dual_a_safe_for_b(b, now) &&
        num(o, "size", d->b_loader_image_size, d->b_loader_image_size, &size) &&
        num(o, "crc", 0u, UINT32_MAX, &expected_crc) && d->b_loader_image_size >= 0x208u &&
        d->b_loader_next_offset == d->b_loader_image_size &&
        get32(d->b_loader_footer) == (d->b_loader_crc_payload ^ UINT32_MAX) &&
        get32(d->b_loader_footer + 4u) == UINT32_MAX &&
        expected_crc == (d->b_loader_crc_full ^ UINT32_MAX))
    {
        snprintf(command, capacity, "CRC %u\n", (unsigned)size);
        d->b_loader_pending_crc = expected_crc;
        d->b_loader_pending_kind = B_LOADER_PENDING_CRC;
        return true;
    }
    if (!strcmp(op, "b_loader_go") && o->n == 1u && d->b_loader_crc_verified &&
        dual_a_safe_for_b(b, now))
    {
        strcpy(command, "GO\n");
        d->b_loader_pending_kind = B_LOADER_PENDING_GO_ACK;
        return true;
    }
    return false;
}
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
static bool dual_v2_scope_data(const char *line, uint32_t count)
{
    const char *p = strstr(line, " d=");
    uint32_t i;
    if (!p)
    {
        return false;
    }
    p += 3;
    for (i = 0u; i < count * 3u; ++i)
    {
        if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'F')))
        {
            return false;
        }
        ++p;
    }
    return *p == '\n' || (*p == '\r' && p[1] == '\n');
}
static bool dual_v2_capture_data(const char *line, uint32_t count)
{
    const char *p = strstr(line, " d=");
    uint32_t pairs = 0u, colons = 0u;
    if (!p)
    {
        return false;
    }
    p += 3;
    while (*p && *p != '\r' && *p != '\n')
    {
        if (*p == ':')
        {
            ++colons;
        }
        else if (*p == ',')
        {
            ++pairs;
        }
        else if (*p < '0' || *p > '9')
        {
            return false;
        }
        ++p;
    }
    return colons == count && pairs + 1u == count;
}
#if defined(PICO_V67_CONNECTED_A)
static bool dual_v2_log_data(const char *line, uint32_t count)
{
    const char *p = strstr(line, " d=");
    uint32_t index;

    if (p == NULL)
    {
        return false;
    }
    p += 3;
    for (index = 0u; index < count * 4u; ++index)
    {
        if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'F')))
        {
            return false;
        }
        ++p;
    }
    return *p == '\n' || (*p == '\r' && p[1] == '\n');
}
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dual_v2_watch_reply(struct bridge_device *d, const char *line)
{
    uint32_t n, snap, minimum, mean, maximum, period_max, loss, fill;
    int32_t trigger_position;

    if (!connected_u32_token(line, "n=", &n) || n < 8u ||
        !connected_u32_token(line, "snap=", &snap) || snap == 0u || snap > 2048u || snap > n ||
        !connected_u32_token(line, "per_min=", &minimum) || minimum == 0u ||
        !connected_u32_token(line, "per_mean=", &mean) || mean < minimum ||
        !connected_u32_token(line, "per_max=", &maximum) || maximum < mean ||
        !connected_u32_token(line, "per_sd=", &loss) ||
        !connected_u32_token(line, "per_max_ns=", &loss))
    {
        return false;
    }
    period_max = maximum;
    if (!connected_u32_token(line, "hi_min=", &minimum) ||
        !connected_u32_token(line, "hi_mean=", &mean) || mean < minimum ||
        !connected_u32_token(line, "hi_max=", &maximum) || maximum < mean || maximum > period_max ||
        !connected_u32_token(line, "hi_sd=", &loss) ||
        !connected_u32_token(line, "hi_max_ns=", &loss) ||
        !connected_u32_token(line, "lo_min=", &minimum) ||
        !connected_u32_token(line, "lo_max=", &maximum) || maximum < minimum ||
        !connected_u32_token(line, "lo_max_ns=", &loss) ||
        !connected_u32_token(line, "miss=", &loss) || loss != 0u ||
        !connected_u32_token(line, "extra=", &loss) || loss != 0u ||
        !connected_u32_token(line, "ovf=", &loss) || loss != 0u ||
        !connected_u32_token(line, "gaps=", &loss) || loss != 0u ||
        !connected_i32_response_token(line, "tpos=", &trigger_position) || trigger_position < -1 ||
        (trigger_position >= 0 && (uint32_t)trigger_position >= snap) ||
        !connected_u32_token(line, "fill=", &fill) || fill > 8192u)
    {
        return false;
    }
    d->b_v2_capture_samples = snap;
    d->b_v2_watch_active = false;
    return true;
}
#endif
static bool dual_v2_reply(struct bridge_device *d, const char *line)
{
    uint32_t a = 0u, c = 0u, e = 0u;
    if (d->b_v2_pending_kind == B_V2_PENDING_NONE)
    {
        return true;
    }
    if (!strncmp(line, "ERR ", 4u) || !strncmp(line, "ERR\n", 4u))
    {
        return true;
    }
    if (!connected_ok(line))
    {
        return false;
    }
    switch (d->b_v2_pending_kind)
    {
        case B_V2_PENDING_ADC:
            return connected_u32_token(line, "min=", &a) &&
                   connected_u32_token(line, "mean=", &c) &&
                   connected_u32_token(line, "max=", &e) && a <= c && c <= e &&
                   connected_u32_token(line, "p1=", &a) && connected_u32_token(line, "p99=", &e) &&
                   a <= e;
        case B_V2_PENDING_METER:
            return connected_u32_token(line, "f_mHz=", &a) &&
                   connected_u32_token(line, "duty_ppm=", &c) && c <= 1000000u &&
                   connected_u32_token(line, "edges=", &e);
        case B_V2_PENDING_CAPTURE:
        case B_V2_PENDING_DELAY:
            if (!connected_u32_token(line, "n=", &a) || !connected_u32_token(line, "snap=", &c) ||
                c > 2048u || !connected_u32_token(line, "per_mean=", &e) ||
                (d->b_v2_pending_kind == B_V2_PENDING_DELAY &&
                 !connected_u32_token(line, "dly_mean=", &e)))
            {
                return false;
            }
            d->b_v2_capture_samples = c;
            return true;
        case B_V2_PENDING_SCOPE:
            if (!connected_u32_token(line, "n=", &a) || a > d->b_v2_pending_count ||
                !connected_u32_token(line, "dt_ps=", &c) || c == 0u ||
                !connected_u32_token(line, "vdda=", &e))
            {
                return false;
            }
            d->b_v2_scope_samples = a;
            return true;
        case B_V2_PENDING_SCOPE_DUMP:
            return dual_v2_scope_data(line, d->b_v2_pending_count);
        case B_V2_PENDING_CAPTURE_DUMP:
            return dual_v2_capture_data(line, d->b_v2_pending_count);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        case B_V2_PENDING_WATCH_START:
            if (!token_matches(line, "watch=1"))
            {
                return false;
            }
            d->b_v2_watch_active = true;
            return true;
        case B_V2_PENDING_WATCH_FINISH:
            return dual_v2_watch_reply(d, line);
        case B_V2_PENDING_WATCH_STOP:
            if (!token_matches(line, "watch=0"))
            {
                return false;
            }
            d->b_v2_watch_active = false;
            d->b_v2_capture_samples = 0u;
            return true;
#endif
        case B_V2_PENDING_INFO:
            return token_matches(line, "fw=tester") && token_matches(line, "ver=3") &&
                   connected_u32_token(line, "image=", &a) &&
                   connected_u32_token(line, "boots=", &c) && strstr(line, " crc=") != NULL;
        case B_V2_PENDING_CRC:
            return connected_u32_token(line, "len=", &a) &&
                   (token_matches(line, "same=0") || token_matches(line, "same=1")) &&
                   strstr(line, " crc=") != NULL;
        case B_V2_PENDING_TEMP:
            return strstr(line, " temp_c10=") != NULL && connected_u32_token(line, "vdda=", &a);
        case B_V2_PENDING_COUNTERS:
            return connected_u32_token(line, "up=", &a) && connected_u32_token(line, "cmds=", &c) &&
                   connected_u32_token(line, "errs=", &e);
        case B_V2_PENDING_EVENTS:
            return connected_u32_token(line, "total=", &a) &&
                   connected_u32_token(line, "kept=", &c) && c <= 64u &&
                   connected_u32_token(line, "first=", &e) && strstr(line, " d=") != NULL;
        case B_V2_PENDING_SELFTEST:
            return (token_matches(line, "pass=0") || token_matches(line, "pass=1")) &&
                   connected_u32_token(line, "fails=", &a) &&
                   connected_u32_token(line, "vdda=", &c);
#if defined(PICO_V67_CONNECTED_A)
        case B_V2_PENDING_LOG_START:
            return token_matches(line, "log=DUTY") && connected_u32_token(line, "n=", &a) &&
                   a == d->b_v2_log_total && connected_u32_token(line, "every=", &c) &&
                   c == d->b_v2_log_interval_ms && connected_u32_token(line, "vdda=", &e);
        case B_V2_PENDING_LOG_STATUS:
            if (!token_matches(line, "kind=DUTY") || !strstr(line, " n=") ||
                !connected_u32_token(strstr(line, " n=") + 1, "n=", &a) || a != d->b_v2_log_total ||
                !connected_u32_token(line, "got=", &c) || c > a ||
                !connected_u32_token(line, "every=", &e) || e != d->b_v2_log_interval_ms ||
                (!token_matches(line, "on=0") && !token_matches(line, "on=1")) ||
                !connected_u32_token(line, "ovr=", &e) ||
                !connected_u32_token(line, "first_ms=", &a))
            {
                return false;
            }
            d->b_v2_log_got = c;
            return true;
        case B_V2_PENDING_LOG_DUMP:
            return dual_v2_log_data(line, d->b_v2_pending_count);
        case B_V2_PENDING_LOG_STOP:
            if (!connected_u32_token(line, "got=", &a) || a > d->b_v2_log_total)
            {
                return false;
            }
            d->b_v2_log_got = a;
            return true;
#endif
        case B_V2_PENDING_NONE:
        default:
            return false;
    }
}
#endif
static bool connected_b_record(struct bridge *b, const char *line, uint64_t now)
{
    uint32_t capture, sequence, channel, tick, raw, reference, bits, samples;
    if (!b->b_start_confirmed || !connected_u32_token(line, "capture=", &capture) ||
        !connected_u32_token(line, "seq=", &sequence) ||
        !connected_u32_token(line, "channel=", &channel) ||
        !connected_u32_token(line, "tick_us=", &tick) || !connected_u32_token(line, "raw=", &raw) ||
        !connected_u32_token(line, "ref=", &reference) ||
        !connected_u32_token(line, "bits=", &bits) ||
        !connected_u32_token(line, "samples=", &samples) || capture != b->b_capture_id ||
        sequence != b->b_expected_seq || channel > 2u ||
        (b->devices[BRIDGE_B].b_mask & (1u << channel)) == 0u || raw > 4095u || reference > 4095u ||
        bits > 2u || samples != b->devices[BRIDGE_B].b_samples)
    {
        return false;
    }
    (void)tick;
    ++b->b_expected_seq;
    b->b_last_good_us = now;
    b->b_good_since_start = true;
    return true;
}
static bool connected_profile_reply(struct bridge_device *d, const char *line)
{
    uint32_t per = 0u, lo = 0u, hi = 0u, code = 0u, cmp = 0u, crc = 0u;
    uint32_t duration = 0u, lease = 0u;
    bool program;
    if (d->a_pending_kind == A_PENDING_PROFILE_CLEAR)
    {
        if (strcmp(line, "OK\n") != 0 && strcmp(line, "OK\r\n") != 0)
        {
            return false;
        }
        d->a_preset_mode = 0u;
        d->a_preset_confirmed = false;
        d->a_preset_readback = false;
        return true;
    }
    if (!connected_ok(line) || !token_matches(line, "profile=connected_hrtim") ||
        !token_matches(line, "output_unit=duty_code_12bit"))
    {
        return false;
    }
    if (d->a_pending_kind == A_PENDING_PROFILE && token_matches(line, "ready=0") &&
        (token_matches(line, "mode=NONE") || token_matches(line, "mode=HRPWM") ||
         token_matches(line, "mode=PROGRAM")) &&
        token_matches(line, "armed=0") && token_matches(line, "out=0") &&
        token_matches(line, "unwired=0") && connected_u32_token(line, "lease_ms=", &lease) &&
        lease == 0u)
    {
        d->a_preset_mode = 0u;
        d->a_preset_confirmed = false;
        d->a_preset_readback = false;
        return true;
    }
    program = d->a_preset_mode == 2u;
    if (d->a_preset_mode == 0u || !token_matches(line, program ? "mode=PROGRAM" : "mode=HRPWM") ||
        !connected_u32_token(line, "per=", &per) || per != d->a_period_counts ||
        !connected_u32_token(line, "lo=", &lo) || lo != d->a_min_counts ||
        !connected_u32_token(line, "hi=", &hi) || hi != d->a_max_counts ||
        !connected_u32_token(line, "lease_ms=", &lease))
    {
        return false;
    }
    if (program)
    {
        if (!connected_u32_token(line, "crc=", &crc) || crc != d->a_program_crc ||
            !connected_u32_token(line, "duration_ms=", &duration) ||
            duration != d->a_program_duration_ms)
        {
            return false;
        }
    }
    else if (!connected_u32_token(line, "code=", &code) || code != d->a_preset_code ||
             !connected_u32_token(line, "cmp=", &cmp) || cmp != (code * per + 2047u) / 4095u)
    {
        return false;
    }
    if (d->a_pending_kind == A_PENDING_PRESET_PLAY)
    {
        if (token_matches(line, "ready=1") && token_matches(line, "armed=1") &&
            token_matches(line, "out=1") && token_matches(line, "unwired=1") &&
            lease == d->a_pending_lease_ms &&
            (!program || (token_matches(line, "running=1") && token_matches(line, "complete=0") &&
                          token_matches(line, "cancelled=0"))))
        {
            return true;
        }
        if (program && token_matches(line, "ready=1") && token_matches(line, "running=0") &&
            token_matches(line, "complete=1") && token_matches(line, "cancelled=0") &&
            token_matches(line, "armed=0") && token_matches(line, "out=0") &&
            token_matches(line, "unwired=0") && lease == 0u)
        {
            d->running = false;
            d->a_output_mode = 0u;
            d->a_output_unwired = false;
            return true;
        }
        return false;
    }
    if (!token_matches(line, "ready=1") || !token_matches(line, "armed=0") ||
        !token_matches(line, "out=0") || !token_matches(line, "unwired=0") || lease != 0u ||
        (program && !token_matches(line, "running=0")))
    {
        return false;
    }
    d->a_preset_confirmed = true;
    if (d->a_pending_kind == A_PENDING_PROFILE)
    {
        d->a_preset_readback = true;
    }
    return true;
}
#if defined(PICO_V61_CONNECTED_DUAL_B)
static bool dual_b_dac_reply(struct bridge_device *d, const char *line, uint64_t now)
{
    uint32_t bank = 0u, index = 0u, value = 0u, crc = 0u, duration = 0u;
    uint32_t segments = 0u, lease = 0u;
    if (d->b_dac_pending_kind == B_DAC_PENDING_NONE)
    {
        return true;
    }
    if (!connected_ok(line))
    {
        return false;
    }
    switch (d->b_dac_pending_kind)
    {
        case B_DAC_PENDING_STATUS:
            d->b_source_safe = token_matches(line, "out=Z") && token_matches(line, "dacs=-1") &&
                               token_matches(line, "dacg=-1") && token_matches(line, "drive=0") &&
                               token_matches(line, "passive=1") &&
                               token_matches(line, "acq_busy=0");
            d->b_status_checked_us = d->b_source_safe ? now : 0u;
#if defined(PICO_V62_CONNECTED_A)
#if defined(PICO_V78_CONNECTED_A)
            /* The V7.8 fixture intentionally drives Board A's SENSE input
               from Board B's DAC while B supplies the PWM-IN source. */
            d->b_gpu_on = token_matches(line, "out=1") && token_matches(line, "drive=1") &&
                          token_matches(line, "passive=0") &&
                          token_matches(line, "source_lease_active=1") &&
                          token_matches(line, "acq_busy=0") && token_matches(line, "dacg=-1") &&
                          (token_matches(line, "dacs=-1") ||
                           (connected_u32_token(line, "dacs=", &value) && value <= 3300u));
#else
            d->b_gpu_on = token_matches(line, "out=1") && token_matches(line, "drive=1") &&
                          token_matches(line, "passive=0") &&
                          token_matches(line, "source_lease_active=1") &&
                          token_matches(line, "acq_busy=0") && token_matches(line, "dacs=-1") &&
                          token_matches(line, "dacg=-1");
#endif
            d->b_gpu_checked_us = d->b_gpu_on ? now : 0u;
#endif
            return true;
        case B_DAC_PENDING_TABLE_BEGIN:
            return token_matches(line, "dac_s_table=begin") &&
                   connected_u32_token(line, "bank=", &bank) &&
                   connected_u32_token(line, "points=", &value) && bank == d->b_dac_pending_bank &&
                   value == d->a_table_length[bank];
        case B_DAC_PENDING_TABLE_SET:
            return token_matches(line, "dac_s_table=set") &&
                   connected_u32_token(line, "bank=", &bank) &&
                   connected_u32_token(line, "index=", &index) &&
                   connected_u32_token(line, "code=", &value) && bank == d->b_dac_pending_bank &&
                   index == d->b_dac_pending_index && value == d->b_dac_pending_value;
        case B_DAC_PENDING_TABLE_COMMIT:
            return token_matches(line, "dac_s_table=committed") &&
                   connected_u32_token(line, "bank=", &bank) &&
                   connected_u32_token(line, "crc=", &crc) && bank == d->b_dac_pending_bank &&
                   crc == d->a_table_crc[bank];
        case B_DAC_PENDING_PROGRAM_BEGIN:
            return token_matches(line, "dac_s_program=begin") &&
                   connected_u32_token(line, "count=", &segments) && segments == d->a_segment_count;
        case B_DAC_PENDING_PROGRAM_SEGMENT:
            return token_matches(line, "dac_s_program=segment") &&
                   connected_u32_token(line, "index=", &index) && index == d->b_dac_pending_index;
        case B_DAC_PENDING_PROGRAM_COMMIT:
        case B_DAC_PENDING_PROGRAM_READBACK:
        case B_DAC_PENDING_PROGRAM_RUN:
            if (!token_matches(line, "profile=connected_b_dac_s") ||
                !token_matches(line, "output_unit=dac_code_12bit"))
            {
                return false;
            }
            if (d->b_dac_pending_kind == B_DAC_PENDING_PROGRAM_READBACK &&
                !d->b_dac_program_ready && token_matches(line, "ready=0") &&
                token_matches(line, "running=0") && token_matches(line, "out=0"))
            {
                d->b_dac_program_readback = false;
                return true;
            }
            if (!token_matches(line, "ready=1") || !connected_u32_token(line, "crc=", &crc) ||
                crc != d->a_program_crc || !connected_u32_token(line, "duration_ms=", &duration) ||
                duration != d->a_program_duration_ms ||
                !connected_u32_token(line, "segments=", &segments) ||
                segments != d->a_segment_count)
            {
                return false;
            }
            if (d->b_dac_pending_kind == B_DAC_PENDING_PROGRAM_COMMIT)
            {
                if (!token_matches(line, "running=0") || !token_matches(line, "out=0") ||
                    !token_matches(line, "source_lease_active=0"))
                {
                    return false;
                }
                d->b_dac_program_ready = true;
                d->b_dac_program_readback = false;
                return true;
            }
            if (d->b_dac_pending_kind == B_DAC_PENDING_PROGRAM_READBACK)
            {
                if (token_matches(line, "running=1"))
                {
                    return d->b_dac_program_running && token_matches(line, "out=1") &&
                           token_matches(line, "source_lease_active=1");
                }
                if (!token_matches(line, "running=0") || !token_matches(line, "out=0"))
                {
                    return false;
                }
                d->b_dac_program_running = false;
                d->b_source_lease_active = false;
                d->b_dac_program_readback = true;
                return true;
            }
            if (!connected_u32_token(line, "source_lease_ms=", &lease) ||
                lease != d->b_dac_pending_lease_ms)
            {
                return false;
            }
            if (token_matches(line, "running=1") && token_matches(line, "out=1") &&
                token_matches(line, "source_lease_active=1"))
            {
                d->b_dac_program_running = true;
                d->b_source_lease_active = true;
                d->b_source_lease_until_us = now + (uint64_t)lease * UINT64_C(1000);
                return true;
            }
            if (token_matches(line, "running=0") && token_matches(line, "complete=1") &&
                token_matches(line, "cancelled=0") && token_matches(line, "out=0") &&
                token_matches(line, "source_lease_active=0"))
            {
                d->b_dac_program_running = false;
                d->b_source_lease_active = false;
                return true;
            }
            return false;
        case B_DAC_PENDING_PROGRAM_STOP:
            if (!token_matches(line, "dac_s_program=stopped") ||
                !token_matches(line, "running=0") || !token_matches(line, "out=0") ||
                !token_matches(line, "dac_s_mv=-1") ||
                !token_matches(line, "source_lease_active=0"))
            {
                return false;
            }
            d->b_dac_program_running = false;
            d->b_source_lease_active = false;
            d->b_dac_program_ready = false;
            d->b_dac_program_readback = false;
            return true;
        case B_DAC_PENDING_NONE:
        default:
            return false;
    }
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool dev_b_target_reply(struct bridge_device *d, const char *line, uint64_t now)
{
    uint32_t configured, active, result, attempts, periods, matched, loss, lease;
    if (d->b_target_sim_pending_kind == B_TARGET_PENDING_NONE)
    {
        return true;
    }
    if (d->b_target_sim_pending_kind == B_TARGET_PENDING_ATTEMPT)
    {
        uint32_t index, count, per_min, per_max, per_sum, hi_min, hi_max, hi_sum;

        return connected_ok(line) && token_matches(line, "mode=line_to_sense_target_emulator") &&
               connected_u32_token(line, "index=", &index) &&
               index == d->b_target_sim_pending_index &&
               connected_u32_token(line, "count=", &count) && count >= 1u && count <= 1024u &&
               connected_u32_token(line, "per_min=", &per_min) && per_min >= 8u &&
               connected_u32_token(line, "per_max=", &per_max) && per_max <= 4095u &&
               per_min <= per_max && connected_u32_token(line, "per_sum=", &per_sum) &&
               per_sum >= per_min * count && per_sum <= per_max * count &&
               connected_u32_token(line, "hi_min=", &hi_min) && hi_min >= 1u &&
               connected_u32_token(line, "hi_max=", &hi_max) && hi_max <= 2046u &&
               hi_min <= hi_max && hi_max < per_min &&
               connected_u32_token(line, "hi_sum=", &hi_sum) && hi_sum >= hi_min * count &&
               hi_sum <= hi_max * count;
    }
    if (!connected_ok(line) || !token_matches(line, "mode=line_to_sense_target_emulator") ||
        !connected_u32_token(line, "configured=", &configured) || configured > 1u ||
        !connected_u32_token(line, "active=", &active) || active > 1u ||
        !connected_u32_token(line, "result=", &result) || result > 5u ||
        !connected_u32_token(line, "attempts=", &attempts) || attempts > 64u ||
        !connected_u32_token(line, "periods=", &periods) ||
        !connected_u32_token(line, "matched=", &matched) || matched > 1u ||
        !connected_u32_token(line, "loss=", &loss) ||
        !connected_u32_token(line, "lease_left_ms=", &lease) || lease > 30000u)
    {
        return false;
    }
    if (d->b_target_sim_pending_kind == B_TARGET_PENDING_CONFIG)
    {
        if (configured != 1u || active != 0u || result != 0u ||
            !token_matches(line, "dac_s_mv=-1") || lease != 0u)
        {
            return false;
        }
    }
    else if (d->b_target_sim_pending_kind == B_TARGET_PENDING_RUN)
    {
        uint32_t dac_mv;
        if (configured != 1u || active != 1u || result != 1u || lease == 0u ||
            lease > d->b_target_sim_pending_lease_ms ||
            !connected_u32_token(line, "dac_s_mv=", &dac_mv) ||
            dac_mv != d->b_target_sim_baseline_mv)
        {
            return false;
        }
    }
    else if (d->b_target_sim_pending_kind == B_TARGET_PENDING_STOP)
    {
        if (active != 0u || lease != 0u || !token_matches(line, "dac_s_mv=-1"))
        {
            return false;
        }
    }
    else if (active != 0u && (configured != 1u || lease == 0u))
    {
        return false;
    }
    d->b_target_sim_configured = configured != 0u;
    d->b_target_sim_active = active != 0u;
    if (active != 0u)
    {
        d->b_source_lease_active = true;
        d->b_source_lease_until_us = now + (uint64_t)lease * UINT64_C(1000);
        d->b_source_safe = false;
    }
    else if (d->b_target_sim_pending_kind == B_TARGET_PENDING_STOP ||
             d->b_target_sim_pending_kind == B_TARGET_PENDING_STATUS)
    {
        d->b_source_lease_active = false;
        d->b_source_safe = false;
    }
    return true;
}
/* Return 0 while a two-baud transition is still awaiting its final ID?,
   1 after a validated reply, and -1 for any unexpected loader response. */
static int dev_b_loader_reply(struct bridge *b, struct bridge_device *d, const char *line,
                              uint64_t now)
{
    uint32_t value, expected_pages;
    uint32_t index;
    if (d->b_loader_pending_kind == B_LOADER_PENDING_NONE)
    {
        return 1;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_SOURCE_OFF)
    {
        if (!connected_ok(line) || !connected_u32_token(line, "source_lease_ms=", &value) ||
            value != 0u || !token_matches(line, "source_lease_active=0"))
        {
            return -1;
        }
        d->b_source_lease_active = false;
        d->b_target_sim_active = false;
        d->b_dac_program_running = false;
        d->b_loader_pending_kind = B_LOADER_PENDING_BOOT_ACK;
        d->deadline_us = now + BRIDGE_TIMEOUT_US;
        tx(b, BRIDGE_B, "BOOT\n");
        return 0;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_BOOT_ACK)
    {
        if (!connected_ok(line) || !token_matches(line, "boot=1") ||
            !dev_b_loader_set_baud(b, 115200u))
        {
            return -1;
        }
        d->b_loader_probe_115200 = true;
        d->b_loader_pending_kind = B_LOADER_PENDING_ENTER_DELAY;
        d->b_loader_delay_until_us = now + UINT64_C(100000);
        d->deadline_us = now + BRIDGE_TIMEOUT_US;
        return 0;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_ENTER_ID)
    {
        return dev_b_loader_record_identity(d, line) && d->b_loader_mode == B_LOADER_TBOOT ? 1 : -1;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_IDENTITY)
    {
        return dev_b_loader_record_identity(d, line) ? 1 : -1;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_ERASE)
    {
        expected_pages =
            (d->b_loader_pending_size + 8u + d->b_loader_page_size - 1u) / d->b_loader_page_size;
        if (!connected_ok(line) || !connected_u32_token(line, "pages=", &value) ||
            value != expected_pages)
        {
            return -1;
        }
        d->b_loader_image_size = d->b_loader_pending_size;
        d->b_loader_next_offset = 0u;
        d->b_loader_crc_full = UINT32_MAX;
        d->b_loader_crc_payload = UINT32_MAX;
        d->b_loader_crc_verified = false;
        memset(d->b_loader_footer, 0, sizeof d->b_loader_footer);
        return 1;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_WRITE)
    {
        if (!connected_ok(line) || !connected_u32_token(line, "n=", &value) ||
            value != d->b_loader_pending_size)
        {
            return -1;
        }
        d->b_loader_crc_full = dev_b_loader_crc_update(
            d->b_loader_crc_full, d->b_loader_pending_data, d->b_loader_pending_size);
        for (index = 0u; index < d->b_loader_pending_size; ++index)
        {
            uint32_t absolute = d->b_loader_pending_offset + index;
            if (absolute < d->b_loader_image_size - 8u)
            {
                d->b_loader_crc_payload = dev_b_loader_crc_update(
                    d->b_loader_crc_payload, d->b_loader_pending_data + index, 1u);
            }
            else
            {
                d->b_loader_footer[absolute - (d->b_loader_image_size - 8u)] =
                    d->b_loader_pending_data[index];
            }
        }
        d->b_loader_next_offset += d->b_loader_pending_size;
        d->b_loader_crc_verified = false;
        return 1;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_CRC)
    {
        if (!connected_ok(line) || !connected_u32_token(line, "crc=", &value) ||
            value != d->b_loader_pending_crc)
        {
            return -1;
        }
        d->b_loader_crc_verified = true;
        return 1;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_GO_ACK)
    {
        if (!connected_ok(line) || !token_matches(line, "go=1") ||
            !dev_b_loader_set_baud(b, 921600u))
        {
            return -1;
        }
        d->b_loader_probe_115200 = false;
        d->b_loader_pending_kind = B_LOADER_PENDING_GO_DELAY;
        d->b_loader_delay_until_us = now + UINT64_C(100000);
        d->deadline_us = now + BRIDGE_TIMEOUT_US;
        return 0;
    }
    if (d->b_loader_pending_kind == B_LOADER_PENDING_GO_ID)
    {
        if (!dev_b_loader_record_identity(d, line) || d->b_loader_mode != B_LOADER_APP_NEW)
        {
            return -1;
        }
        d->b_loader_crc_verified = false;
        d->b_loader_image_size = 0u;
        return 1;
    }
    return -1;
}
#endif
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
enum connected_diag_state
{
    CONNECTED_DIAG_EMPTY,
    CONNECTED_DIAG_READY,
    CONNECTED_DIAG_RUNNING,
    CONNECTED_DIAG_COMPLETE,
    CONNECTED_DIAG_CANCELLED,
    CONNECTED_DIAG_STALE,
    CONNECTED_DIAG_UNAVAILABLE
};
static bool connected_diag_state_token(const char *line, uint8_t *state)
{
    static const char *const names[] = {"empty",     "ready", "running",    "complete",
                                        "cancelled", "stale", "unavailable"};
    const char *first = strstr(line, "state=");
    unsigned index;
    if (!first || (first != line && first[-1] != ' ') || strstr(first + 1, " state="))
        return false;
    for (index = 0u; index < sizeof names / sizeof names[0]; ++index)
    {
        char token[24];
        snprintf(token, sizeof token, "state=%s", names[index]);
        if (token_matches(line, token))
        {
            *state = (uint8_t)index;
            return true;
        }
    }
    return false;
}
static bool connected_diag_decimal(const char **cursor, char delimiter, uint32_t max,
                                   uint32_t *value)
{
    const char *p = *cursor;
    uint32_t result = 0u;
    unsigned digit;
    if (*p < '0' || *p > '9')
        return false;
    do
    {
        digit = (unsigned)(*p++ - '0');
        if (digit > max || result > (max - digit) / 10u)
            return false;
        result = result * 10u + digit;
    } while (*p >= '0' && *p <= '9');
    if (*p != delimiter)
        return false;
    *cursor = p + 1;
    *value = result;
    return true;
}
static bool connected_diag_page_samples(struct bridge_device *d, const char *line, uint32_t first,
                                        uint32_t count)
{
    const char *p = strstr(line, " d=");
    uint32_t i;
    if (!p || strstr(p + 1, " d="))
        return false;
    p += 3;
    for (i = 0u; i < count; ++i)
    {
        uint32_t code, tick;
        if (!connected_diag_decimal(&p, ':', 4095u, &code) ||
            !connected_diag_decimal(&p, i + 1u == count ? '\n' : ',', UINT32_MAX, &tick))
            return false;
        if (first + i > 0u)
        {
            uint32_t elapsed = tick - d->a_diag_tick_ms[first + i - 1u];
            if (elapsed < d->a_diag_interval_ms - 1u || elapsed > d->a_diag_interval_ms + 1u)
                return false;
        }
        d->a_diag_code[first + i] = (uint16_t)code;
        d->a_diag_tick_ms[first + i] = tick;
    }
    return *p == '\0';
}
static uint32_t connected_diag_crc(const struct bridge_device *d)
{
    uint8_t bytes[4u + 7u * 4u + 32u * 8u];
    uint32_t i;
    size_t pos = 0u;
    memcpy(bytes, "FAD1", 4u);
    pos += 4u;
    put32(bytes + pos, d->a_diag_id);
    pos += 4u;
    put32(bytes + pos, d->a_diag_interval_ms);
    pos += 4u;
    put32(bytes + pos, d->a_diag_expected);
    pos += 4u;
    put32(bytes + pos, d->a_diag_low_code);
    pos += 4u;
    put32(bytes + pos, d->a_diag_high_code);
    pos += 4u;
    put32(bytes + pos, d->a_diag_count);
    pos += 4u;
    put32(bytes + pos, d->a_diag_state);
    pos += 4u;
    for (i = 0u; i < d->a_diag_count; ++i)
    {
        put16(bytes + pos, (uint16_t)i);
        pos += 2u;
        put16(bytes + pos, d->a_diag_code[i]);
        pos += 2u;
        put32(bytes + pos, d->a_diag_tick_ms[i]);
        pos += 4u;
    }
    return bridge_crc32(bytes, pos);
}
static bool connected_diag_reply(struct bridge_device *d, const char *line)
{
    uint32_t id, interval, expected, low, high, count, crc, below, above;
    uint32_t configured, armed, output, page, first, n, total;
    uint8_t state;
    if (!token_matches(line, d->a_pending_kind == A_PENDING_DIAG_CONFIG   ? "diag=cfg"
                             : d->a_pending_kind == A_PENDING_DIAG_START  ? "diag=start"
                             : d->a_pending_kind == A_PENDING_DIAG_STATUS ? "diag=status"
                             : d->a_pending_kind == A_PENDING_DIAG_PAGE   ? "diag=page"
                                                                          : "diag=cancel"))
        return false;
    if (d->a_pending_kind == A_PENDING_DIAG_CONFIG)
    {
        if (!token_matches(line, "channel=SENSE") ||
            !connected_u32_token(line, "interval_ms=", &interval) ||
            !connected_u32_token(line, "expected=", &expected) ||
            !connected_u32_token(line, "low_code=", &low) ||
            !connected_u32_token(line, "high_code=", &high) || interval != d->a_diag_interval_ms ||
            expected != d->a_diag_expected || low != d->a_diag_low_code ||
            high != d->a_diag_high_code)
            return false;
        d->a_diag_id = 0u;
        d->a_diag_count = 0u;
        d->a_diag_crc = 0u;
        d->a_diag_state = CONNECTED_DIAG_READY;
        d->a_diag_configured = true;
        d->a_diag_running = false;
        d->a_diag_terminal = false;
        d->a_diag_counts_valid = false;
        return true;
    }
    if (d->a_pending_kind == A_PENDING_DIAG_START)
    {
        if (!connected_u32_token(line, "id=", &id) || id == 0u ||
            !connected_diag_state_token(line, &state) || state != CONNECTED_DIAG_RUNNING ||
            !connected_u32_token(line, "count=", &count) || count != 0u ||
            !connected_u32_token(line, "expected=", &expected) ||
            !connected_u32_token(line, "interval_ms=", &interval) ||
            !connected_u32_token(line, "low_code=", &low) ||
            !connected_u32_token(line, "high_code=", &high) ||
            !connected_u32_token(line, "crc=", &crc) || crc != 0u ||
            expected != d->a_diag_expected || interval != d->a_diag_interval_ms ||
            low != d->a_diag_low_code || high != d->a_diag_high_code)
            return false;
        d->a_diag_id = id;
        d->a_diag_count = 0u;
        d->a_diag_crc = 0u;
        d->a_diag_state = state;
        d->a_diag_running = true;
        d->a_diag_terminal = false;
        d->a_diag_counts_valid = false;
        return true;
    }
    if (d->a_pending_kind == A_PENDING_DIAG_STATUS)
    {
        if (!connected_u32_token(line, "configured=", &configured) || configured > 1u ||
            !connected_u32_token(line, "id=", &id) || !connected_diag_state_token(line, &state) ||
            !connected_u32_token(line, "count=", &count) || count > 32u ||
            !connected_u32_token(line, "expected=", &expected) ||
            !connected_u32_token(line, "interval_ms=", &interval) ||
            !connected_u32_token(line, "low_code=", &low) ||
            !connected_u32_token(line, "high_code=", &high) ||
            !connected_u32_token(line, "below=", &below) ||
            !connected_u32_token(line, "above=", &above) ||
            !connected_u32_token(line, "crc=", &crc) ||
            !connected_u32_token(line, "armed=", &armed) || armed != 0u ||
            !connected_u32_token(line, "out=", &output) || output != 0u || below > count ||
            above > count || below > count - above)
            return false;
        if (configured == 0u)
        {
            if (state != CONNECTED_DIAG_EMPTY || id != 0u || count != 0u || expected != 0u ||
                interval != 0u || low != 0u || high != 0u || below != 0u || above != 0u ||
                crc != 0u || d->a_diag_running)
                return false;
        }
        else if (interval < 10u || interval > 100u || expected < 2u || expected > 32u ||
                 low > high || high > 4095u || count > expected ||
                 (state == CONNECTED_DIAG_EMPTY) ||
                 (state == CONNECTED_DIAG_READY && count != 0u) ||
                 (state == CONNECTED_DIAG_COMPLETE && count != expected) ||
                 (state >= CONNECTED_DIAG_RUNNING && id == 0u) ||
                 (d->a_diag_running && (id != d->a_diag_id || state < CONNECTED_DIAG_RUNNING)) ||
                 (d->a_diag_terminal && state == CONNECTED_DIAG_RUNNING))
            return false;
        if (d->a_diag_configured && (configured == 0u || interval != d->a_diag_interval_ms ||
                                     expected != d->a_diag_expected || low != d->a_diag_low_code ||
                                     high != d->a_diag_high_code))
            return false;
        d->a_diag_id = id;
        d->a_diag_interval_ms = interval;
        d->a_diag_expected = expected;
        d->a_diag_low_code = low;
        d->a_diag_high_code = high;
        d->a_diag_count = count;
        d->a_diag_crc = crc;
        d->a_diag_below = below;
        d->a_diag_above = above;
        d->a_diag_state = state;
        d->a_diag_configured = configured != 0u;
        d->a_diag_running = state == CONNECTED_DIAG_RUNNING;
        d->a_diag_terminal = state >= CONNECTED_DIAG_COMPLETE;
        d->a_diag_counts_valid = true;
        d->a_diag_next_page = 0u;
        if (d->a_diag_terminal && count == 0u && connected_diag_crc(d) != crc)
            return false;
        return true;
    }
    if (d->a_pending_kind == A_PENDING_DIAG_CANCEL)
    {
        if (!connected_u32_token(line, "id=", &id) || id != d->a_diag_id ||
            !connected_diag_state_token(line, &state) || state != CONNECTED_DIAG_CANCELLED ||
            !connected_u32_token(line, "count=", &count) || count > d->a_diag_expected ||
            !connected_u32_token(line, "crc=", &crc))
            return false;
        d->a_diag_count = count;
        d->a_diag_crc = crc;
        d->a_diag_state = state;
        d->a_diag_running = false;
        d->a_diag_terminal = true;
        d->a_diag_counts_valid = false;
        d->a_diag_next_page = 0u;
        if (count == 0u && connected_diag_crc(d) != crc)
            return false;
        return true;
    }
    if (!d->a_diag_terminal || !connected_u32_token(line, "id=", &id) || id != d->a_diag_id ||
        !connected_diag_state_token(line, &state) || state != d->a_diag_state ||
        !connected_u32_token(line, "page=", &page) || page != d->a_diag_pending_page ||
        !connected_u32_token(line, "first=", &first) || first != page * 8u ||
        !connected_u32_token(line, "n=", &n) || n == 0u || n > 8u ||
        !connected_u32_token(line, "total=", &total) || total != d->a_diag_count ||
        first >= total || n != (total - first < 8u ? total - first : 8u) ||
        !connected_u32_token(line, "crc=", &crc) || crc != d->a_diag_crc ||
        !connected_diag_page_samples(d, line, first, n))
        return false;
    d->a_diag_next_page = page + 1u;
    if (first + n == total)
    {
        uint32_t index, observed_below = 0u, observed_above = 0u;
        if (connected_diag_crc(d) != d->a_diag_crc)
            return false;
        for (index = 0u; index < total; ++index)
        {
            if (d->a_diag_code[index] < d->a_diag_low_code)
                observed_below++;
            else if (d->a_diag_code[index] > d->a_diag_high_code)
                observed_above++;
        }
        if (d->a_diag_counts_valid &&
            (observed_below != d->a_diag_below || observed_above != d->a_diag_above))
            return false;
    }
    return true;
}
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool connected_a_campaign_us_plan_reply(struct bridge_device *d, const char *line)
{
    char expected[192];
    int written;
    size_t length;

    if (!d->a_campaign_plan_seen || !d->a_campaign_us_plan)
        return false;
    written = snprintf(expected, sizeof expected,
                       "OK unit=us baseline_code=%u delta_code=%d delay_us=%u offset_us=%d "
                       "width_us=%u gap_us=%u count=%u lease_ms=%u points=1 trig=8\n",
                       (unsigned)d->a_campaign_us_baseline_code, (int)d->a_campaign_us_delta_code,
                       (unsigned)d->a_campaign_us_delay_us, (int)d->a_campaign_us_offset_us,
                       (unsigned)d->a_campaign_us_width_us, (unsigned)d->a_campaign_us_gap_us,
                       (unsigned)d->a_campaign_us_count, (unsigned)d->a_campaign_us_lease_ms);
    if (written <= 0 || (size_t)written >= sizeof expected)
        return false;
    length = (size_t)written;
    if (strcmp(line, expected) != 0 &&
        !(strlen(line) == length + 1u && line[length - 1u] == '\r' && line[length] == '\n' &&
          strncmp(line, expected, length - 1u) == 0))
        return false;
    if (d->a_pending_kind == A_PENDING_CAMP_US_PLAN_READBACK)
        d->a_campaign_us_plan_verified = true;
    return true;
}

#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
static bool connected_a_shape_exact_line(const char *line, const char *expected)
{
    size_t length = strlen(expected);
    return strcmp(line, expected) == 0 ||
           (length > 0u && strlen(line) == length + 1u && expected[length - 1u] == '\n' &&
            line[length - 1u] == '\r' && line[length] == '\n' &&
            strncmp(line, expected, length - 1u) == 0);
}

static bool connected_a_shape_reply(struct bridge_device *d, const char *line)
{
    char expected[384];
    int written;

    if (!d->a_shape_staged)
        return false;
    if (d->a_pending_kind == A_PENDING_CAMP_SHAPE_AXIS ||
        d->a_pending_kind == A_PENDING_CAMP_SHAPE_AXIS_READBACK)
    {
        uint32_t index = d->a_pending_value;
        if (index >= d->a_shape_sweep_axis_count || index >= 8u)
            return false;
        written = snprintf(
            expected, sizeof expected,
            "OK index=%u field=%u anchor_index=%u first=%d step=%d choices=%u\n", (unsigned)index,
            (unsigned)d->a_shape_sweep_axis_field[index],
            (unsigned)d->a_shape_sweep_axis_anchor[index], (int)d->a_shape_sweep_axis_first[index],
            (int)d->a_shape_sweep_axis_step[index], (unsigned)d->a_shape_sweep_axis_choices[index]);
        if (written <= 0 || (size_t)written >= sizeof expected ||
            !connected_a_shape_exact_line(line, expected))
            return false;
        if (d->a_pending_kind == A_PENDING_CAMP_SHAPE_AXIS_READBACK)
            d->a_shape_sweep_axis_readback_mask |= (uint8_t)(1u << index);
        return true;
    }
    if (d->a_pending_kind == A_PENDING_CAMP_SHAPE_AXIS_CLEAR ||
        d->a_pending_kind == A_PENDING_CAMP_SHAPE_GRID_READBACK)
    {
        uint32_t total = d->a_pending_kind == A_PENDING_CAMP_SHAPE_AXIS_CLEAR
                             ? 0u
                             : connected_a_shape_sweep_product(d);
        uint32_t ready = d->a_pending_kind == A_PENDING_CAMP_SHAPE_AXIS_CLEAR ? 0u : 1u;
        if (ready != 0u && (total == 0u || !connected_a_shape_sweep_axes_verified(d)))
            return false;
        written =
            snprintf(expected, sizeof expected, "OK axes=%u total=%u ready=%u anchor_mask=%u\n",
                     (unsigned)d->a_shape_sweep_axis_count, (unsigned)total, (unsigned)ready,
                     (unsigned)d->a_shape_anchor_config_mask);
        if (written <= 0 || (size_t)written >= sizeof expected ||
            !connected_a_shape_exact_line(line, expected))
            return false;
        if (ready != 0u)
        {
            d->a_shape_sweep_total = total;
            d->a_shape_sweep_grid_verified = true;
        }
        return true;
    }
    if (d->a_pending_kind == A_PENDING_CAMP_SHAPE_ANCHOR ||
        d->a_pending_kind == A_PENDING_CAMP_SHAPE_ANCHOR_READBACK ||
        d->a_pending_kind == A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR ||
        d->a_pending_kind == A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR_READBACK)
    {
        uint32_t index = d->a_pending_value;
        if (index >= 8u || (d->a_shape_anchor_config_mask & (1u << index)) == 0u ||
            ((d->a_pending_kind == A_PENDING_CAMP_SHAPE_ANCHOR ||
              d->a_pending_kind == A_PENDING_CAMP_SHAPE_ANCHOR_READBACK) &&
             index >= d->a_shape_anchor_count) ||
            ((d->a_pending_kind == A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR ||
              d->a_pending_kind == A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR_READBACK) &&
             index < d->a_shape_anchor_count))
            return false;
        written = snprintf(expected, sizeof expected, "OK index=%u at_us=%u delta_code=%d\n",
                           (unsigned)index, (unsigned)d->a_shape_anchor_at_us[index],
                           (int)d->a_shape_anchor_delta_code[index]);
        if (written <= 0 || (size_t)written >= sizeof expected ||
            !connected_a_shape_exact_line(line, expected))
            return false;
        if (d->a_pending_kind == A_PENDING_CAMP_SHAPE_ANCHOR_READBACK ||
            d->a_pending_kind == A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR_READBACK)
            d->a_shape_anchor_readback_mask |= (uint8_t)(1u << index);
        return true;
    }
    written = snprintf(expected, sizeof expected,
                       "OK unit=us staged=1 compiled=%u kind=%u steps=%u baseline_code=%u "
                       "delta_code=%d delay_us=%u offset_us=%d width_us=%u gap_us=%u "
                       "pulse_count=%u interval_us=%u burst_count=%u lease_ms=%u "
                       "max_lateness_us=%u anchor_count=%u events=%u\n",
                       d->a_shape_compiled ? 1u : 0u, (unsigned)d->a_shape_kind,
                       (unsigned)d->a_shape_steps, (unsigned)d->a_shape_baseline_code,
                       (int)d->a_shape_delta_code, (unsigned)d->a_shape_delay_us,
                       (int)d->a_shape_offset_us, (unsigned)d->a_shape_width_us,
                       (unsigned)d->a_shape_gap_us, (unsigned)d->a_shape_pulse_count,
                       (unsigned)d->a_shape_interval_us, (unsigned)d->a_shape_burst_count,
                       (unsigned)d->a_shape_lease_ms, (unsigned)d->a_shape_max_lateness_us,
                       (unsigned)d->a_shape_anchor_count, (unsigned)d->a_shape_events);
    if (written <= 0 || (size_t)written >= sizeof expected ||
        !connected_a_shape_exact_line(line, expected))
        return false;
    if (d->a_pending_kind == A_PENDING_CAMP_SHAPE_READBACK)
    {
        d->a_shape_plan_verified = true;
        d->a_campaign_us_plan_verified = true;
    }
    return true;
}
#endif

static bool connected_a_campaign_us_axis_reply(struct bridge_device *d, const char *line)
{
    char expected[128];
    size_t length;
    uint32_t index = d->a_pending_value;
    uint32_t field_index;
    int written;

    if (!d->a_campaign_plan_seen || !d->a_campaign_us_plan ||
        index >= d->a_campaign_us_axis_count || index >= BRIDGE_A_US_AXIS_MAX)
        return false;
    field_index = d->a_campaign_us_axis_field[index];
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    if (d->a_shape_compiled && field_index >= 7u)
        return false;
#endif
    if (field_index >= BRIDGE_A_US_AXIS_MAX)
        return false;
    written =
        snprintf(expected, sizeof expected, "OK index=%u field=%s first=%d step=%d choices=%u\n",
                 (unsigned)index,
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
                 d->a_shape_compiled ? connected_a_shape_axis_name(field_index) :
#endif
                                     connected_a_us_axis_names[field_index],
                 (int)d->a_campaign_us_axis_first[index], (int)d->a_campaign_us_axis_step[index],
                 (unsigned)d->a_campaign_us_axis_choices[index]);
    if (written <= 0 || (size_t)written >= sizeof expected)
        return false;
    length = (size_t)written;
    if (strcmp(line, expected) != 0 &&
        !(strlen(line) == length + 1u && line[length - 1u] == '\r' && line[length] == '\n' &&
          strncmp(line, expected, length - 1u) == 0))
        return false;
    d->a_campaign_us_axis_readback_mask |= (uint8_t)(1u << index);
    return true;
}
static bool connected_a_us_reply(struct bridge_device *d, const char *line)
{
    uint32_t active, terminal, applied, due_us, armed, output, unwired;
    char expected[192];
    int written;

    if (!token_matches(line, "mode=tim3_pwm_unwired_dev") || !token_matches(line, "time_unit=us") ||
        !token_matches(line, "output_unit=duty_code_12bit") ||
        !connected_u32_token(line, "active=", &active) || active > 1u ||
        !connected_u32_token(line, "terminal=", &terminal) || terminal > 5u ||
        !connected_u32_token(line, "applied=", &applied) ||
        !connected_u32_token(line, "due_us=", &due_us) ||
        !connected_u32_token(line, "armed=", &armed) || armed > 1u ||
        !connected_u32_token(line, "out=", &output) || output > 1u ||
        !connected_u32_token(line, "unwired=", &unwired) || unwired > 1u)
        return false;
    written = snprintf(expected, sizeof expected,
                       "OK mode=tim3_pwm_unwired_dev time_unit=us "
                       "output_unit=duty_code_12bit active=%u terminal=%u applied=%u "
                       "due_us=%u armed=%u out=%u unwired=%u\n",
                       (unsigned)active, (unsigned)terminal, (unsigned)applied, (unsigned)due_us,
                       (unsigned)armed, (unsigned)output, (unsigned)unwired);
    if (written <= 0 || (size_t)written >= sizeof expected ||
        (strcmp(line, expected) != 0 &&
         !(strlen(line) == (size_t)written + 1u && line[written - 1] == '\r' &&
           line[written] == '\n' && strncmp(line, expected, (size_t)written - 1u) == 0)))
        return false;
    if (active != 0u)
    {
        if (terminal != 0u || armed != 1u || output != 1u || unwired != 1u || due_us < 100u ||
            due_us > 59000u || d->a_pending_kind == A_PENDING_US_CANCEL || d->a_us_count == 0u)
            return false;
    }
    else
    {
        if (armed != 0u || output != 0u || unwired != 0u || due_us != 0u ||
            (d->a_pending_kind == A_PENDING_US_RUN && terminal == 0u) ||
            (d->a_pending_kind == A_PENDING_US_CANCEL && terminal != 2u) ||
            (d->a_us_active && terminal == 0u))
            return false;
    }
    if (d->a_us_count == 0u ? (active != 0u || applied > 128u) : applied > 2u * d->a_us_count)
        return false;
    if (terminal == 1u && d->a_us_count != 0u && applied != 2u * d->a_us_count)
        return false;
    d->a_us_supported = true;
    d->a_us_active = active != 0u;
    d->a_us_terminal = terminal;
    d->a_us_applied = applied;
    d->running = active != 0u;
    d->a_output_mode = active != 0u ? 5u : 0u;
    d->a_output_unwired = active != 0u;
    return true;
}
#endif
static bool connected_a_reply(struct bridge_device *d, const char *line, uint64_t now)
{
    uint32_t a, c;
    if (!connected_ok(line))
    {
        return false;
    }
    switch (d->a_pending_kind)
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        case A_PENDING_PERIOD_STATUS:
        {
            uint32_t active;
            uint32_t ready;
            uint32_t steps;
            uint32_t periods;
            uint32_t prepare_cycles;
            uint32_t armed_now;
            uint32_t output_on;
            uint32_t unwired;

            if (!token_matches(line, "mode=hrtim_dma_unwired_dev") ||
                !token_matches(line, "run_available=0") ||
                !connected_u32_token(line, "active=", &active) || active > 1u ||
                !connected_u32_token(line, "ready=", &ready) || ready > 1u ||
                !connected_u32_token(line, "steps=", &steps) || steps > 32u ||
                !connected_u32_token(line, "periods=", &periods) || periods > 1024u ||
                !connected_u32_token(line, "prepare_cycles=", &prepare_cycles) ||
                prepare_cycles > 17000000u ||
                !connected_u32_token(line, "armed=", &armed_now) || armed_now > 1u ||
                !connected_u32_token(line, "out=", &output_on) || output_on > 1u ||
                !connected_u32_token(line, "unwired=", &unwired) || unwired > 1u ||
                (active != 0u && (armed_now != 1u || output_on != 1u || unwired != 1u)))
                return false;
            if (active != 0u)
            {
                d->running = true;
                d->a_status_safe = false;
                d->a_status_fresh = false;
                d->a_output_unwired = true;
            }
            if (d->a_period_step_count != 0u && steps != d->a_period_step_count)
            {
                d->a_period_step_count = 0u;
                d->a_period_steps_staged = 0u;
            }
            d->a_period_ready = ready != 0u;
            return true;
        }
        case A_PENDING_PERIOD_BEGIN:
            if (!token_matches(line, "ready=0") || !connected_u32_token(line, "steps=", &a) ||
                a != d->a_period_step_count || !connected_u32_token(line, "period=", &c) ||
                c < 256u || c > 65503u)
                return false;
            if (d->a_period_counts != c)
            {
                d->a_min_counts = 0u;
                d->a_max_counts = 0u;
            }
            d->a_period_counts = c;
            return true;
        case A_PENDING_PERIOD_STEP:
            if (!connected_u32_token(line, "index=", &a) || a != d->a_period_steps_staged ||
                !connected_u32_token(line, "staged=", &c) || c != d->a_period_steps_staged + 1u)
                return false;
            d->a_period_steps_staged = c;
            d->a_period_last_end = d->a_period_pending_end;
            return true;
        case A_PENDING_PERIOD_COMMIT:
            if (!token_matches(line, "ready=1") || !connected_u32_token(line, "periods=", &a) ||
                a != d->a_period_last_end || !connected_u32_token(line, "transfer=", &c) ||
                c != a + 1u || !connected_u32_token(line, "prepare_cycles=", &a) ||
                a == 0u || a > 17000000u)
                return false;
            d->a_period_ready = true;
            return true;
        case A_PENDING_PMBUS_STATUS:
            return token_matches(line, "mode=unwired_preview") &&
                   token_matches(line, "target_profile=0") && token_matches(line, "bus_open=0") &&
                   token_matches(line, "run_available=0") &&
                   token_matches(line, "clock_hz=170000000");
        case A_PENDING_PMBUS_DRY_RUN:
            return token_matches(line, "mode=synthetic_only") &&
                   token_matches(line, "bus_open=0") && token_matches(line, "run_available=0") &&
                   token_matches(line, "unwired_refused=1") &&
                   connected_u32_token(line, "events=", &a) && a >= 1u && a <= 128u;
        case A_PENDING_TIMING_STATUS:
        {
            uint32_t up;
            uint32_t loop_max_ns;
            uint32_t command_max_us;
            uint32_t tick_max_ns;

            return connected_u32_token(line, "up=", &up) &&
                   connected_u32_token(line, "loop_max_ns=", &loop_max_ns) &&
                   connected_u32_token(line, "cmd_max_us=", &command_max_us) &&
                   connected_u32_token(line, "tick_max_ns=", &tick_max_ns) &&
                   loop_max_ns <= 1000000000u && tick_max_ns <= 1000000000u;
        }
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
        case A_PENDING_CAMP_SHAPE_PLAN:
        case A_PENDING_CAMP_SHAPE_TIMING:
        case A_PENDING_CAMP_SHAPE_ANCHOR:
        case A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR:
        case A_PENDING_CAMP_SHAPE_LATENESS:
        case A_PENDING_CAMP_SHAPE_COMPILE:
        case A_PENDING_CAMP_SHAPE_READBACK:
        case A_PENDING_CAMP_SHAPE_ANCHOR_READBACK:
        case A_PENDING_CAMP_SHAPE_DORMANT_ANCHOR_READBACK:
        case A_PENDING_CAMP_SHAPE_AXIS:
        case A_PENDING_CAMP_SHAPE_AXIS_READBACK:
        case A_PENDING_CAMP_SHAPE_AXIS_CLEAR:
        case A_PENDING_CAMP_SHAPE_GRID_READBACK:
            return connected_a_shape_reply(d, line);
#endif
        case A_PENDING_CAMP_PWM_PLAN_US:
        case A_PENDING_CAMP_OFFSET_US:
        case A_PENDING_CAMP_US_PLAN_READBACK:
            return connected_a_campaign_us_plan_reply(d, line);
        case A_PENDING_CAMP_US_AXIS_READBACK:
            return connected_a_campaign_us_axis_reply(d, line);
        case A_PENDING_US_STATUS:
        case A_PENDING_US_RUN:
        case A_PENDING_US_CANCEL:
            return connected_a_us_reply(d, line);
        case A_PENDING_DIAG_CONFIG:
        case A_PENDING_DIAG_START:
        case A_PENDING_DIAG_STATUS:
        case A_PENDING_DIAG_PAGE:
        case A_PENDING_DIAG_CANCEL:
            return connected_diag_reply(d, line);
#endif
        case A_PENDING_PRESET:
        case A_PENDING_PROFILE:
        case A_PENDING_PROFILE_CLEAR:
        case A_PENDING_PRESET_PLAY:
            return connected_profile_reply(d, line);
        case A_PENDING_STATUS:
            if (token_matches(line, "armed=0") && token_matches(line, "out=0") &&
                token_matches(line, "flt=0") && token_matches(line, "pa9=1") &&
                token_matches(line, "prot_state=1") && token_matches(line, "unwired=0") &&
#if defined(PICO_V63_CONNECTED_A)
                token_matches(line, "dac_on=0") &&
#endif
                (token_matches(line, "pa10=0") || token_matches(line, "pa10=1")))
            {
                d->running = false;
                d->a_output_mode = 0u;
                d->a_output_unwired = false;
                d->a_status_safe = true;
                d->a_status_fresh = true;
                d->a_pa10_high = token_matches(line, "pa10=1");
                d->a_status_checked_us = now;
                return true;
            }
            d->a_status_safe = false;
            d->a_status_fresh = false;
#if defined(PICO_V63_CONNECTED_A)
            if (token_matches(line, "armed=0") && token_matches(line, "out=0") &&
                token_matches(line, "flt=0") && token_matches(line, "pa9=1") &&
                token_matches(line, "prot_state=1") && token_matches(line, "dac_on=1"))
            {
                return true;
            }
#endif
            return (d->running
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
                    || d->a_campaign_active
#endif
                    ) &&
                   token_matches(line, "armed=1") && token_matches(line, "out=1") &&
                   token_matches(line, "flt=0") && token_matches(line, "pa9=0") &&
#if defined(PICO_V63_CONNECTED_A)
                   token_matches(line, "dac_on=0") &&
#endif
                   token_matches(line, "prot_state=1") &&
                   token_matches(line, d->a_output_unwired ? "unwired=1" : "unwired=0") &&
                   token_matches(line, d->a_output_unwired ? "pa10=1" : "pa10=0");
        case A_PENDING_PERIOD:
            return connected_u32_token(line, "per=", &a) && a == d->a_pending_value;
        case A_PENDING_LIMITS:
            return connected_u32_token(line, "lo=", &a) && a == d->a_min_counts &&
                   connected_u32_token(line, "hi=", &c) && c == d->a_max_counts;
        case A_PENDING_CLONE_STATUS:
            return token_matches(line, "mode=stable_pwm_in_snapshot") &&
                   (token_matches(line, "ready=0") || token_matches(line, "ready=1"));
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        case A_PENDING_CLONE_FOLLOW_RUN:
        case A_PENDING_CLONE_FOLLOW_STATUS:
        {
            static const char *const requested_names[6] = {
                "capture_ms=",     "period_min_ticks=", "period_max_ticks=",
                "high_min_ticks=", "high_max_ticks=",   "lease_ms="};
            uint32_t requested;
            uint32_t input_n, input_per_min, input_per_mean, input_per_max, input_hi_min,
                input_hi_max;
            uint32_t line_n, line_per_min, line_per_mean, line_per_max, line_hi_min, line_hi_max;
            uint32_t timeout_per, source_edges, loss, lease_left, active, extend_counts;
            uint32_t field_index;

            if (!token_matches(line, d->a_follow_pending[6] == 0u
                                         ? "mode=pwm_in_variable_duty_identity"
                                         : "mode=pwm_in_variable_duty_extend") ||
                !token_matches(line, "configured=1") ||
                !connected_u32_token(line, "extend_counts=", &extend_counts) ||
                extend_counts != d->a_follow_pending[6] ||
                !connected_u32_token(line, "active=", &active) || active > 1u ||
                (d->a_pending_kind == A_PENDING_CLONE_FOLLOW_RUN && active != 1u) ||
                !connected_u32_token(line, "input_n=", &input_n) || input_n < 8u ||
                input_n > 4096u || !connected_u32_token(line, "line_n=", &line_n) || line_n < 8u ||
                line_n > 4096u || !connected_u32_token(line, "input_per_min=", &input_per_min) ||
                !connected_u32_token(line, "input_per_mean=", &input_per_mean) ||
                !connected_u32_token(line, "input_per_max=", &input_per_max) ||
                !connected_u32_token(line, "input_hi_min=", &input_hi_min) ||
                !connected_u32_token(line, "input_hi_max=", &input_hi_max) ||
                !connected_u32_token(line, "line_per_min=", &line_per_min) ||
                !connected_u32_token(line, "line_per_mean=", &line_per_mean) ||
                !connected_u32_token(line, "line_per_max=", &line_per_max) ||
                !connected_u32_token(line, "line_hi_min=", &line_hi_min) ||
                !connected_u32_token(line, "line_hi_max=", &line_hi_max) ||
                !connected_u32_token(line, "timeout_per=", &timeout_per) ||
                !connected_u32_token(line, "source_edges=", &source_edges) ||
                !connected_u32_token(line, "loss=", &loss) || loss > 255u ||
                !connected_u32_token(line, "lease_left_ms=", &lease_left) ||
                input_per_min > input_per_max || line_per_min > line_per_max ||
                input_per_mean < input_per_min || input_per_mean > input_per_max ||
                line_per_mean < line_per_min || line_per_mean > line_per_max ||
                input_hi_min > input_hi_max || line_hi_min > line_hi_max ||
                input_per_max - input_per_min > 4u || line_per_max - line_per_min > 4u ||
                input_hi_max + 3u > input_per_min || line_hi_max + 3u > line_per_min ||
                connected_a_u32_distance(input_per_mean, line_per_mean) > 4u ||
                connected_a_u32_distance(input_hi_min, line_hi_min) > 16u ||
                connected_a_u32_distance(input_hi_max, line_hi_max) > 16u)
                return false;
            for (field_index = 0u; field_index < 6u; ++field_index)
            {
                if (!connected_u32_token(line, requested_names[field_index], &requested) ||
                    requested != d->a_follow_pending[field_index])
                    return false;
            }
            if (input_per_min < d->a_follow_pending[1] || input_per_max > d->a_follow_pending[2] ||
                line_per_min < d->a_follow_pending[1] || line_per_max > d->a_follow_pending[2] ||
                input_hi_min < d->a_follow_pending[3] || input_hi_max > d->a_follow_pending[4] ||
                line_hi_min < d->a_follow_pending[3] || line_hi_max > d->a_follow_pending[4] ||
                timeout_per != 32u * (d->a_follow_pending[2] + d->a_follow_pending[4] -
                                      d->a_follow_pending[3] + 4u))
                return false;
            (void)source_edges;
            if (active == 1u)
            {
                if (!d->running || loss != 0u || !token_matches(line, "armed=1") ||
                    !token_matches(line, "out=1") || !token_matches(line, "unwired=1") ||
                    lease_left == 0u || lease_left > d->a_follow_pending[5])
                    return false;
            }
            else
            {
                if (!token_matches(line, "armed=0") || !token_matches(line, "out=0") ||
                    !token_matches(line, "unwired=0") || lease_left != 0u)
                    return false;
                d->running = false;
                d->a_output_mode = 0u;
                d->a_output_unwired = false;
            }
            return true;
        }
#endif
#if defined(PICO_V76_CONNECTED_A)
        case A_PENDING_CLONE_TRAIN_STATUS:
            return token_matches(line, "mode=pwm_in_edge_shift_train") &&
                   (token_matches(line, "active=0") || token_matches(line, "active=1")) &&
                   connected_u32_token(line, "phase=", &a) && a <= 5u &&
                   connected_u32_token(line, "completed=", &c) && c <= 64u;
#endif
#if defined(PICO_V78_CONNECTED_A)
        case A_PENDING_CLONE_SWEEP_STATUS:
        {
            uint32_t total, attempted, result, error;
            bool active;

            if (!token_matches(line, "mode=pwm_in_edge_shift_sweep") ||
                (!token_matches(line, "active=0") && !token_matches(line, "active=1")) ||
                !connected_u32_token(line, "total=", &total) || total > 64u ||
                !connected_u32_token(line, "attempted=", &attempted) || attempted > total ||
                !connected_u32_token(line, "result=", &result) || result > 5u ||
                !connected_u32_token(line, "error=", &error) || error > 255u)
                return false;
            active = token_matches(line, "active=1");
            if (active && result != 1u)
                return false;
            if (!active && (!token_matches(line, "armed=0") || !token_matches(line, "out=0")))
                return false;
            d->running = active;
            if (!active)
            {
                d->a_output_mode = 0u;
                d->a_output_unwired = false;
            }
            return true;
        }
        case A_PENDING_CLONE_SWEEP_CONFIG:
            return token_matches(line, "mode=pwm_in_edge_shift_sweep") &&
                   token_matches(line, "configured=1") && token_matches(line, "active=0") &&
                   token_matches(line, "armed=0") && token_matches(line, "out=0");
        case A_PENDING_CLONE_SWEEP_COMMIT:
            return token_matches(line, "mode=pwm_in_edge_shift_sweep") &&
                   token_matches(line, "committed=1") && token_matches(line, "active=0") &&
                   token_matches(line, "armed=0") && token_matches(line, "out=0");
        case A_PENDING_CLONE_SWEEP_RUN:
            return token_matches(line, "mode=pwm_in_edge_shift_sweep") &&
                   token_matches(line, "committed=1") && token_matches(line, "active=1") &&
                   token_matches(line, "result=1") && token_matches(line, "armed=0") &&
                   token_matches(line, "out=0");
        case A_PENDING_CLONE_SWEEP_CANCEL:
            return token_matches(line, "mode=pwm_in_edge_shift_sweep") &&
                   token_matches(line, "cancelled=1") && token_matches(line, "armed=0") &&
                   token_matches(line, "out=0");
#endif
        case A_PENDING_CLONE_CAPTURE:
            return token_matches(line, "mode=stable_pwm_in_snapshot") &&
                   token_matches(line, "ready=1") && connected_u32_token(line, "samples=", &a) &&
                   a >= 8u && a <= 4096u && token_matches(line, "miss=0") &&
                   token_matches(line, "extra=0") && token_matches(line, "overrun=0") &&
                   connected_u32_token(line, "per=", &a) && a >= 256u && a <= 65503u &&
                   connected_u32_token(line, "cmp=", &c) && c >= 96u && c <= a - 96u;
        case A_PENDING_CLONE_RUN:
        {
            uint32_t period;
            uint32_t captured;
            uint32_t output;
            uint32_t lease;
            uint32_t samples;

            if (!token_matches(line, "mode=stable_pwm_in_snapshot") ||
                !token_matches(line, "armed=1") || !token_matches(line, "out=1") ||
                !token_matches(line, d->a_output_unwired ? "unwired=1" : "unwired=0") ||
                !connected_u32_token(line, "per=", &period) ||
                !connected_u32_token(line, "captured_cmp=", &captured) ||
                !connected_u32_token(line, "out_cmp=", &output) ||
                !connected_u32_token(line, "lease_ms=", &lease) ||
                !connected_u32_token(line, "samples=", &samples) || period < 256u ||
                period > 65503u || captured < 96u || captured > period - 96u || output < 96u ||
                output > period - 96u || lease != d->a_pending_lease_ms || samples < 8u ||
                samples > 4096u)
            {
                return false;
            }
            if (d->a_pending_delta_down)
            {
                if (d->a_pending_value > captured || output != captured - d->a_pending_value)
                {
                    return false;
                }
            }
            else if (output != captured + d->a_pending_value)
            {
                return false;
            }
            d->a_period_counts = period;
            return true;
        }
        case A_PENDING_CLONE_SYNC:
        {
            uint32_t lease;
            uint32_t samples;

            return token_matches(line, "mode=pwm_in_event_edge_replay") &&
                   token_matches(line, "armed=1") && token_matches(line, "out=1") &&
                   token_matches(line, "unwired=1") && token_matches(line, "delta_counts=0") &&
                   token_matches(line, "out_cmp=0") && connected_u32_token(line, "per=", &a) &&
                   a >= 256u && a <= 65503u && connected_u32_token(line, "captured_cmp=", &c) &&
                   c >= 96u && c <= a - 96u && connected_u32_token(line, "lease_ms=", &lease) &&
                   lease == d->a_pending_lease_ms &&
                   connected_u32_token(line, "samples=", &samples) && samples >= 8u &&
                   samples <= 4096u;
        }
        case A_PENDING_CLONE_SHIFT:
        {
            uint32_t period;
            uint32_t timeout_period;
            uint32_t captured;
            uint32_t output;
            uint32_t lease;
            uint32_t samples;

            if (!token_matches(line, "mode=pwm_in_edge_shift") || !token_matches(line, "armed=1") ||
                !token_matches(line, "out=1") || !token_matches(line, "unwired=1") ||
                !connected_u32_token(line, "per=", &period) || period < 256u || period > 32751u ||
                !connected_u32_token(line, "timeout_per=", &timeout_period) ||
                timeout_period != period * 2u ||
                !connected_u32_token(line, "captured_cmp=", &captured) || captured < 96u ||
                captured > period - 96u || !connected_u32_token(line, "out_cmp=", &output) ||
                output < 96u || output > period - 96u ||
                !connected_u32_token(line, "lease_ms=", &lease) || lease != d->a_pending_lease_ms ||
                !connected_u32_token(line, "samples=", &samples) || samples < 8u || samples > 4096u)
            {
                return false;
            }
            if (d->a_pending_delta_down)
            {
                return d->a_pending_value <= captured - 96u &&
                       output == period - d->a_pending_value;
            }
            return d->a_pending_value <= period - captured - 96u && output == d->a_pending_value;
        }
#if defined(PICO_V76_CONNECTED_A)
        case A_PENDING_CLONE_TRAIN:
        {
            uint32_t period, timeout_period, captured, shifted, lease, samples;

            if (!token_matches(line, "mode=pwm_in_edge_shift_train") ||
                !token_matches(line, "armed=1") || !token_matches(line, "out=1") ||
                !token_matches(line, "unwired=1") || !connected_u32_token(line, "per=", &period) ||
                period < 256u || period > 32751u ||
                !connected_u32_token(line, "timeout_per=", &timeout_period) ||
                timeout_period != period * 2u ||
                !connected_u32_token(line, "captured_cmp=", &captured) || captured < 96u ||
                captured > period - 96u || !connected_u32_token(line, "shift_cmp=", &shifted) ||
                shifted < 96u || shifted > period - 96u ||
                !connected_u32_token(line, "delay_ms=", &a) || a != d->a_train_delay_ms ||
                !connected_u32_token(line, "width_ms=", &c) || c != d->a_train_width_ms ||
                !connected_u32_token(line, "interval_ms=", &a) || a != d->a_train_interval_ms ||
                !connected_u32_token(line, "count=", &c) || c != d->a_train_count ||
                !connected_u32_token(line, "lease_ms=", &lease) || lease != d->a_pending_lease_ms ||
                !connected_u32_token(line, "samples=", &samples) || samples < 8u || samples > 4096u)
            {
                return false;
            }
            if (d->a_pending_delta_down)
                return d->a_pending_value <= captured - 96u &&
                       shifted == period - d->a_pending_value;
            return d->a_pending_value <= period - captured - 96u && shifted == d->a_pending_value;
        }
#endif
#if defined(PICO_V63_CONNECTED_A)
        case A_PENDING_DAC_STATUS:
            return (token_matches(line, "mode=off") && token_matches(line, "on=0")) ||
                   ((token_matches(line, "mode=direct") || token_matches(line, "mode=sense_raw")
#if defined(PICO_V64_CONNECTED_A)
                     || token_matches(line, "mode=pulse")
#endif
                         ) &&
                    token_matches(line, "on=1") && connected_u32_token(line, "adc_mv=", &a) &&
                    a <= 3600u);
        case A_PENDING_DAC_SET:
            return token_matches(line, "mode=direct") && token_matches(line, "on=1") &&
                   token_matches(line, "unwired=1") && connected_u32_token(line, "mv=", &a) &&
                   a == d->a_pending_value && connected_u32_token(line, "adc_mv=", &c) &&
                   c + 200u >= a && c <= a + 200u &&
                   connected_u32_token(line, "lease_left_ms=", &c) && c > 0u &&
                   c <= d->a_pending_lease_ms && token_matches(line, "error=0");
        case A_PENDING_DAC_SENSE:
            return token_matches(line, "mode=sense_raw") && token_matches(line, "on=1") &&
                   token_matches(line, "unwired=1") && connected_u32_token(line, "mv=", &a) &&
                   a == d->a_pending_value && connected_u32_token(line, "lease_left_ms=", &c) &&
                   c > 0u && c <= d->a_pending_lease_ms && token_matches(line, "error=0");
#if defined(PICO_V64_CONNECTED_A)
        case A_PENDING_DAC_PULSE:
            return token_matches(line, "mode=pulse") && token_matches(line, "on=1") &&
                   token_matches(line, "unwired=1") && connected_u32_token(line, "events=", &a) &&
                   a <= 2u * d->a_pending_value &&
                   connected_u32_token(line, "lease_left_ms=", &c) && c > 0u &&
                   c <= d->a_pending_lease_ms && token_matches(line, "error=0");
#endif
        case A_PENDING_DAC_OFF:
            return token_matches(line, "mode=off") && token_matches(line, "on=0") &&
                   token_matches(line, "unwired=0");
#if defined(PICO_V65_CONNECTED_A)
        case A_PENDING_CAMP_STATUS:
        case A_PENDING_CAMP_CONFIG:
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        case A_PENDING_CAMP_COMMIT_RAM:
        case A_PENDING_CAMP_OFFSET:
        case A_PENDING_CAMP_US_AXIS_CONFIG:
        case A_PENDING_CAMP_PRED_LEGACY:
        case A_PENDING_CAMP_PRED_MODE:
        case A_PENDING_CAMP_PATTERN:
        case A_PENDING_CAMP_PATTERN_HIGH:
        case A_PENDING_CAMP_PERIOD_STEP:
        case A_PENDING_CAMP_RULE_BEGIN:
        case A_PENDING_CAMP_RULE_NODE:
        case A_PENDING_CAMP_RULE_STAGE:
        case A_PENDING_CAMP_RESPONSE_BEGIN:
        case A_PENDING_CAMP_RESPONSE_NODE:
#endif
        {
            uint32_t state;
            uint32_t used;
            uint32_t free_slots;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            uint32_t flash_used = 0u;
            bool storage_known;
            bool storage_ram;
            bool log_volatile;
#endif
            bool valid = connected_u32_token(line, "state=", &state) && state <= 6u &&
                         connected_u32_token(line, "log_used=", &used) && used <= 128u &&
                         connected_u32_token(line, "log_free=", &free_slots) &&
                         free_slots <= 128u && used + free_slots == 128u &&
                         connected_u32_token(line, "total=", &a) && a <= 500u &&
                         (token_matches(line, "ready=0") || token_matches(line, "ready=1")) &&
                         (token_matches(line, "dac_on=0") || token_matches(line, "dac_on=1"));
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            valid = valid &&
                    connected_a_campaign_storage(line, &storage_known, &storage_ram, &log_volatile);
            if (valid && (d->a_campaign_ram_mode || d->a_campaign_ram_log_volatile) &&
                !storage_known)
                valid = false;
            if (valid && storage_ram)
                valid = connected_u32_token(line, "flash_used=", &flash_used) &&
                        flash_used <= 2048u &&
                        ((state == 0u && !log_volatile) || (state != 0u && log_volatile));
            if (valid && d->a_pending_kind == A_PENDING_CAMP_COMMIT_RAM)
                valid = storage_known && storage_ram && state == 0u && used == 0u &&
                        !log_volatile && token_matches(line, "ready=1") &&
                        token_matches(line, "dac_on=0");
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
            if (valid && d->a_shape_sweep_axis_count > 0u &&
                (d->a_pending_kind == A_PENDING_CAMP_COMMIT_RAM ||
                 (d->a_pending_kind == A_PENDING_CAMP_STATUS && d->a_shape_sweep_grid_verified)))
                valid = a == connected_a_shape_sweep_product(d);
#endif
            if (valid && d->a_pending_kind == A_PENDING_CAMP_STATUS && d->a_campaign_ram_mode)
                valid = storage_known && storage_ram && flash_used == d->a_campaign_ram_flash_used;
            if (valid && d->a_pending_kind == A_PENDING_CAMP_STATUS && d->a_campaign_us_plan)
            {
                uint32_t us_mode;
                uint32_t us_detail;
                uint32_t us_terminal;
                uint32_t us_fault;
                int32_t offset_us;
                valid = connected_u32_token(line, "us_mode=", &us_mode) && us_mode == 1u &&
                        connected_u32_token(line, "us_detail=", &us_detail) && us_detail <= 7u &&
                        connected_u32_token(line, "us_terminal=", &us_terminal) &&
                        us_terminal <= 6u && connected_u32_token(line, "us_fault=", &us_fault) &&
                        us_fault <= 9u &&
                        connected_i32_bounded_token(line, "offset_us=", 58000u, &offset_us) &&
                        offset_us == d->a_campaign_us_offset_us;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_US_AXIS_CONFIG)
            {
                uint32_t reported_axes;
                valid = token_matches(line, "us_mode=1") &&
                        connected_u32_token(line, "axes=", &reported_axes) &&
                        reported_axes == d->a_campaign_us_axis_count;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_OFFSET)
            {
                uint32_t reported_offset;
                valid = connected_u32_token(line, "offset_ms=", &reported_offset) &&
                        reported_offset == d->a_pending_value;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_PRED_LEGACY)
            {
                d->a_predicate_mode_active = false;
                d->a_predicate_mode_verified = false;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_PRED_MODE)
            {
                uint32_t field_index;
                for (field_index = 0u; field_index < 5u; ++field_index)
                    d->a_predicate_mode_values[field_index] =
                        d->a_predicate_mode_pending[field_index];
                d->a_predicate_mode_active = true;
                d->a_predicate_mode_verified = false;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_RESPONSE_BEGIN)
            {
                uint32_t field_index;
                memset(d->a_response_nodes, 0, sizeof d->a_response_nodes);
                d->a_response_node_count = d->a_response_config_pending[0];
                d->a_response_node_mask = 0u;
                d->a_response_readback_mask = 0u;
                d->a_response_summary_verified = false;
                d->a_response_active = true;
                d->a_predicate_mode_active = false;
                d->a_predicate_mode_verified = false;
                for (field_index = 0u; field_index < 6u; ++field_index)
                    d->a_response_config[field_index] = d->a_response_config_pending[field_index];
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_RESPONSE_NODE)
            {
                uint32_t field_index;
                for (field_index = 0u; field_index < 5u; ++field_index)
                    d->a_response_nodes[d->a_pending_value][field_index] =
                        d->a_response_node_pending[field_index];
                d->a_response_node_mask |= 1u << d->a_pending_value;
                d->a_response_readback_mask &= ~(1u << d->a_pending_value);
                d->a_response_summary_verified = false;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_PATTERN)
            {
                uint32_t reported_steps;
                valid = connected_u32_token(line, "trig_steps=", &reported_steps) &&
                        reported_steps == d->a_pending_value;
                if (valid)
                    d->a_pwm_pattern_count = d->a_pending_value;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_PATTERN_HIGH)
            {
                d->a_pwm_pattern_high_min[d->a_pending_value] = d->a_pwm_pending_min;
                d->a_pwm_pattern_high_max[d->a_pending_value] = d->a_pwm_pending_max;
                d->a_pwm_pattern_high_mask |= (uint16_t)(1u << d->a_pending_value);
                d->a_pwm_pattern_readback_mask &= (uint16_t)~(1u << d->a_pending_value);
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_PERIOD_STEP)
            {
                uint32_t reported_steps, expected_steps = 0u;
                uint32_t step;
                uint32_t mask = (uint32_t)d->a_pwm_pattern_period_mask | (1u << d->a_pending_value);
                for (step = 0u; step < d->a_pwm_pattern_count; ++step)
                {
                    expected_steps += (mask >> step) & 1u;
                }
                valid = connected_u32_token(line, "trig_period_steps=", &reported_steps) &&
                        reported_steps == expected_steps;
                if (valid)
                {
                    d->a_pwm_pattern_period_min[d->a_pending_value] = d->a_pwm_pending_min;
                    d->a_pwm_pattern_period_max[d->a_pending_value] = d->a_pwm_pending_max;
                    d->a_pwm_pattern_period_mask = (uint16_t)mask;
                    d->a_pwm_pattern_readback_mask &= (uint16_t)~(1u << d->a_pending_value);
                }
            }
            if (valid && (d->a_pending_kind == A_PENDING_CAMP_RULE_BEGIN ||
                          d->a_pending_kind == A_PENDING_CAMP_RULE_NODE ||
                          d->a_pending_kind == A_PENDING_CAMP_RULE_STAGE))
            {
                uint32_t trigger;
                uint32_t nodes;
                uint32_t stages;
                uint32_t expected_nodes = d->a_pending_kind == A_PENDING_CAMP_RULE_BEGIN
                                              ? d->a_rule_pending[0]
                                              : d->a_rule_node_count;
                uint32_t expected_stages = d->a_pending_kind == A_PENDING_CAMP_RULE_BEGIN
                                               ? d->a_rule_pending[1]
                                               : d->a_rule_stage_count;
                valid =
                    connected_u32_token(line, "trig=", &trigger) && trigger == 8u &&
                    connected_u32_token(line, "rule_nodes=", &nodes) && nodes == expected_nodes &&
                    connected_u32_token(line, "rule_stages=", &stages) && stages == expected_stages;
                if (valid && d->a_pending_kind == A_PENDING_CAMP_RULE_BEGIN)
                {
                    d->a_rule_node_count = nodes;
                    d->a_rule_stage_count = stages;
                    d->a_rule_timeout_ms = d->a_rule_pending[2];
                }
                else if (valid && d->a_pending_kind == A_PENDING_CAMP_RULE_NODE)
                {
                    uint32_t field_index;
                    for (field_index = 0u; field_index < 6u; ++field_index)
                        d->a_rule_nodes[d->a_pending_value][field_index] =
                            d->a_rule_pending[field_index];
                    d->a_rule_node_mask |= 1u << d->a_pending_value;
                    d->a_rule_node_readback_mask &= ~(1u << d->a_pending_value);
                    d->a_rule_summary_verified = false;
                }
                else if (valid && d->a_pending_kind == A_PENDING_CAMP_RULE_STAGE)
                {
                    uint32_t field_index;
                    for (field_index = 0u; field_index < 4u; ++field_index)
                        d->a_rule_stages[d->a_pending_value][field_index] =
                            d->a_rule_pending[field_index];
                    d->a_rule_stage_mask |= (uint8_t)(1u << d->a_pending_value);
                    d->a_rule_stage_readback_mask &= (uint8_t)~(1u << d->a_pending_value);
                    d->a_rule_summary_verified = false;
                }
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_STATUS)
            {
                if (state == 0u && d->a_campaign_active)
                    return false;
                d->a_campaign_active = state == 1u || state == 2u;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
                d->a_campaign_running_checked_us =
                    state == 2u && storage_known && storage_ram && log_volatile ? now : 0u;
#endif
                if (storage_known)
                {
                    d->a_campaign_ram_mode = storage_ram;
                    d->a_campaign_ram_log_volatile = log_volatile;
                }
                if (!storage_ram)
                    d->a_campaign_ram_committed = false;
                if (storage_ram && !d->a_campaign_ram_committed)
                    d->a_campaign_ram_flash_used = flash_used;
            }
            if (valid && d->a_pending_kind == A_PENDING_CAMP_COMMIT_RAM)
            {
                d->a_campaign_ram_mode = true;
                d->a_campaign_ram_committed = true;
                d->a_campaign_ram_log_volatile = false;
                d->a_campaign_ram_flash_used = flash_used;
            }
            if (valid && d->a_pending_kind != A_PENDING_CAMP_STATUS &&
                d->a_pending_kind != A_PENDING_CAMP_COMMIT_RAM)
            {
                d->a_campaign_ram_committed = false;
                if (storage_known)
                {
                    d->a_campaign_ram_mode = storage_ram;
                    d->a_campaign_ram_log_volatile = log_volatile;
                }
            }
#endif
            return valid;
        }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        case A_PENDING_CAMP_PRED_READBACK:
        {
            static const char *names[5] = {
                "mode=", "min_mv=", "max_mv=", "cooldown_ms=", "trigger_timeout_ms="};
            uint32_t field_index;
            uint32_t value;

            if (!d->a_predicate_mode_active)
                return false;
            for (field_index = 0u; field_index < 5u; ++field_index)
            {
                if (!connected_u32_token(line, names[field_index], &value) ||
                    value != d->a_predicate_mode_values[field_index])
                    return false;
            }
            d->a_predicate_mode_verified = true;
            return true;
        }
        case A_PENDING_CAMP_RESPONSE_NODE_READBACK:
        {
            uint32_t values[5];
            uint32_t index;
            uint32_t field_index;
            int32_t lower;
            int32_t upper;
            bool valid = connected_u32_token(line, "index=", &index) &&
                         connected_u32_token(line, "node_kind=", &values[0]) &&
                         connected_i32_response_token(line, "lower=", &lower) &&
                         connected_i32_response_token(line, "upper=", &upper) &&
                         connected_u32_token(line, "run_length=", &values[3]) &&
                         connected_u32_token(line, "maximum_gap_ms=", &values[4]) &&
                         d->a_response_active && index == d->a_pending_value &&
                         index < d->a_response_node_count &&
                         (d->a_response_node_mask & (1u << index)) != 0u;
            if (!valid)
                return false;
            values[1] = (uint32_t)lower;
            values[2] = (uint32_t)upper;
            for (field_index = 0u; field_index < 5u; ++field_index)
            {
                if (values[field_index] != d->a_response_nodes[index][field_index])
                    return false;
            }
            d->a_response_readback_mask |= 1u << index;
            return true;
        }
        case A_PENDING_CAMP_RESPONSE_SUMMARY_READBACK:
        {
            uint32_t nodes;
            uint32_t mask;
            uint32_t start;
            uint32_t end;
            uint32_t timeout;
            uint32_t cooldown;
            uint32_t watchdog;
            uint32_t hash;
            uint32_t valid;
            bool matches =
                d->a_response_active && connected_a_response_elements_readback_complete(d) &&
                connected_u32_token(line, "nodes=", &nodes) &&
                connected_u32_token(line, "node_mask=", &mask) &&
                connected_u32_token(line, "window_start_ms=", &start) &&
                connected_u32_token(line, "window_end_ms=", &end) &&
                connected_u32_token(line, "timeout_ms=", &timeout) &&
                connected_u32_token(line, "cooldown_ms=", &cooldown) &&
                connected_u32_token(line, "active_watchdog_ms=", &watchdog) &&
                connected_u32_token(line, "hash=", &hash) &&
                connected_u32_token(line, "valid=", &valid) && nodes == d->a_response_config[0] &&
                mask == d->a_response_node_mask && start == d->a_response_config[1] &&
                end == d->a_response_config[2] && timeout == d->a_response_config[3] &&
                cooldown == d->a_response_config[4] && watchdog == d->a_response_config[5] &&
                hash == connected_a_response_hash(d) && valid == 1u;
            if (matches)
                d->a_response_summary_verified = true;
            return matches;
        }
        case A_PENDING_CAMP_PATTERN_READBACK:
        {
            uint32_t index;
            uint32_t high_min;
            uint32_t high_max;
            uint32_t period_min;
            uint32_t period_max;
            bool valid = connected_u32_token(line, "index=", &index) &&
                         connected_u32_token(line, "hi_min=", &high_min) &&
                         connected_u32_token(line, "hi_max=", &high_max) &&
                         connected_u32_token(line, "per_min=", &period_min) &&
                         connected_u32_token(line, "per_max=", &period_max) &&
                         index == d->a_pending_value && index < d->a_pwm_pattern_count &&
                         index < BRIDGE_A_PWM_PATTERN_MAX_STEPS &&
                         (d->a_pwm_pattern_high_mask & (1u << index)) != 0u &&
                         high_min == d->a_pwm_pattern_high_min[index] &&
                         high_max == d->a_pwm_pattern_high_max[index] &&
                         period_min == d->a_pwm_pattern_period_min[index] &&
                         period_max == d->a_pwm_pattern_period_max[index];
            if (valid)
                d->a_pwm_pattern_readback_mask |= (uint16_t)(1u << index);
            return valid;
        }
        case A_PENDING_CAMP_RULE_NODE_READBACK:
        {
            uint32_t values[7];
            uint32_t field_index;
            const char *names[7] = {
                "index=", "node_kind=", "lo=", "hi=", "aux_lo=", "aux_hi=", "age_ms="};
            for (field_index = 0u; field_index < 7u; ++field_index)
            {
                if (!connected_u32_token(line, names[field_index], &values[field_index]))
                    return false;
            }
            if (values[0] != d->a_pending_value || values[0] >= d->a_rule_node_count ||
                (d->a_rule_node_mask & (1u << values[0])) == 0u)
                return false;
            for (field_index = 0u; field_index < 6u; ++field_index)
            {
                if (values[field_index + 1u] != d->a_rule_nodes[values[0]][field_index])
                    return false;
            }
            d->a_rule_node_readback_mask |= 1u << values[0];
            return true;
        }
        case A_PENDING_CAMP_RULE_STAGE_READBACK:
        {
            uint32_t values[5];
            uint32_t field_index;
            const char *names[5] = {"index=", "first=", "count=", "min_ms=", "max_ms="};
            for (field_index = 0u; field_index < 5u; ++field_index)
            {
                if (!connected_u32_token(line, names[field_index], &values[field_index]))
                    return false;
            }
            if (values[0] != d->a_pending_value || values[0] >= d->a_rule_stage_count ||
                (d->a_rule_stage_mask & (1u << values[0])) == 0u)
                return false;
            for (field_index = 0u; field_index < 4u; ++field_index)
            {
                if (values[field_index + 1u] != d->a_rule_stages[values[0]][field_index])
                    return false;
            }
            d->a_rule_stage_readback_mask |= (uint8_t)(1u << values[0]);
            return true;
        }
        case A_PENDING_CAMP_RULE_SUMMARY_READBACK:
        {
            uint32_t nodes;
            uint32_t stages;
            uint32_t node_mask;
            uint32_t stage_mask;
            uint32_t timeout;
            uint32_t hash;
            uint32_t valid;
            uint32_t sampled_pwm;
            bool matches = connected_a_rule_elements_readback_complete(d) &&
                           connected_u32_token(line, "nodes=", &nodes) &&
                           connected_u32_token(line, "stages=", &stages) &&
                           connected_u32_token(line, "node_mask=", &node_mask) &&
                           connected_u32_token(line, "stage_mask=", &stage_mask) &&
                           connected_u32_token(line, "timeout_ms=", &timeout) &&
                           connected_u32_token(line, "hash=", &hash) &&
                           connected_u32_token(line, "valid=", &valid) &&
                           connected_u32_token(line, "sampled_pwm=", &sampled_pwm) &&
                           nodes == d->a_rule_node_count && stages == d->a_rule_stage_count &&
                           node_mask == d->a_rule_node_mask &&
                           stage_mask == (uint32_t)d->a_rule_stage_mask &&
                           timeout == d->a_rule_timeout_ms && hash == connected_a_rule_hash(d) &&
                           valid == 1u && sampled_pwm == 1u;
            if (matches)
                d->a_rule_summary_verified = true;
            return matches;
        }
#endif
        case A_PENDING_CAMP_RUN:
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        case A_PENDING_CAMP_RUN_RAM:
        {
            bool storage_known;
            bool storage_ram;
            bool log_volatile;
            uint32_t flash_used;
            bool accepted =
                token_matches(line, "state=1") && token_matches(line, "ready=1") &&
                token_matches(line, "dac_on=0") && connected_u32_token(line, "log_used=", &a) &&
                a >= 1u && a <= 128u &&
                connected_a_campaign_storage(line, &storage_known, &storage_ram, &log_volatile);
            if (!accepted)
                return false;
            if (d->a_pending_kind == A_PENDING_CAMP_RUN_RAM)
            {
                accepted = storage_known && storage_ram && log_volatile &&
                           connected_u32_token(line, "flash_used=", &flash_used) &&
                           flash_used == d->a_campaign_ram_flash_used;
                if (accepted)
                    d->a_campaign_ram_log_volatile = true;
                return accepted;
            }
            return !storage_known || (!storage_ram && !log_volatile);
        }
#else
            return token_matches(line, "state=1") && token_matches(line, "ready=1") &&
                   token_matches(line, "dac_on=0") && connected_u32_token(line, "log_used=", &a) &&
                   a >= 1u && a <= 128u;
#endif
        case A_PENDING_CAMP_CANCEL:
        {
            bool accepted = token_matches(line, "state=5") && token_matches(line, "dac_on=0") &&
                            connected_u32_token(line, "log_used=", &a) && a >= 2u && a <= 128u;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            if (accepted && d->a_campaign_ram_mode)
            {
                bool storage_known;
                bool storage_ram;
                bool log_volatile;
                uint32_t flash_used;
                accepted = connected_a_campaign_storage(line, &storage_known, &storage_ram,
                                                        &log_volatile) &&
                           storage_known && storage_ram && log_volatile &&
                           connected_u32_token(line, "flash_used=", &flash_used) &&
                           flash_used == d->a_campaign_ram_flash_used;
            }
            if (accepted)
                d->a_campaign_active = false;
#endif
            return accepted;
        }
        case A_PENDING_CAMP_CLEAR:
            if (token_matches(line, "state=0") && token_matches(line, "ready=0") &&
                token_matches(line, "log_used=0") && token_matches(line, "dac_on=0"))
            {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
                bool storage_known;
                bool storage_ram;
                bool log_volatile;
                if (!connected_a_campaign_storage(line, &storage_known, &storage_ram,
                                                  &log_volatile) ||
                    ((d->a_campaign_ram_mode || d->a_campaign_ram_log_volatile) &&
                     !storage_known) ||
                    (storage_known && (storage_ram || log_volatile)))
                    return false;
                connected_a_pattern_reset(d);
                d->a_campaign_plan_seen = false;
                d->a_campaign_us_plan = false;
                d->a_campaign_us_plan_verified = false;
                connected_a_us_axes_reset(d);
                d->a_campaign_active = false;
                d->a_campaign_ram_mode = false;
                d->a_campaign_ram_committed = false;
                d->a_campaign_ram_log_volatile = false;
                d->a_campaign_ram_flash_used = 0u;
#endif
                return true;
            }
            return false;
        case A_PENDING_CAMP_LOG:
        {
            uint32_t event;
            uint32_t attempt;
            return connected_u32_token(line, "seq=", &a) && a == d->a_pending_value &&
                   connected_u32_token(line, "event=", &event) && event >= 1u &&
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
                   (event <= 5u || (event == 6u && d->a_campaign_ram_log_volatile)) &&
#else
                   event <= 5u &&
#endif
                   connected_u32_token(line, "attempt=", &attempt) &&
                   (event != 6u || attempt == 0u);
        }
#if defined(PICO_V66_CONNECTED_A)
        case A_PENDING_FLASH_STATUS:
        {
            uint32_t status;
            uint32_t used;
            uint32_t free_slots;
            uint32_t next_sequence;

            return connected_u32_token(line, "status=", &status) && status <= 6u &&
                   connected_u32_token(line, "used=", &used) && used <= 2048u &&
                   connected_u32_token(line, "free=", &free_slots) && free_slots <= 2048u &&
                   connected_u32_token(line, "next_seq=", &next_sequence) &&
                   ((status == 0u && used + free_slots == 2048u && next_sequence == used) ||
                    (status != 0u && free_slots == 0u));
        }
        case A_PENDING_FLASH_LOG:
            return connected_u32_token(line, "seq=", &a) && a == d->a_pending_value &&
                   connected_u32_token(line, "event=", &c) && c >= 1u && c <= 6u &&
                   connected_u32_token(line, "attempt=", &c);
        case A_PENDING_FLASH_DIAG:
            return connected_u32_token(line, "calls=", &a) &&
                   connected_u32_token(line, "address=", &c) &&
                   ((a == 0u && c == 0u) || (a > 0u && c >= 0x08070000u && c <= 0x0807FFF8u)) &&
                   connected_u32_token(line, "reason=", &c) && c <= 5u &&
                   connected_u32_token(line, "sr=", &c) && connected_u32_token(line, "cr=", &c) &&
                   connected_u32_token(line, "low=", &c) && connected_u32_token(line, "high=", &c);
#endif
#endif
#endif
        case A_PENDING_HRPWM:
            return token_matches(line, "profile=connected_hrtim") &&
                   token_matches(line, "output_unit=duty_code_12bit") &&
                   token_matches(line, "armed=1") && token_matches(line, "out=1") &&
                   token_matches(line, d->a_output_unwired ? "unwired=1" : "unwired=0") &&
                   connected_u32_token(line, "per=", &a) && a == d->a_period_counts &&
                   connected_u32_token(line, "code=", &a) && a == d->a_pending_value &&
                   connected_u32_token(line, "cmp=", &c) &&
                   c == (a * d->a_period_counts + 2047u) / 4095u &&
                   connected_u32_token(line, "lease_ms=", &c) && c == d->a_pending_lease_ms;
        case A_PENDING_COMMIT:
        case A_PENDING_READBACK:
        case A_PENDING_RUN:
            if (!token_matches(line, "profile=connected_hrtim") ||
                !token_matches(line, "output_unit=duty_code_12bit"))
            {
                return false;
            }
            if (d->a_pending_kind == A_PENDING_READBACK && !d->a_program_ready)
            {
                return (token_matches(line, "ready=0") || token_matches(line, "ready=1")) &&
                       token_matches(line, "unwired=0");
            }
            if (!token_matches(line, "ready=1") || !connected_u32_token(line, "duration_ms=", &a) ||
                !connected_u32_token(line, "crc=", &c) || a != d->a_program_duration_ms)
            {
                return false;
            }
            if (d->a_pending_kind == A_PENDING_COMMIT)
            {
                if (!token_matches(line, "running=0") || !token_matches(line, "armed=0") ||
                    !token_matches(line, "out=0") || !token_matches(line, "unwired=0") ||
                    c != d->a_program_crc)
                {
                    return false;
                }
                d->a_program_ready = true;
                d->a_status_safe = false; /* Require a fresh ST? before RUN. */
                return true;
            }
            if (!d->a_program_ready || c != d->a_program_crc)
            {
                return false;
            }
            if (d->a_pending_kind == A_PENDING_READBACK)
            {
                if (token_matches(line, "running=1"))
                {
                    if (!token_matches(line, "armed=1") || !token_matches(line, "out=1"))
                    {
                        return false;
                    }
                    if (!token_matches(line, d->a_output_unwired ? "unwired=1" : "unwired=0"))
                    {
                        return false;
                    }
                    d->running = true;
                    return true;
                }
                if (token_matches(line, "running=0"))
                {
                    if (!token_matches(line, "armed=0") || !token_matches(line, "out=0"))
                    {
                        return false;
                    }
                    if (!token_matches(line, "unwired=0"))
                    {
                        return false;
                    }
                    d->running = false;
                    d->a_output_mode = 0u;
                    d->a_output_unwired = false;
                    d->a_program_readback = true;
                    return true;
                }
                return false;
            }
            if (token_matches(line, "running=1"))
            {
                if (!token_matches(line, "armed=1") || !token_matches(line, "out=1"))
                {
                    return false;
                }
                if (!token_matches(line, d->a_output_unwired ? "unwired=1" : "unwired=0"))
                {
                    return false;
                }
                d->running = true;
                return true;
            }
            if (token_matches(line, "running=0") && token_matches(line, "complete=1") &&
                token_matches(line, "cancelled=0") && token_matches(line, "armed=0") &&
                token_matches(line, "out=0"))
            {
                if (!token_matches(line, "unwired=0"))
                {
                    return false;
                }
                d->running = false;
                d->a_output_mode = 0u;
                d->a_output_unwired = false;
                return true;
            }
            return false;
        case A_PENDING_STOP:
            return token_matches(line, "armed=0") && token_matches(line, "out=0") &&
                   token_matches(line, "pa9=1") && token_matches(line, "unwired=0");
        case A_PENDING_CONFIG:
            return !strcmp(line, "OK\n") || !strcmp(line, "OK\r\n");
        case A_PENDING_NONE:
        default:
            return true;
    }
}
#endif
static bool record_crc(const char *line, size_t n)
{
    const char *mark = strstr(line, " crc=");
    size_t pos;
    uint32_t expected = 0;
    unsigned i;
    if (!mark)
    {
        return false;
    }
    pos = (size_t)(mark - line);
    if (n != pos + 14u && n != pos + 15u)
    {
        return false;
    }
    for (i = 0; i < 8; ++i)
    {
        unsigned c = (unsigned char)mark[5 + i];
        unsigned digit;
        if (c >= '0' && c <= '9')
        {
            digit = c - '0';
        }
        else if (c >= 'a' && c <= 'f')
        {
            digit = c - 'a' + 10u;
        }
        else if (c >= 'A' && c <= 'F')
        {
            digit = c - 'A' + 10u;
        }
        else
        {
            return false;
        }
        expected = (expected << 4u) | digit;
    }
    if (mark[13] != '\n' && !(mark[13] == '\r' && mark[14] == '\n'))
    {
        return false;
    }
    return expected == bridge_crc32(line, pos);
}
static void raw_message(struct bridge *b, unsigned di, uint8_t type, uint32_t seq, const char *line,
                        size_t n, uint64_t now)
{
    bool valid = type != BRIDGE_MEASUREMENT || record_crc(line, n);
    char hex[BRIDGE_LINE_MAX * 2u + 1u], json[BRIDGE_MAX_PAYLOAD + 1u];
    static const char digits[] = "0123456789abcdef";
    size_t i;
    if (!valid)
    {
        ++b->uart_crc_errors;
    }
    for (i = 0; i < n; ++i)
    {
        unsigned c = (unsigned char)line[i];
        hex[i * 2u] = digits[c >> 4u];
        hex[i * 2u + 1u] = digits[c & 15u];
    }
    hex[n * 2u] = 0;
    snprintf(json, sizeof json,
             "{\"ok\":%s,\"device\":\"%c\",\"pico_us\":%" PRIu64
             ",\"uart_len\":%u,\"uart_hex\":\"%s\",\"queue_dropped\":%" PRIu64
             ",\"uart_crc_valid\":%s}",
             (!valid || (type == BRIDGE_RESPONSE && !strncmp(line, "ERR", 3))) ? "false" : "true",
             di ? 'B' : 'A', now, (unsigned)n, hex, b->dropped_packets,
             type == BRIDGE_MEASUREMENT ? (valid ? "true" : "false") : "null");
    enqueue(b, type, b->devices[di].session, seq, json);
}
static void line_received(struct bridge *b, unsigned di, uint64_t now)
{
    struct bridge_device *d = &b->devices[di];
    bool measurement;
    d->last_rx_us = now;
    ++d->lines;
    if (!d->opened)
    {
        return;
    }
    measurement = di == BRIDGE_B && d->line_size > 2 && (d->line[0] == 'R' || d->line[0] == 'E') &&
                  d->line[1] == ' ';
    if (measurement)
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        if (d->b_v2_watch_active)
        {
            ++d->malformed_lines;
            ++b->uart_errors;
            connected_b_watch_abort_a(b, di);
            stop_device(b, di);
            d->verified = false;
            error(b, d->session, d->next_request, "unexpected_uart_line");
            return;
        }
#endif
        if (!d->verified)
        {
            ++d->malformed_lines;
            return;
        }
#if defined(PICO_V61_CONNECTED_V61_A)
        if (!record_crc(d->line, d->line_size))
        {
            b->b_interlock_failed = true;
            connected_a_abort(b);
        }
        else if (d->line[0] == 'R' && d->running)
        {
            if (b->b_start_confirmed && !connected_b_record(b, d->line, now))
            {
                b->b_interlock_failed = true;
                connected_a_abort(b);
            }
        }
        if (d->line[0] == 'E')
        {
            connected_a_abort(b);
        }
#endif
        if (d->line[0] == 'E')
        {
            d->running = false;
        }
        raw_message(b, di, BRIDGE_MEASUREMENT, d->data_sequence++, d->line, d->line_size, now);
        return;
    }
    if (!d->pending)
    {
        ++d->malformed_lines;
        ++b->uart_errors;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        connected_b_watch_abort_a(b, di);
#endif
        stop_device(b, di);
        d->verified = false;
#if defined(PICO_V76_CONNECTED_A)
        unexpected_uart_error(b, d);
#else
        error(b, d->session, d->next_request, "unexpected_uart_line");
#endif
        return;
    }
    if (d->opening)
    {
        d->opening = false;
        if (!identity_matches(di, d->line))
        {
            error(b, d->session, d->pending_sequence, "firmware_identity_mismatch");
            d->pending = false;
            return;
        }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        if (di == BRIDGE_B && !dev_b_loader_record_identity(d, d->line))
        {
            error(b, d->session, d->pending_sequence, "firmware_identity_mismatch");
            d->pending = false;
            return;
        }
#endif
        d->verified = true;
    }
    else if (strstr(d->line, "fw=") &&
#if defined(PICO_V61_CONNECTED_DUAL_B)
             !(di == BRIDGE_B && d->b_v2_pending_kind == B_V2_PENDING_INFO) &&
#endif
             !identity_matches(di, d->line))
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        connected_b_watch_abort_a(b, di);
#endif
        stop_device(b, di);
        d->verified = false;
        error(b, d->session, d->pending_sequence, "firmware_identity_changed");
        d->pending = false;
        return;
    }
    if (d->pending_start && !strncmp(d->line, "ERR", 3))
    {
        d->running = false;
    }
#if defined(PICO_V61_CONNECTED_V61_A)
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (di == BRIDGE_B && d->b_source_lease_pending)
    {
        uint32_t reported_ms = 0u, reported_active = 0u;
        bool confirmed = connected_ok(d->line) &&
                         connected_u32_token(d->line, "source_lease_ms=", &reported_ms) &&
                         connected_u32_token(d->line, "source_lease_active=", &reported_active) &&
                         reported_ms == d->b_source_lease_pending_ms &&
                         reported_active == (reported_ms ? 1u : 0u);
        d->b_source_lease_pending = false;
        if (!confirmed)
        {
            tx(b, BRIDGE_B, "SOURCE_LEASE 0\n");
            d->b_source_lease_active = false;
            d->verified = false;
            d->pending = false;
            error(b, d->session, d->pending_sequence, "b_source_lease_unconfirmed");
            return;
        }
        d->b_source_lease_active = reported_ms != 0u;
        d->b_source_lease_until_us = now + (uint64_t)reported_ms * UINT64_C(1000);
    }
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (di == BRIDGE_B && !dual_b_dac_reply(d, d->line, now))
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        connected_b_watch_abort_a(b, di);
#endif
        stop_device(b, BRIDGE_B);
        d->verified = false;
        d->pending = false;
        d->b_dac_pending_kind = B_DAC_PENDING_NONE;
        error(b, d->session, d->pending_sequence, "b_dac_command_or_readback_failed");
        return;
    }
    if (di == BRIDGE_B)
    {
        d->b_dac_pending_kind = B_DAC_PENDING_NONE;
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (di == BRIDGE_B && !dev_b_target_reply(d, d->line, now))
    {
        stop_device(b, BRIDGE_B);
        d->verified = false;
        d->pending = false;
        d->b_target_sim_pending_kind = B_TARGET_PENDING_NONE;
        error(b, d->session, d->pending_sequence, "b_target_sim_readback_failed");
        return;
    }
    if (di == BRIDGE_B)
    {
        d->b_target_sim_pending_kind = B_TARGET_PENDING_NONE;
    }
    if (di == BRIDGE_B)
    {
        int loader_reply = dev_b_loader_reply(b, d, d->line, now);
        if (loader_reply < 0)
        {
            stop_device(b, BRIDGE_B);
            d->verified = false;
            d->pending = false;
            d->b_loader_pending_kind = B_LOADER_PENDING_NONE;
            error(b, d->session, d->pending_sequence, "b_loader_reply_invalid");
            return;
        }
        if (loader_reply == 0)
        {
            return;
        }
        d->b_loader_pending_kind = B_LOADER_PENDING_NONE;
    }
#endif
    if (di == BRIDGE_B && !dual_v2_reply(d, d->line))
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        connected_b_watch_abort_a(b, di);
#endif
        stop_device(b, BRIDGE_B);
        d->verified = false;
        d->pending = false;
        d->b_v2_pending_kind = B_V2_PENDING_NONE;
        error(b, d->session, d->pending_sequence, "b_v2_diagnostic_reply_invalid");
        return;
    }
    if (di == BRIDGE_B)
    {
        d->b_v2_pending_kind = B_V2_PENDING_NONE;
    }
#endif
    if (di == BRIDGE_A && !d->opening && !connected_a_reply(d, d->line, now))
    {
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        bool us_watch_failure = d->a_us_active && b->devices[BRIDGE_B].b_v2_watch_active;
#endif
        if (d->running)
        {
            connected_a_abort(b);
        }
        else
        {
            tx(b, BRIDGE_A, "STOP\n");
        }
        connected_a_invalidate(d);
        d->verified = false;
        d->pending = false;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        if (us_watch_failure)
            reset_device(b, BRIDGE_B);
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        development_a_readback_error(b, d);
#else
        error(b, d->session, d->pending_sequence, "a_command_or_readback_failed");
#endif
        d->a_pending_kind = A_PENDING_NONE;
        return;
    }
    if (di == BRIDGE_A)
    {
        d->a_pending_kind = A_PENDING_NONE;
    }
    if (di == BRIDGE_B && d->b_pending_interval_ms != 0u)
    {
        uint32_t mask = 0u, interval = 0u, samples = 0u;
        bool confirmed = connected_ok(d->line) && token_matches(d->line, "command=CONFIG") &&
                         connected_u32_token(d->line, "mask=", &mask) &&
                         connected_u32_token(d->line, "interval_ms=", &interval) &&
                         connected_u32_token(d->line, "samples=", &samples) &&
                         mask == d->b_pending_mask && interval == d->b_pending_interval_ms &&
                         samples == d->b_pending_samples;
        d->b_interval_ms = confirmed ? interval : 0u;
        d->b_mask = confirmed ? mask : 0u;
        d->b_samples = confirmed ? samples : 0u;
        d->b_pending_interval_ms = 0u;
        if (!confirmed)
        {
            b->b_interlock_failed = true;
            connected_a_abort(b);
        }
    }
    if (di == BRIDGE_B && d->pending_start)
    {
        uint32_t capture = 0u, goal = 0u, duration = 0u;
        if (connected_ok(d->line) && token_matches(d->line, "command=START") &&
            token_matches(d->line, d->b_pending_stream ? "mode=stream" : "mode=finite") &&
            connected_u32_token(d->line, "capture=", &capture) && capture != 0u &&
            connected_u32_token(d->line, "goal=", &goal) && goal == d->b_pending_frames &&
            connected_u32_token(d->line, "duration_ms=", &duration) &&
            duration == d->b_pending_duration_ms)
        {
            d->b_streaming = d->b_pending_stream;
            b->b_capture_id = capture;
            b->b_expected_seq = 0u;
            b->b_start_confirmed = true;
            b->b_good_since_start = false;
            b->b_drop_baseline = b->dropped_packets;
            b->b_crc_baseline = b->uart_crc_errors;
        }
        else
        {
            d->running = false;
            d->b_streaming = false;
            b->b_interlock_failed = true;
            connected_a_abort(b);
        }
    }
    if (di == BRIDGE_B && !connected_ok(d->line))
    {
        connected_a_abort(b);
    }
#endif
    d->pending_start = false;
    raw_message(b, di, BRIDGE_RESPONSE, d->pending_sequence, d->line, d->line_size, now);
    d->pending = false;
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (di == BRIDGE_B)
    {
        d->last_request_us = now;
    }
#endif
}
void bridge_uart_feed(struct bridge *b, unsigned di, const uint8_t *p, size_t n, uint64_t now)
{
    struct bridge_device *d;
    size_t i;
    if (di > 1)
    {
        return;
    }
    d = &b->devices[di];
    d->rx_bytes += n;
    for (i = 0; i < n; ++i)
    {
        unsigned c = p[i];
        if (d->discard_line)
        {
            if (c == '\n')
            {
                d->discard_line = false;
            }
            continue;
        }
        if ((d->line_size && d->line[d->line_size - 1] == '\r' && c != '\n') ||
            (c != '\r' && c != '\n' && (c < 32 || c > 126)))
        {
            ++b->uart_errors;
            ++d->malformed_lines;
#if defined(PICO_V61_CONNECTED_V61_A)
            connected_uart_malformed(b, di);
#endif
            d->discard_line = true;
            d->line_size = 0;
            continue;
        }
        if (d->line_size >= BRIDGE_LINE_MAX)
        {
            ++b->uart_errors;
            ++d->line_overflows;
#if defined(PICO_V61_CONNECTED_V61_A)
            connected_uart_malformed(b, di);
#endif
            d->line_size = 0;
            d->discard_line = true;
            continue;
        }
        d->line[d->line_size++] = (char)c;
        d->line[d->line_size] = 0;
        if (c == '\n')
        {
            line_received(b, di, now);
            d->line_size = 0;
        }
    }
}
void bridge_tick(struct bridge *b, uint64_t now)
{
    unsigned i;
    if (b->incoming_size && now - b->last_usb_us >= BRIDGE_FRAME_TIMEOUT_US)
    {
        b->incoming_size = 0;
        ++b->framing_errors;
    }
    for (i = 0; i < 2; ++i)
    {
        struct bridge_device *d = &b->devices[i];
        if (!d->opened)
        {
            continue;
        }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        if (i == BRIDGE_B && d->b_v2_watch_active &&
            (now >= d->b_v2_watch_deadline_us ||
             (d->b_source_lease_active && now >= d->b_source_lease_until_us)))
        {
            connected_a_abort(b);
            error(b, d->session, d->next_request, "watch_deadline_expired");
            reset_device(b, BRIDGE_B);
            continue;
        }
        if (i == BRIDGE_B && d->pending &&
            (d->b_loader_pending_kind == B_LOADER_PENDING_ENTER_DELAY ||
             d->b_loader_pending_kind == B_LOADER_PENDING_GO_DELAY) &&
            now >= d->b_loader_delay_until_us)
        {
            d->b_loader_pending_kind = d->b_loader_pending_kind == B_LOADER_PENDING_ENTER_DELAY
                                           ? B_LOADER_PENDING_ENTER_ID
                                           : B_LOADER_PENDING_GO_ID;
            d->deadline_us = now + BRIDGE_TIMEOUT_US;
            tx(b, BRIDGE_B, "ID?\n");
        }
        if (i == BRIDGE_B && d->pending && d->opening && !d->b_loader_probe_115200 &&
            now >= d->deadline_us)
        {
            if (dev_b_loader_set_baud(b, 115200u))
            {
                d->b_loader_probe_115200 = true;
                d->deadline_us = now + BRIDGE_TIMEOUT_US;
                tx(b, BRIDGE_B, "ID?\n");
                continue;
            }
        }
#endif
        if (d->pending && now >= d->deadline_us)
        {
            error(b, d->session, d->pending_sequence, "uart_timeout");
#if defined(PICO_V61_CONNECTED_DUAL_B)
            if (i == BRIDGE_B)
            {
                reset_device(b, i);
                continue;
            }
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            if (i == BRIDGE_A && d->a_us_active)
                connected_a_abort(b);
#endif
            d->pending = false;
            d->opening = false;
            stop_device(b, i);
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
            if (i == BRIDGE_A)
                connected_a_invalidate(d);
#endif
            d->verified = false;
        }
        if (now - d->last_request_us >= BRIDGE_LEASE_US
#if defined(PICO_V61_CONNECTED_DUAL_B)
            && !(i == BRIDGE_B && d->pending)
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
            && !(i == BRIDGE_A && !d->running && d->a_status_safe && b->devices[BRIDGE_B].opened &&
                 b->devices[BRIDGE_B].verified &&
                 b->devices[BRIDGE_B].b_loader_mode == B_LOADER_TBOOT &&
                 now >= d->last_request_us && now - d->last_request_us < UINT64_C(20000000))
#endif
        )
        {
            error(b, d->session, d->next_request, "session_lease_expired");
            reset_device(b, i);
        }
    }
#if defined(PICO_V61_CONNECTED_DUAL_B)
    if (b->devices[BRIDGE_B].b_source_lease_active &&
        now >= b->devices[BRIDGE_B].b_source_lease_until_us)
    {
        b->devices[BRIDGE_B].b_source_lease_active = false;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        b->devices[BRIDGE_B].b_target_sim_active = false;
#endif
    }
#endif
#if defined(PICO_V61_CONNECTED_V61_A)
    if (b->devices[BRIDGE_A].running &&
#if defined(PICO_V62_CONNECTED_A)
#if defined(PICO_V76_CONNECTED_A)
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
        (b->devices[BRIDGE_A].a_output_mode == 5u
             ? (!connected_b_clone_source_lease_live(b, now) ||
                !b->devices[BRIDGE_B].b_v2_watch_active)
             :
#endif
             (b->devices[BRIDGE_A].a_output_mode == 4u
                  ? !connected_b_clone_source_lease_live(b, now)
                  : (b->devices[BRIDGE_A].a_output_mode == 3u
                         ? !connected_b_clone_source_ready(b, now, 0u)
                         : !connected_b_ready(b, now)))
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
             )
#endif
#else
        (b->devices[BRIDGE_A].a_output_mode == 3u ? !connected_b_clone_source_ready(b, now, 0u)
                                                  : !connected_b_ready(b, now))
#endif
#else
        !connected_b_ready(b, now)
#endif
    )
    {
        connected_a_abort(b);
    }
#endif
}
void bridge_connect(struct bridge *b, bool connected, uint64_t now)
{
    unsigned i;
    if (b->connected == connected)
    {
        return;
    }
    if (b->connected)
    {
        ++b->usb_disconnects;
        for (i = 0; i < 2; ++i)
        {
            reset_device(b, i);
        }
        b->q_count = 0;
        b->q_head = 0;
        b->incoming_size = 0;
        b->control_next = 0;
    }
    b->connected = connected;
    b->last_usb_us = now;
}
#if defined(PICO_V61_CONNECTED_DUAL_B)
void bridge_set_local(struct bridge *b,
                      bool (*op)(void *, unsigned, uint32_t, uint32_t, char *, size_t),
                      void *context)
{
    b->local_op = op;
    b->local_context = context;
}
#endif
void bridge_uart_error(struct bridge *b, unsigned di, uint64_t now)
{
    struct bridge_device *d;
    (void)now;
    ++b->uart_errors;
    if (di > 1)
    {
        return;
    }
    d = &b->devices[di];
    if (d->opened)
    {
        error(b, d->session, d->next_request, "uart_overrun_or_framing");
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (di == BRIDGE_A && d->a_us_active)
        connected_a_abort(b);
    connected_b_watch_abort_a(b, di);
#endif
    stop_device(b, di);
    d->verified = false;
    d->pending = false;
    d->line_size = 0;
    d->discard_line = true;
}
