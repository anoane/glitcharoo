#include "bridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#if defined(PICO_V61_CONNECTED_LEGACY_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30\n"
#elif defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#define TEST_A_IDENTITY                                                                            \
    "OK fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY                                                                      \
    "OK fw=lab_v61 ver=61 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION                                                                       \
    "OK fw=dutbus ver=30 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
static void open_a_safe(uint64_t now);
#elif defined(PICO_V78_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v78 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v78 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v78 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V77_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v77 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v77 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v77 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V76_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v76 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v76 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v76 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V75_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v75 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v75 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v75 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V74_MEASURE)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v74 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v74 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V74_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v74 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v74 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V73_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v73 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v73 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v73 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V72_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v72 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v72 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v72 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V71_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v71 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v71 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v71 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V70_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v70 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v70 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v70 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V69_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v69 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v69 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v69 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V68_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v68 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v68 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v68 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V67_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v67 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v67 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v67 profile=connected_hrtim\n"
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now);
#elif defined(PICO_V66_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v66 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v66 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v66 profile=connected_hrtim\n"
#elif defined(PICO_V65_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v65 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v65 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v65 profile=connected_hrtim\n"
#elif defined(PICO_V64_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v64 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v64 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v64 profile=connected_hrtim\n"
#elif defined(PICO_V63_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v63 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v63 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v63 profile=connected_hrtim\n"
#elif defined(PICO_V62_CONNECTED_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v62 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v62 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v62 profile=connected_hrtim\n"
#elif defined(PICO_V61_CONNECTED_V61_A)
#define TEST_A_IDENTITY "OK fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim\n"
#define TEST_A_WRONG_IDENTITY "OK fw=lab_v61 ver=61 ext=connected_a_v61 profile=connected_hrtim\n"
#define TEST_A_WRONG_VERSION "OK fw=dutbus ver=30 ext=connected_a_v61 profile=connected_hrtim\n"
#else
#define TEST_A_IDENTITY "OK fw=lab_v61 ver=61\n"
#define TEST_A_WRONG_IDENTITY "OK fw=dutbus ver=3\n"
#define TEST_A_WRONG_VERSION "OK fw=lab_v61 ver=610\n"
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#define TEST_B_IDENTITY                                                                            \
    "OK fw=tester ver=3 ext=weact_stm32g474ceu6_target_sim_dev profile=dual_mode acq=1\n"
#define TEST_B_WRONG_IDENTITY "OK fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1\n"
#elif defined(PICO_V61_CONNECTED_DUAL_B)
#define TEST_B_IDENTITY "OK fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1\n"
#define TEST_B_WRONG_IDENTITY "OK fw=monitor_v61 ver=61\n"
#else
#define TEST_B_IDENTITY "OK fw=monitor_v61 ver=61\n"
#define TEST_B_WRONG_IDENTITY "OK fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1\n"
#endif
static struct bridge b;
static char sent[4096];
static unsigned last_device;
#if defined(PICO_V61_CONNECTED_DUAL_B)
static unsigned local_last_action;
static uint32_t local_last_a;
static uint32_t local_last_b;
static bool local_cb(void *context, unsigned action, uint32_t a, uint32_t c, char *answer,
                     size_t capacity)
{
    (void)context;
    local_last_action = action;
    local_last_a = a;
    local_last_b = c;
    return snprintf(answer, capacity, "{\"ok\":true,\"local_action\":%u}", action) > 0;
}
#endif
static void send_cb(void *ctx, unsigned dev, const char *s, size_t n)
{
    (void)ctx;
    assert(strlen(sent) + n < sizeof sent);
    strncat(sent, s, n);
    last_device = dev;
}
static void feed(uint32_t s, uint32_t q, const char *json, uint64_t now)
{
    uint8_t f[BRIDGE_FRAME_MAX];
    size_t n = bridge_encode(f, sizeof f, 1, s, q, json);
    assert(n);
    bridge_usb_feed(&b, f, n, now);
}
static void uart(unsigned d, const char *s, uint64_t now)
{
#if defined(PICO_V63_CONNECTED_A)
    if (d == BRIDGE_A && !strcmp(sent, "ST?\n") && !strstr(s, "dac_on="))
    {
        char status[256];
        size_t length = strlen(s);
        assert(length > 0u && s[length - 1u] == '\n' && length + 9u < sizeof status);
        memcpy(status, s, length - 1u);
        memcpy(status + length - 1u, " dac_on=0\n", 10u);
        bridge_uart_feed(&b, d, (const uint8_t *)status, length + 9u, now);
        return;
    }
#endif
    bridge_uart_feed(&b, d, (const uint8_t *)s, strlen(s), now);
}
static const char *reply(void)
{
    const struct bridge_packet *p = bridge_peek(&b);
    assert(p);
    static char s[BRIDGE_MAX_PAYLOAD + 1];
    unsigned n = (unsigned)p->bytes[16] | ((unsigned)p->bytes[17] << 8u);
    memcpy(s, p->bytes + 20, n);
    s[n] = 0;
    return s;
}
static void drain(void)
{
    while (bridge_peek(&b))
    {
        bridge_pop(&b);
    }
}
static void init(void)
{
    memset(sent, 0, sizeof sent);
    bridge_init(&b, 42, 0, send_cb, NULL);
#if defined(PICO_V61_CONNECTED_DUAL_B)
    local_last_action = 0u;
    local_last_a = 0u;
    local_last_b = 0u;
    bridge_set_local(&b, local_cb, NULL);
#endif
    bridge_connect(&b, true, 0);
}
static void open_b(void)
{
    feed(101, 0, "{\"op\":\"open\",\"device\":\"B\"}", 10);
    assert(last_device == 1);
    assert(!strcmp(sent, "ID?\n"));
    uart(1, TEST_B_IDENTITY, 20);
    assert(b.devices[1].verified);
    assert(strstr(reply(), "uart_hex"));
    drain();
    sent[0] = 0;
}
static void test_crc(void)
{
    assert(bridge_crc32("123456789", 9) == 0xcbf43926);
    uint8_t f[128];
    size_t n = bridge_encode(f, sizeof f, 1, 0, 0, "{\"op\":\"hello\"}");
    assert(n == 38);
    init();
    for (size_t i = 0; i < n; ++i)
    {
        bridge_usb_feed(&b, f + i, 1, 1);
    }
    assert(strstr(reply(), "pico_v61"));
    drain();
    init();
    f[n - 1] = (uint8_t)((unsigned)f[n - 1] ^ 1u);
    bridge_usb_feed(&b, f, n, 1);
    assert(b.crc_errors == 1);
    assert(strstr(reply(), "crc"));
}
static void test_session(void)
{
    init();
    open_b();
    feed(101, 1, "{\"op\":\"configure\",\"mask\":7,\"interval_ms\":20,\"oversample\":4}", 30);
    assert(!strcmp(sent, "ACQ CONFIG 7 20 4\n"));
    uart(1, "OK command=CONFIG mask=7 interval_ms=20 samples=4\n", 40);
    drain();
    feed(101, 2, "{\"op\":\"start\",\"mode\":\"finite\",\"frames\":20,\"duration_ms\":1000}", 50);
    uart(1, "R capture=1 seq=0\n", 60);
    assert(b.devices[1].pending);
    assert(bridge_peek(&b)->bytes[5] == 3);
    bridge_pop(&b);
    uart(1, "OK command=START capture=1 mode=finite goal=20 duration_ms=1000\n", 70);
    assert(!b.devices[1].pending);
    drain();
    feed(101, 3, "{\"op\":\"stop\"}", 80);
    uart(1, "E capture=1 complete=0\n", 90);
    uart(1, "OK stopped=1\n", 100);
    assert(b.q_count == 2);
    drain();
    feed(101, 4, "{\"op\":\"close\"}", 110);
    assert(!b.devices[1].opened);
    drain();
    feed(101, 0, "{\"op\":\"open\",\"device\":\"B\"}", 120);
    assert(strstr(reply(), "session_reused"));
}
static void test_whitelist(void)
{
    init();
    open_b();
    feed(101, 1, "{\"op\":\"forward\",\"command\":\"PLAY\"}", 30);
    assert(strstr(reply(), "unsupported"));
    assert(!*sent);
    drain();
    feed(101, 2, "{\"op\":\"configure\",\"mask\":7,\"interval_ms\":1,\"oversample\":16}", 40);
    assert(strstr(reply(), "unsupported"));
    assert(!*sent);
    drain();
    feed(101, 3,
         "{\"op\":\"configure\",\"mask\":7,\"interval_ms\":20,\"oversample\":16,\"extra\":1}", 50);
    assert(!*sent);
    drain();
    feed(101, 4, "{\"op\":\"query\",\"query\":\"identity\",\"query\":\"status\"}", 60);
    assert(strstr(reply(), "invalid_json"));
}
static void test_faults(void)
{
    init();
    feed(3, 0, "{\"op\":\"open\",\"device\":\"B\"}", 1);
    uart(1, "OK fw=monitor_v60 ver=60\n", 2);
    assert(!b.devices[1].verified);
    assert(strstr(reply(), "mismatch"));
    drain();
    init();
    open_b();
    feed(101, 1, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 30);
    assert(b.devices[1].running);
    bridge_connect(&b, false, 40);
    assert(strstr(sent, "ACQ STOP\n"));
    assert(!b.devices[1].opened);
    assert(b.usb_disconnects == 1);
    assert(!b.q_count);
    init();
    open_b();
    feed(101, 1, "{\"op\":\"query\",\"query\":\"status\"}", 30);
    bridge_tick(&b, 30 + BRIDGE_TIMEOUT_US);
    assert(strstr(reply(), "uart_timeout"));
    assert(!b.devices[1].verified);
}
static void test_start_rejection(void)
{
    init();
    open_b();
    feed(101, 1, "{\"op\":\"start\",\"mode\":\"finite\",\"frames\":2,\"duration_ms\":10}", 30);
    assert(b.devices[1].running);
    uart(1, "ERR code=config\n", 40);
    assert(!b.devices[1].running);
    drain();
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"configure\",\"mask\":1,\"interval_ms\":100,\"oversample\":1}", 50);
    assert(!strcmp(sent, "ACQ CONFIG 1 100 1\n"));
}
static void test_queue(void)
{
    init();
    open_b();
    for (unsigned i = 0; i < 40; ++i)
    {
        uart(1, "R capture=1 seq=0\n", 100 + i);
    }
    assert(b.q_count == 30);
    assert(b.dropped_packets == 10);
    assert(b.devices[1].data_sequence == 40);
    feed(0, 0, "{\"op\":\"diagnostics\"}", 200);
    assert(b.q_count == 31);
    drain();
    bridge_tick(&b, BRIDGE_LEASE_US + 30);
    assert(!b.devices[1].opened);
    assert(strstr(reply(), "lease_expired"));
}
static void test_two_devices(void)
{
    init();
    open_b();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 30);
    uart(0, TEST_A_IDENTITY, 40);
    assert(b.devices[0].verified && b.devices[1].verified);
    drain();
    sent[0] = 0;
    feed(202, 1, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 50);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    feed(202, 2, "{\"op\":\"query\",\"query\":\"status\"}", 60);
    assert(last_device == 0);
    assert(!strcmp(sent, "ST?\n"));
    uart(1, "R capture=1 seq=0\n", 70);
    assert(b.devices[0].pending);
#if defined(PICO_V61_CONNECTED_V61_A)
    uart(0, "OK armed=0 out=0 flt=0 pa9=1 pa10=0 prot_state=1 unwired=0\n", 80);
#else
    uart(0, "OK state=IDLE\n", 80);
#endif
    assert(!b.devices[0].pending);
}
static void test_a_profile(void)
{
    init();
    feed(0, 0, "{\"op\":\"hello\"}", 1);
#if defined(PICO_V61_CONNECTED_LEGACY_A)
    assert(strstr(reply(), "\"a_baud\":921600"));
    assert(strstr(reply(), "\"a_expected\":\"dutbus\""));
    assert(strstr(reply(), "\"a_version\":3"));
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_legacy\""));
    assert(strstr(reply(), "\"a_role\":\"connected_hrtim\""));
#elif defined(PICO_V61_CONNECTED_V61_A)
    assert(strstr(reply(), "\"a_baud\":921600"));
    assert(strstr(reply(), "\"a_expected\":\"dutbus\""));
    assert(strstr(reply(), "\"a_version\":3"));
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"weact_stm32g474ceu6_fi_dev\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev "
                           "profile=connected_hrtim\""));
#elif defined(PICO_V78_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v78_measure\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v78 "));
#elif defined(PICO_V77_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v77_measure\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v77 "));
#elif defined(PICO_V76_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v76_measure\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v76 "));
#elif defined(PICO_V75_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v75_measure\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v75 "));
#elif defined(PICO_V74_MEASURE)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v74_measure\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v74 "));
#elif defined(PICO_V74_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v74\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v74 "));
#elif defined(PICO_V73_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v73\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v73 "));
#elif defined(PICO_V72_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v72\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v72 "));
#elif defined(PICO_V71_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v71\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v71 "));
#elif defined(PICO_V70_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v70\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v70 "));
#elif defined(PICO_V69_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v69\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v69 "));
#elif defined(PICO_V68_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v68\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v68 "));
#elif defined(PICO_V67_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v67\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v67 "));
#elif defined(PICO_V66_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v66\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v66 "));
#elif defined(PICO_V65_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v65\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v65 "
                           "profile=connected_hrtim\""));
#elif defined(PICO_V64_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v64\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v64 "
                           "profile=connected_hrtim\""));
#elif defined(PICO_V63_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v63\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v63 "
                           "profile=connected_hrtim\""));
#elif defined(PICO_V62_CONNECTED_A)
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v62\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v62 "
                           "profile=connected_hrtim\""));
#else
    assert(strstr(reply(), "\"a_profile\":\"connected_v43_v61\""));
    assert(strstr(reply(), "\"a_identity_tokens\":\"fw=dutbus ver=3 ext=connected_a_v61 "
                           "profile=connected_hrtim\""));
#endif
    assert(strstr(reply(), "\"a_control\":true"));
    assert(strstr(reply(), "\"measurement_only\":false"));
#else
    assert(strstr(reply(), "\"a_baud\":115200"));
    assert(strstr(reply(), "\"a_expected\":\"lab_v61\""));
    assert(!strstr(reply(), "\"a_profile\""));
    assert(strstr(reply(), "\"measurement_only\":true"));
#endif
    drain();

    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    assert(!strcmp(sent, "ID?\n"));
    uart(0, TEST_A_WRONG_IDENTITY, 20);
    assert(!b.devices[0].verified);
    assert(strstr(reply(), "firmware_identity_mismatch"));
    drain();

#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(0, "OK fw=dutbus ver=3 ext=connected_a_v78 profile=connected_hrtim\n", 20);
    assert(!b.devices[0].verified);
    assert(strstr(reply(), "firmware_identity_mismatch"));
    drain();
#endif

    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(0, TEST_A_WRONG_VERSION, 20);
    assert(!b.devices[0].verified);
    assert(strstr(reply(), "firmware_identity_mismatch"));
    drain();

#if defined(PICO_V61_CONNECTED_V61_A)
    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(0, "OK fw=dutbus ver=3 ext=connected_a_v61 profile=standalone\n", 20);
    assert(!b.devices[0].verified);
    assert(strstr(reply(), "firmware_identity_mismatch"));
    drain();

    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(0, "OK fw=dutbus ver=3 ext=connected_a_v610 profile=connected_hrtim\n", 20);
    assert(!b.devices[0].verified);
    assert(strstr(reply(), "firmware_identity_mismatch"));
    drain();
#endif

    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(0, TEST_A_IDENTITY, 20);
    assert(b.devices[0].verified);
    drain();
    sent[0] = 0;
    feed(202, 1, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 30);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
#if !defined(PICO_V61_CONNECTED_V61_A)
    drain();
    feed(202, 2, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":1}", 31);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
#endif
}
#if defined(PICO_V61_CONNECTED_V61_A)
static void a_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now)
{
    sent[0] = 0;
    feed(202, sequence, json, now);
    if (strcmp(sent, command))
        fprintf(stderr, "A command mismatch: got '%s', expected '%s', reply '%s'\n", sent, command,
                reply());
    assert(!strcmp(sent, command));
    uart(BRIDGE_A, line, now + 1u);
    if (!strstr(reply(), "uart_hex"))
        fprintf(stderr, "A reply mismatch: seq %u command '%s' line '%s' reply '%s'\n",
                (unsigned)sequence, command, line, reply());
    assert(strstr(reply(), "uart_hex"));
    drain();
}
static void prepare_connected_program(bool pa10_high)
{
    char record[192];
    const char *status = pa10_high ? "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0\n"
                                   : "OK armed=0 out=0 flt=0 pa9=1 pa10=0 prot_state=1 unwired=0\n";
    const char *base = "R capture=1 seq=0 frame=0 channel=0 tick_us=1000000 raw=1000 "
                       "ref=1500 bits=2 samples=1";
    init();
    open_b();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 30);
    assert(!strcmp(sent, "ID?\n"));
    uart(BRIDGE_A, TEST_A_IDENTITY, 31);
    assert(b.devices[BRIDGE_A].verified);
    drain();
    sent[0] = 0;
    feed(101, 1, "{\"op\":\"configure\",\"mask\":7,\"interval_ms\":100,\"oversample\":1}", 40);
    uart(BRIDGE_B, "OK command=CONFIG mask=7 interval_ms=100 samples=1\n", 41);
    drain();
    feed(101, 2, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":10000}", 50);
    uart(BRIDGE_B, "OK command=START capture=1 mode=stream goal=0 duration_ms=10000\n", 51);
    drain();
    snprintf(record, sizeof record, "%s crc=%08x\n", base,
             (unsigned)bridge_crc32(base, strlen(base)));
    uart(BRIDGE_B, record, 60);
    drain();
    a_step(1, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n", status, 70);
    a_step(2, "{\"op\":\"set_period\",\"period_counts\":8059}", "PER 8059\n",
           "OK per=8059 f_mHz=21000000 f_Hz=21000\n", 80);
    a_step(3, "{\"op\":\"set_limits\",\"min_counts\":96,\"max_counts\":7963}", "LIM 96 7963\n",
           "OK lo=96 hi=7963\n", 90);
    a_step(4, "{\"op\":\"table_begin\",\"bank\":0,\"length\":2}", "WAVE_TABLE_BEGIN 0 2\n", "OK\n",
           100);
    a_step(5, "{\"op\":\"table_set\",\"bank\":0,\"index\":0,\"value\":2048}",
           "WAVE_TABLE_SET 0 0 2048\n", "OK\n", 110);
    a_step(6, "{\"op\":\"table_set\",\"bank\":0,\"index\":1,\"value\":4095}",
           "WAVE_TABLE_SET 0 1 4095\n", "OK\n", 120);
    a_step(7, "{\"op\":\"table_commit\",\"bank\":0,\"crc\":714041679}",
           "WAVE_TABLE_COMMIT 0 714041679\n", "OK\n", 130);
    a_step(8, "{\"op\":\"program_begin\",\"segments\":1}", "PROGRAM_BEGIN 1\n", "OK\n", 140);
    a_step(9,
           "{\"op\":\"program_segment\",\"index\":0,\"bank\":0,\"period_ms\":200,"
           "\"low_code\":128,\"high_code\":3967,\"phase\":0,\"interpolation\":1,"
           "\"repetitions\":2,\"duration_ms\":400}",
           "PROGRAM_SEG 0 0 200 128 3967 0 1 2 400\n", "OK\n", 150);
    a_step(10, "{\"op\":\"program_commit\"}", "PROGRAM_COMMIT\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=0 complete=0 armed=0 out=0 unwired=0\n",
           160);
    a_step(11, "{\"op\":\"program_status\"}", "PROGRAM?\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=0 complete=0 armed=0 out=0 unwired=0\n",
           170);
    a_step(12, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n", status, 180);
    assert(b.devices[BRIDGE_A].a_program_ready);
    assert(b.devices[BRIDGE_A].a_program_readback);
    assert(b.devices[BRIDGE_A].a_status_safe);
}
static void test_connected_control(void)
{
    prepare_connected_program(false);
    sent[0] = 0;
    feed(202, 13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":1}", 200);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].running = false;
    feed(202, 14, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}", 210);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].running = true;
    a_step(15, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}",
           "RUN_PROGRAM 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=0\n",
           220);
    assert(b.devices[BRIDGE_A].running);
    a_step(16, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 230);
    assert(!b.devices[BRIDGE_A].running);
    assert(!b.devices[BRIDGE_A].a_program_ready);
    a_step(17, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=0 prot_state=1 unwired=0\n", 240);
    a_step(18, "{\"op\":\"set_period\",\"period_counts\":8059}", "PER 8059\n",
           "OK per=8059 f_mHz=21000000 f_Hz=21000\n", 250);
    a_step(19, "{\"op\":\"set_limits\",\"min_counts\":96,\"max_counts\":7963}", "LIM 96 7963\n",
           "OK lo=96 hi=7963\n", 260);
    sent[0] = 0;
    feed(202, 20, "{\"op\":\"run_hrpwm\",\"duty_code\":2048,\"lease_ms\":1000}", 270);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    a_step(21, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=0 prot_state=1 unwired=0\n", 280);
    a_step(22, "{\"op\":\"run_hrpwm\",\"duty_code\":2048,\"lease_ms\":1000}",
           "RUN_HRPWM 2048 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit per=8059 cmp=4030 "
           "code=2048 lease_ms=1000 armed=1 out=1 unwired=0\n",
           290);
    assert(b.devices[BRIDGE_A].running);
    a_step(23, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 300);
}
static void test_connected_abort(void)
{
    char bad_record[192];
    char gap_record[192];
    const char *base = "R capture=1 seq=1";
    const char *gap_base = "R capture=1 seq=2 frame=0 channel=0 tick_us=1001000 raw=1000 "
                           "ref=1500 bits=2 samples=1";
    prepare_connected_program(false);
    sent[0] = 0;
    feed(202, 13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}", 200);
    assert(!strcmp(sent, "RUN_PROGRAM 1000\n"));
    sent[0] = 0;
    feed(202, 14, "{\"op\":\"stop\"}", 201);
    assert(!strcmp(sent, "STOP\n"));
    assert(strstr(reply(), "stop_sent_unconfirmed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(false);
    a_step(13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}",
           "RUN_PROGRAM 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=0\n",
           200);
    sent[0] = 0;
    snprintf(bad_record, sizeof bad_record, "%s crc=00000000\n", base);
    uart(BRIDGE_B, bad_record, 210);
    assert(strstr(sent, "STOP\n"));
    assert(!b.devices[BRIDGE_A].verified);
    assert(!b.devices[BRIDGE_A].running);
    drain();

    prepare_connected_program(false);
    a_step(13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}",
           "RUN_PROGRAM 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=0\n",
           200);
    sent[0] = 0;
    snprintf(gap_record, sizeof gap_record, "%s crc=%08x\n", gap_base,
             (unsigned)bridge_crc32(gap_base, strlen(gap_base)));
    uart(BRIDGE_B, gap_record, 210);
    assert(strstr(sent, "STOP\n"));
    assert(b.b_interlock_failed);
    assert(!b.devices[BRIDGE_A].running);
    drain();

    prepare_connected_program(false);
    a_step(13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}",
           "RUN_PROGRAM 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=0\n",
           200);
    sent[0] = 0;
    bridge_tick(&b, UINT64_C(900000));
    assert(strstr(sent, "STOP\n"));
    assert(!b.devices[BRIDGE_A].running);
    drain();

    prepare_connected_program(false);
    a_step(13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}",
           "RUN_PROGRAM 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=0\n",
           200);
    sent[0] = 0;
    bridge_connect(&b, false, 210);
    assert(strstr(sent, "STOP\n"));
    assert(!b.devices[BRIDGE_A].opened);

    prepare_connected_program(false);
    a_step(13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}",
           "RUN_PROGRAM 1000\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=0\n",
           200);
    sent[0] = 0;
    feed(202, 14, "{\"op\":\"stop\"}", 210);
    assert(!strcmp(sent, "STOP\n"));
    uart(BRIDGE_A, "OK armed=0 out=0 pa9=0 unwired=0\n", 211);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
}
static void test_connected_validation(void)
{
    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(BRIDGE_A, TEST_A_IDENTITY, 11);
    drain();
    a_step(1, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=0 prot_state=1 unwired=0\n", 20);
    a_step(2, "{\"op\":\"set_period\",\"period_counts\":8059}", "PER 8059\n",
           "OK per=8059 f_mHz=21000000 f_Hz=21000\n", 30);
    a_step(3, "{\"op\":\"set_limits\",\"min_counts\":96,\"max_counts\":7963}", "LIM 96 7963\n",
           "OK lo=96 hi=7963\n", 40);
    a_step(4, "{\"op\":\"table_begin\",\"bank\":0,\"length\":2}", "WAVE_TABLE_BEGIN 0 2\n", "OK\n",
           50);
    a_step(5, "{\"op\":\"table_set\",\"bank\":0,\"index\":0,\"value\":2048}",
           "WAVE_TABLE_SET 0 0 2048\n", "OK\n", 60);
    sent[0] = 0;
    feed(202, 6, "{\"op\":\"table_commit\",\"bank\":0,\"crc\":714041679}", 70);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    a_step(7, "{\"op\":\"table_set\",\"bank\":0,\"index\":1,\"value\":4095}",
           "WAVE_TABLE_SET 0 1 4095\n", "OK\n", 80);
    sent[0] = 0;
    feed(202, 8, "{\"op\":\"table_commit\",\"bank\":0,\"crc\":1}", 90);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    a_step(9, "{\"op\":\"table_commit\",\"bank\":0,\"crc\":714041679}",
           "WAVE_TABLE_COMMIT 0 714041679\n", "OK\n", 100);
    a_step(10, "{\"op\":\"program_begin\",\"segments\":1}", "PROGRAM_BEGIN 1\n", "OK\n", 110);
    sent[0] = 0;
    feed(202, 11,
         "{\"op\":\"program_segment\",\"index\":0,\"bank\":0,\"period_ms\":200,"
         "\"low_code\":0,\"high_code\":3967,\"phase\":0,\"interpolation\":1,"
         "\"repetitions\":2,\"duration_ms\":400}",
         120);
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    a_step(12,
           "{\"op\":\"program_segment\",\"index\":0,\"bank\":0,\"period_ms\":200,"
           "\"low_code\":128,\"high_code\":3967,\"phase\":0,\"interpolation\":1,"
           "\"repetitions\":2,\"duration_ms\":400}",
           "PROGRAM_SEG 0 0 200 128 3967 0 1 2 400\n", "OK\n", 130);
    sent[0] = 0;
    feed(202, 13, "{\"op\":\"program_commit\"}", 140);
    assert(!strcmp(sent, "PROGRAM_COMMIT\n"));
    uart(BRIDGE_A,
         "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
         "duration_ms=400 crc=1 running=0 complete=0 armed=0 out=0 unwired=0\n",
         141);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    assert(!b.devices[BRIDGE_A].a_program_ready);
    assert(strstr(sent, "STOP\n"));
}
static void test_connected_lease(void)
{
    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(BRIDGE_A, TEST_A_IDENTITY, 11);
    drain();
    sent[0] = 0;
    feed(202, 1, "{\"op\":\"forward\",\"command\":\"KEEP\"}", UINT64_C(4000000));
    assert(!*sent);
    assert(strstr(reply(), "unsupported"));
    drain();
    bridge_tick(&b, BRIDGE_LEASE_US + 11u);
    assert(!b.devices[BRIDGE_A].opened);

    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(BRIDGE_A, TEST_A_IDENTITY, 11);
    drain();
    feed(202, 1, "{\"op\":\"keepalive\"}", UINT64_C(4000000));
    assert(strstr(reply(), "lease_ms"));
    drain();
    bridge_tick(&b, BRIDGE_LEASE_US + 11u);
    assert(b.devices[BRIDGE_A].opened);
}
static void test_connected_unwired_program(void)
{
    prepare_connected_program(true);
    sent[0] = 0;
    feed(202, 13, "{\"op\":\"run_program\",\"lease_ms\":1000,\"program_crc\":4209850272}", 200);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(202, 14, "{\"op\":\"run_program_unwired\",\"lease_ms\":1000,\"program_crc\":4209850272}",
         210);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(202, 15,
         "{\"op\":\"run_program_unwired\",\"lease_ms\":1000,\"program_crc\":4209850272,"
         "\"ack_reduced_protection\":0}",
         220);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(16,
           "{\"op\":\"run_program_unwired\",\"lease_ms\":1000,\"program_crc\":4209850272,"
           "\"ack_reduced_protection\":1}",
           "RUN_PROGRAM_UNWIRED 1000 1\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=1\n",
           230);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    a_step(17, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=1 out=1 flt=0 pa9=0 pa10=1 prot_state=1 unwired=1\n", 240);
    a_step(18, "{\"op\":\"program_status\"}", "PROGRAM?\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=1 complete=0 armed=1 out=1 unwired=1\n",
           250);
    a_step(19, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 260);
    assert(!b.devices[BRIDGE_A].running && !b.devices[BRIDGE_A].a_output_unwired);
}
static void test_connected_preset_program(void)
{
    const char *profile =
        "OK profile=connected_hrtim output_unit=duty_code_12bit mode=PROGRAM ready=1 "
        "per=8059 lo=96 hi=7963 crc=4209850272 duration_ms=400 running=0 complete=0 "
        "cancelled=0 armed=0 out=0 unwired=0 lease_ms=0\n";
    prepare_connected_program(true);
    a_step(13, "{\"op\":\"preset_program\"}", "PRESET PROGRAM\n", profile, 200);
    assert(b.devices[BRIDGE_A].a_preset_confirmed);
    assert(!b.devices[BRIDGE_A].a_preset_readback);
    sent[0] = 0;
    feed(202, 14, "{\"op\":\"play_unwired\",\"lease_ms\":1000,\"ack_reduced_protection\":1}", 210);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(15, "{\"op\":\"profile_status\"}", "PROFILE?\n", profile, 220);
    assert(b.devices[BRIDGE_A].a_preset_readback);
    a_step(16, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0\n", 230);
    sent[0] = 0;
    feed(202, 17, "{\"op\":\"play_unwired\",\"lease_ms\":1000}", 240);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(18, "{\"op\":\"play_unwired\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "PLAY_UNWIRED 1000 1\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit mode=PROGRAM ready=1 "
           "per=8059 lo=96 hi=7963 crc=4209850272 duration_ms=400 running=1 complete=0 "
           "cancelled=0 armed=1 out=1 unwired=1 lease_ms=1000\n",
           250);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    a_step(19, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 260);
}
static void test_connected_preset_hrpwm(void)
{
    const char *profile =
        "OK profile=connected_hrtim output_unit=duty_code_12bit mode=HRPWM ready=1 "
        "per=8059 lo=96 hi=7963 code=2048 cmp=4030 armed=0 out=0 unwired=0 lease_ms=0\n";
    prepare_connected_program(true);
    a_step(13, "{\"op\":\"preset_hrpwm\",\"duty_code\":2048}", "PRESET HRPWM 2048\n", profile, 200);
    a_step(14, "{\"op\":\"profile_status\"}", "PROFILE?\n", profile, 210);
    a_step(15, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0\n", 220);
    a_step(16, "{\"op\":\"play_unwired\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "PLAY_UNWIRED 1000 1\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit mode=HRPWM ready=1 "
           "per=8059 lo=96 hi=7963 code=2048 cmp=4030 armed=1 out=1 unwired=1 lease_ms=1000\n",
           230);
    assert(b.devices[BRIDGE_A].running);
    a_step(17, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 240);
}
static void test_connected_unwired_hrpwm(void)
{
    prepare_connected_program(true);
    sent[0] = 0;
    feed(202, 13, "{\"op\":\"run_hrpwm\",\"duty_code\":2048,\"lease_ms\":1000}", 200);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(14,
           "{\"op\":\"run_hrpwm_unwired\",\"duty_code\":2048,\"lease_ms\":1000,"
           "\"ack_reduced_protection\":1}",
           "RUN_HRPWM_UNWIRED 2048 1000 1\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit per=8059 cmp=4030 "
           "code=2048 lease_ms=1000 armed=1 out=1 unwired=1\n",
           210);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    sent[0] = 0;
    feed(202, 15, "{\"op\":\"program_status\"}", 220);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(16, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 230);
}
#if defined(PICO_V62_CONNECTED_A)
static void test_connected_clone(void)
{
    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    a_step(13, "{\"op\":\"clone_status\"}", "FI_CLONE?\n",
           "OK mode=stable_pwm_in_snapshot ready=0 samples=0 miss=0 extra=0 "
           "overrun=0 per=0 cmp=0\n",
           200);
    a_step(14, "{\"op\":\"clone_capture\",\"duration_ms\":2}", "FI_CLONE_CAPTURE 2\n",
           "OK mode=stable_pwm_in_snapshot ready=1 samples=1000 miss=0 extra=0 "
           "overrun=0 per=8064 cmp=2419\n",
           210);
    sent[0] = 0;
    feed(202, 15,
         "{\"op\":\"clone_run_unwired\",\"duration_ms\":2,"
         "\"delta_counts\":100,\"direction\":\"down\",\"lease_ms\":1000}",
         215);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(16,
           "{\"op\":\"clone_run_unwired\",\"duration_ms\":2,"
           "\"delta_counts\":100,\"direction\":\"down\",\"lease_ms\":1000,"
           "\"ack_reduced_protection\":1}",
           "FI_CLONE_RUN_UNWIRED 2 -100 1000 1\n",
           "OK mode=stable_pwm_in_snapshot per=8064 captured_cmp=2419 delta_counts=-100 "
           "out_cmp=2319 lease_ms=1000 samples=1000 armed=1 out=1 unwired=1\n",
           220);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    sent[0] = 0;
    feed(101, 3, "{\"op\":\"v2_meter\",\"source\":\"LINE\",\"selector\":900,\"duration_ms\":30}",
         222);
    assert(!strcmp(sent, "MET LINE 900 30\n"));
    bridge_tick(&b, 223);
    assert(b.devices[BRIDGE_A].running);
    uart(BRIDGE_B, "OK f_mHz=675000000 duty_ppm=390000 edges=20250 f_Hz=675000\n", 224);
    assert(strstr(reply(), "uart_hex"));
    assert(b.devices[BRIDGE_A].running);
    drain();
#if defined(PICO_V74_MEASURE)
    sent[0] = 0;
    feed(101, 4,
         "{\"op\":\"v2_delay\",\"reference\":\"GPU\",\"signal\":\"LINE\","
         "\"edge\":\"R\",\"selector\":900,\"duration_ms\":100}",
         225);
    assert(!strcmp(sent, "DLY GPU LINE R 900 100\n"));
    bridge_tick(&b, 226);
    assert(b.devices[BRIDGE_A].running);
    uart(BRIDGE_B, "OK n=10 per_mean=1000 dly_mean=500 snap=2\n", 227);
    drain();
    sent[0] = 0;
    feed(101, 5,
         "{\"op\":\"v2_capture\",\"source\":\"LINE\",\"selector\":900,"
         "\"duration_ms\":100}",
         228);
    assert(!strcmp(sent, "CAP LINE 900 100\n"));
    bridge_tick(&b, 229);
    assert(b.devices[BRIDGE_A].running);
    uart(BRIDGE_B, "OK n=10 per_mean=1000 snap=2\n", 230);
    drain();
    assert(b.devices[BRIDGE_A].running);
#endif
    a_step(17, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 231);
#if defined(PICO_V75_CONNECTED_A)
    a_step(18, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 232);
    sent[0] = 0;
    feed(202, 19,
         "{\"op\":\"clone_sync_unwired\",\"duration_ms\":2,\"delta_counts\":1,"
         "\"direction\":\"up\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
         233);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(20,
           "{\"op\":\"clone_sync_unwired\",\"duration_ms\":2,\"delta_counts\":0,"
           "\"direction\":\"up\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "FI_CLONE_SYNC_UNWIRED 2 0 1000 1\n",
           "OK mode=pwm_in_event_edge_replay per=8064 captured_cmp=2419 delta_counts=0 "
           "out_cmp=0 lease_ms=1000 samples=1000 armed=1 out=1 unwired=1\n",
           234);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    a_step(21, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 235);
    a_step(22, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 236);
    sent[0] = 0;
    feed(202, 23,
         "{\"op\":\"clone_shift_unwired\",\"duration_ms\":2,\"delta_counts\":95,"
         "\"direction\":\"up\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
         237);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(24,
           "{\"op\":\"clone_shift_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
           "\"direction\":\"up\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "FI_CLONE_SHIFT_UNWIRED 2 400 1000 1\n",
           "OK mode=pwm_in_edge_shift per=8064 timeout_per=16128 captured_cmp=2419 "
           "delta_counts=400 out_cmp=400 lease_ms=1000 samples=1000 armed=1 out=1 unwired=1\n",
           238);
    a_step(25, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 239);
    a_step(26, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 240);
    a_step(27,
           "{\"op\":\"clone_shift_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
           "\"direction\":\"down\",\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "FI_CLONE_SHIFT_UNWIRED 2 -400 1000 1\n",
           "OK mode=pwm_in_edge_shift per=8064 timeout_per=16128 captured_cmp=2419 "
           "delta_counts=-400 out_cmp=7664 lease_ms=1000 samples=1000 armed=1 out=1 unwired=1\n",
           241);
    a_step(28, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 242);
#endif
}
#if defined(PICO_V76_CONNECTED_A)
static void test_connected_clone_train(void)
{
    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    a_step(13, "{\"op\":\"clone_train_status\"}", "FI_CLONE_TRAIN?\n",
           "OK mode=pwm_in_edge_shift_train prepared=0 active=0 phase=0 completed=0 count=0 "
           "total_ms=0 armed=0 out=0\n",
           200);
    sent[0] = 0;
    feed(202, 14,
         "{\"op\":\"clone_train_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
         "\"direction\":\"up\",\"delay_ms\":100,\"width_ms\":100,\"interval_ms\":100,"
         "\"count\":2,\"lease_ms\":500}",
         201);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(15,
           "{\"op\":\"clone_train_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
           "\"direction\":\"up\",\"delay_ms\":100,\"width_ms\":100,\"interval_ms\":100,"
           "\"count\":2,\"lease_ms\":500,\"ack_reduced_protection\":1}",
           "FI_CLONE_TRAIN_UNWIRED 2 400 100 100 100 2 500 1\n",
           "OK mode=pwm_in_edge_shift_train per=8064 timeout_per=16128 captured_cmp=2419 "
           "delta_counts=400 shift_cmp=400 delay_ms=100 width_ms=100 interval_ms=100 "
           "count=2 lease_ms=500 samples=1000 armed=1 out=1 unwired=1\n",
           202);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    a_step(16, "{\"op\":\"clone_train_status\"}", "FI_CLONE_TRAIN?\n",
           "OK mode=pwm_in_edge_shift_train prepared=1 active=1 phase=2 completed=0 count=2 "
           "total_ms=400 armed=1 out=1\n",
           203);
    b_step(3,
           "{\"op\":\"v2_capture\",\"source\":\"LINE\",\"selector\":900,"
           "\"duration_ms\":100}",
           "CAP LINE 900 100\n", "OK n=10 per_mean=1000 snap=2\n", 203);
    assert(b.devices[BRIDGE_A].running);
    b.devices[BRIDGE_B].b_v2_log_total = 1100u;
    b.devices[BRIDGE_B].b_v2_log_interval_ms = 1u;
    b_step(4, "{\"op\":\"v2_log_status\"}", "LOG?\n",
           "OK on=0 kind=DUTY every=1 n=1100 got=1100 m=16 vdda=3300 ovr=0 mod_ms=-1 "
           "first_ms=100\n",
           203);
    assert(b.devices[BRIDGE_A].running);
    a_step(17, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 204);
    a_step(18, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 205);
    a_step(19,
           "{\"op\":\"clone_train_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
           "\"direction\":\"down\",\"delay_ms\":100,\"width_ms\":100,\"interval_ms\":100,"
           "\"count\":2,\"lease_ms\":500,\"ack_reduced_protection\":1}",
           "FI_CLONE_TRAIN_UNWIRED 2 -400 100 100 100 2 500 1\n",
           "OK mode=pwm_in_edge_shift_train per=8064 timeout_per=16128 captured_cmp=2419 "
           "delta_counts=-400 shift_cmp=7664 delay_ms=100 width_ms=100 interval_ms=100 "
           "count=2 lease_ms=500 samples=1000 armed=1 out=1 unwired=1\n",
           206);
    bridge_tick(&b, 600000u);
    assert(b.devices[BRIDGE_A].running);
    a_step(20, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 600001u);
    uart(BRIDGE_A, "OK stray=1\n", 600002u);
    assert(strstr(reply(), "unexpected_uart_line"));
    assert(strstr(reply(), "uart_hex_prefix"));
    drain();
}
#endif
#endif
#if defined(PICO_V78_CONNECTED_A)
static void test_connected_clone_sweep(void)
{
    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b_step(3, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=1 drive=1 passive=0 source_lease_active=1 acq_busy=0 dacs=1000 "
           "dacg=-1\n",
           200u);
    assert(b.devices[BRIDGE_B].b_gpu_on);
    a_step(13, "{\"op\":\"clone_sweep_status\"}", "FI_CLONE_SWEEP?\n",
           "OK mode=pwm_in_edge_shift_sweep configured=0 committed=0 active=0 result=0 "
           "error=0 total=0 attempted=0 armed=0 out=0\n",
           200u);
    sent[0] = 0;
    feed(202u, 14u,
         "{\"op\":\"clone_sweep_base_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
         "\"direction\":\"up\",\"delay_ms\":100,\"width_ms\":100,\"interval_ms\":100,"
         "\"count\":1,\"lease_ms\":400}",
         201u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(15,
           "{\"op\":\"clone_sweep_base_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
           "\"direction\":\"up\",\"delay_ms\":100,\"width_ms\":100,\"interval_ms\":100,"
           "\"count\":1,\"lease_ms\":400,\"ack_reduced_protection\":1}",
           "FI_CLONE_SWEEP_BASE_UNWIRED 2 400 100 100 100 1 400 1\n",
           "OK mode=pwm_in_edge_shift_sweep configured=1 committed=0 active=0 armed=0 out=0\n",
           202u);
    a_step(16,
           "{\"op\":\"clone_sweep_predicate\",\"sense_min_mv\":1200,"
           "\"sense_max_mv\":1300,\"cooldown_ms\":100}",
           "FI_CLONE_SWEEP_PRED 1200 1300 100\n",
           "OK mode=pwm_in_edge_shift_sweep configured=1 predicate_set=1 active=0 armed=0 out=0\n",
           203u);
    a_step(17,
           "{\"op\":\"clone_sweep_axis\",\"field\":1,\"first\":400,\"step\":800,"
           "\"choices\":2,\"first_direction\":\"down\",\"step_direction\":\"up\"}",
           "FI_CLONE_SWEEP_AXIS 1 -400 800 2\n",
           "OK mode=pwm_in_edge_shift_sweep configured=1 axes=1 active=0 armed=0 out=0\n", 204u);
    a_step(18, "{\"op\":\"clone_sweep_commit\"}", "FI_CLONE_SWEEP_COMMIT\n",
           "OK mode=pwm_in_edge_shift_sweep configured=1 committed=1 total=2 active=0 "
           "armed=0 out=0\n",
           205u);
    a_step(19, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 206u);
    a_step(20, "{\"op\":\"clone_sweep_run_unwired\",\"ack_reduced_protection\":1}",
           "FI_CLONE_SWEEP_RUN_UNWIRED 1\n",
           "OK mode=pwm_in_edge_shift_sweep committed=1 active=1 result=1 total=2 attempted=0 "
           "armed=0 out=0\n",
           207u);
    assert(b.devices[BRIDGE_A].running);
    a_step(
        21, "{\"op\":\"clone_sweep_status\"}", "FI_CLONE_SWEEP?\n",
        "OK mode=pwm_in_edge_shift_sweep committed=1 active=1 result=1 error=0 total=2 attempted=1 "
        "armed=1 out=1\n",
        208u);
    a_step(22, "{\"op\":\"clone_sweep_cancel\"}", "FI_CLONE_SWEEP_CANCEL\n",
           "OK mode=pwm_in_edge_shift_sweep cancelled=1 active=1 armed=0 out=0\n", 209u);
    a_step(23, "{\"op\":\"clone_sweep_status\"}", "FI_CLONE_SWEEP?\n",
           "OK mode=pwm_in_edge_shift_sweep cancelled=1 active=0 result=4 error=0 total=2 "
           "attempted=1 armed=0 out=0\n",
           210u);
    assert(!b.devices[BRIDGE_A].running);
}
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
static void test_connected_development_shape_rectangle(void)
{
    static const char *plan = "{\"op\":\"a_campaign_shape_plan\",\"kind\":1,\"baseline_code\":2048,"
                              "\"delta_code\":-331,\"delay_us\":351,\"offset_us\":-60,"
                              "\"width_us\":198,\"lease_ms\":100}";
    static const char *plan_reply =
        "OK unit=us staged=1 compiled=0 kind=1 steps=0 baseline_code=2048 "
        "delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=0 "
        "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
        "anchor_count=0 events=0\n";
    static const char *timing_reply =
        "OK unit=us staged=1 compiled=0 kind=1 steps=0 baseline_code=2048 "
        "delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=150 "
        "pulse_count=3 interval_us=250 burst_count=2 lease_ms=100 max_lateness_us=10 "
        "anchor_count=0 events=0\n";
    static const char *compiled_reply =
        "OK unit=us staged=1 compiled=1 kind=1 steps=0 baseline_code=2048 "
        "delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=150 "
        "pulse_count=3 interval_us=250 burst_count=2 lease_ms=100 max_lateness_us=10 "
        "anchor_count=0 events=12\n";

    init();
    open_a_safe(10u);
    a_step(2u, plan, "FI_CAMP_SHAPE_PLAN 1 2048 -331 351 -60 198 100\n", plan_reply, 20u);
    assert(b.devices[BRIDGE_A].a_shape_staged && !b.devices[BRIDGE_A].a_campaign_plan_seen);
    a_step(3u,
           "{\"op\":\"a_campaign_shape_timing\",\"pulse_count\":3,\"gap_us\":150,"
           "\"burst_count\":2,\"interval_us\":250,\"steps\":0}",
           "FI_CAMP_SHAPE_TIMING 3 150 2 250 0\n", timing_reply, 30u);
    a_step(4u, "{\"op\":\"a_campaign_shape_compile\"}", "FI_CAMP_SHAPE_COMPILE\n", compiled_reply,
           40u);
    assert(b.devices[BRIDGE_A].a_shape_compiled && b.devices[BRIDGE_A].a_shape_events == 12u);
    assert(!b.devices[BRIDGE_A].a_campaign_us_plan_verified);
    a_step(5u, "{\"op\":\"a_campaign_shape_readback\"}", "FI_CAMP_SHAPE?\n", compiled_reply, 50u);
    assert(b.devices[BRIDGE_A].a_campaign_us_plan_verified);
    sent[0] = 0;
    feed(202u, 6u,
         "{\"op\":\"a_campaign_axis\",\"field\":\"width_us\","
         "\"first_direction\":\"up\",\"first\":198,"
         "\"step_direction\":\"up\",\"step\":10,\"choices\":2}",
         60u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(7u,
           "{\"op\":\"a_campaign_axis\",\"field\":\"burst_interval_us\","
           "\"first_direction\":\"up\",\"first\":250,"
           "\"step_direction\":\"up\",\"step\":50,\"choices\":2}",
           "FI_CAMP_AXIS burst_interval_us 250 50 2\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 us_mode=1 axes=1\n",
           70u);
    a_step(8u, "{\"op\":\"a_campaign_us_axis_readback\",\"index\":0}", "FI_CAMP_US_AXIS? 0\n",
           "OK index=0 field=burst_interval_us first=250 step=50 choices=2\n", 80u);
    assert(b.devices[BRIDGE_A].a_campaign_us_axis_readback_mask == 1u);
}

static void test_connected_development_shape_failure_paths(void)
{
    static const char *plan = "{\"op\":\"a_campaign_shape_plan\",\"kind\":1,\"baseline_code\":2048,"
                              "\"delta_code\":-331,\"delay_us\":351,\"offset_us\":-60,"
                              "\"width_us\":198,\"lease_ms\":100}";
    static const char *plan_reply =
        "OK unit=us staged=1 compiled=0 kind=1 steps=0 baseline_code=2048 "
        "delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=0 "
        "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
        "anchor_count=0 events=0\n";
    init();
    open_a_safe(10u);
    sent[0] = 0;
    feed(202u, 2u,
         "{\"op\":\"a_campaign_shape_plan\",\"kind\":1,\"baseline_code\":2048,"
         "\"delta_code\":-331,\"delay_us\":351,\"offset_us\":-0,"
         "\"width_us\":198,\"lease_ms\":100}",
         20u);
    assert(!*sent && strstr(reply(), "invalid_json"));
    drain();
    a_step(2u, plan, "FI_CAMP_SHAPE_PLAN 1 2048 -331 351 -60 198 100\n", plan_reply, 21u);
    sent[0] = 0;
    feed(202u, 3u,
         "{\"op\":\"a_campaign_shape_timing\",\"pulse_count\":16,\"gap_us\":20,"
         "\"burst_count\":8,\"interval_us\":20,\"steps\":0}",
         30u);
    assert(!strcmp(sent, "FI_CAMP_SHAPE_TIMING 16 20 8 20 0\n"));
    uart(BRIDGE_A,
         "OK unit=us staged=1 compiled=0 kind=1 steps=0 baseline_code=2048 "
         "delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=20 "
         "pulse_count=16 interval_us=20 burst_count=8 lease_ms=100 max_lateness_us=10 "
         "anchor_count=0 events=0\n",
         31u);
    assert(strstr(reply(), "uart_hex"));
    drain();
    sent[0] = 0;
    feed(202u, 4u, "{\"op\":\"a_campaign_shape_compile\"}", 40u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    init();
    open_a_safe(50u);
    sent[0] = 0;
    feed(202u, 2u, plan, 60u);
    assert(!strcmp(sent, "FI_CAMP_SHAPE_PLAN 1 2048 -331 351 -60 198 100\n"));
    uart(BRIDGE_A,
         "OK unit=us staged=1 compiled=1 kind=1 steps=0 baseline_code=2048 "
         "delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=0 "
         "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
         "anchor_count=0 events=0\n",
         61u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    assert(!b.devices[BRIDGE_A].a_shape_staged);
}

static void test_connected_development_shape_ramp_triangle(void)
{
    init();
    open_a_safe(10u);
    a_step(2u,
           "{\"op\":\"a_campaign_shape_plan\",\"kind\":2,\"baseline_code\":2048,"
           "\"delta_code\":-200,\"delay_us\":300,\"offset_us\":0,"
           "\"width_us\":120,\"lease_ms\":100}",
           "FI_CAMP_SHAPE_PLAN 2 2048 -200 300 0 120 100\n",
           "OK unit=us staged=1 compiled=0 kind=2 steps=2 baseline_code=2048 "
           "delta_code=-200 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=0\n",
           20u);
    a_step(3u,
           "{\"op\":\"a_campaign_shape_timing\",\"pulse_count\":2,\"gap_us\":20,"
           "\"burst_count\":1,\"interval_us\":0,\"steps\":3}",
           "FI_CAMP_SHAPE_TIMING 2 20 1 0 3\n",
           "OK unit=us staged=1 compiled=0 kind=2 steps=3 baseline_code=2048 "
           "delta_code=-200 delay_us=300 offset_us=0 width_us=120 gap_us=20 "
           "pulse_count=2 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=0\n",
           30u);
    a_step(4u, "{\"op\":\"a_campaign_shape_compile\"}", "FI_CAMP_SHAPE_COMPILE\n",
           "OK unit=us staged=1 compiled=1 kind=2 steps=3 baseline_code=2048 "
           "delta_code=-200 delay_us=300 offset_us=0 width_us=120 gap_us=20 "
           "pulse_count=2 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=8\n",
           40u);
    assert(b.devices[BRIDGE_A].a_shape_events == 8u);
    sent[0] = 0;
    feed(202u, 5u,
         "{\"op\":\"a_campaign_axis\",\"field\":\"delta_code\","
         "\"first_direction\":\"down\",\"first\":200,"
         "\"step_direction\":\"up\",\"step\":10,\"choices\":2}",
         50u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    init();
    open_a_safe(10u);
    a_step(2u,
           "{\"op\":\"a_campaign_shape_plan\",\"kind\":3,\"baseline_code\":2048,"
           "\"delta_code\":-200,\"delay_us\":300,\"offset_us\":0,"
           "\"width_us\":160,\"lease_ms\":100}",
           "FI_CAMP_SHAPE_PLAN 3 2048 -200 300 0 160 100\n",
           "OK unit=us staged=1 compiled=0 kind=3 steps=2 baseline_code=2048 "
           "delta_code=-200 delay_us=300 offset_us=0 width_us=160 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=0\n",
           20u);
    a_step(3u, "{\"op\":\"a_campaign_shape_compile\"}", "FI_CAMP_SHAPE_COMPILE\n",
           "OK unit=us staged=1 compiled=1 kind=3 steps=2 baseline_code=2048 "
           "delta_code=-200 delay_us=300 offset_us=0 width_us=160 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=5\n",
           30u);
    assert(b.devices[BRIDGE_A].a_shape_events == 5u);
}

static void test_connected_development_shape_piecewise(void)
{
    static const char *compiled =
        "OK unit=us staged=1 compiled=1 kind=4 steps=0 baseline_code=2048 "
        "delta_code=0 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
        "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=0 "
        "anchor_count=3 events=4\n";
    init();
    open_a_safe(10u);
    a_step(2u,
           "{\"op\":\"a_campaign_shape_plan\",\"kind\":4,\"baseline_code\":2048,"
           "\"delta_code\":0,\"delay_us\":300,\"offset_us\":0,"
           "\"width_us\":120,\"lease_ms\":100}",
           "FI_CAMP_SHAPE_PLAN 4 2048 0 300 0 120 100\n",
           "OK unit=us staged=1 compiled=0 kind=4 steps=0 baseline_code=2048 "
           "delta_code=0 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=0\n",
           20u);
    a_step(3u,
           "{\"op\":\"a_campaign_shape_anchor\",\"index\":0,\"at_us\":0,"
           "\"delta_code\":-331}",
           "FI_CAMP_SHAPE_ANCHOR 0 0 -331\n", "OK index=0 at_us=0 delta_code=-331\n", 30u);
    a_step(4u,
           "{\"op\":\"a_campaign_shape_anchor\",\"index\":1,\"at_us\":40,"
           "\"delta_code\":-180}",
           "FI_CAMP_SHAPE_ANCHOR 1 40 -180\n", "OK index=1 at_us=40 delta_code=-180\n", 40u);
    a_step(5u,
           "{\"op\":\"a_campaign_shape_anchor\",\"index\":2,\"at_us\":80,"
           "\"delta_code\":0}",
           "FI_CAMP_SHAPE_ANCHOR 2 80 0\n", "OK index=2 at_us=80 delta_code=0\n", 50u);
    a_step(6u, "{\"op\":\"a_campaign_shape_lateness\",\"max_lateness_us\":0}",
           "FI_CAMP_SHAPE_LATENESS_US 0\n",
           "OK unit=us staged=1 compiled=0 kind=4 steps=0 baseline_code=2048 "
           "delta_code=0 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=0 "
           "anchor_count=3 events=0\n",
           60u);
    a_step(7u, "{\"op\":\"a_campaign_shape_compile\"}", "FI_CAMP_SHAPE_COMPILE\n", compiled, 70u);
    a_step(8u, "{\"op\":\"a_campaign_shape_readback\"}", "FI_CAMP_SHAPE?\n", compiled, 80u);
    assert(b.devices[BRIDGE_A].a_shape_anchor_readback_mask == 0u);
    a_step(9u, "{\"op\":\"a_campaign_shape_anchor_readback\",\"index\":0}",
           "FI_CAMP_SHAPE_ANCHOR? 0\n", "OK index=0 at_us=0 delta_code=-331\n", 90u);
    a_step(10u, "{\"op\":\"a_campaign_shape_anchor_readback\",\"index\":1}",
           "FI_CAMP_SHAPE_ANCHOR? 1\n", "OK index=1 at_us=40 delta_code=-180\n", 100u);
    a_step(11u, "{\"op\":\"a_campaign_shape_anchor_readback\",\"index\":2}",
           "FI_CAMP_SHAPE_ANCHOR? 2\n", "OK index=2 at_us=80 delta_code=0\n", 110u);
    assert(b.devices[BRIDGE_A].a_shape_plan_verified);
    assert(b.devices[BRIDGE_A].a_shape_anchor_readback_mask == 7u);
}

static void test_connected_development_shape_grid_with_dormant_anchor(void)
{
    static const char *compiled =
        "OK unit=us staged=1 compiled=1 kind=4 steps=0 baseline_code=2048 "
        "delta_code=0 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
        "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
        "anchor_count=1 events=2\n";
    init();
    open_a_safe(10u);
    a_step(2u,
           "{\"op\":\"a_campaign_shape_plan\",\"kind\":4,\"baseline_code\":2048,"
           "\"delta_code\":0,\"delay_us\":300,\"offset_us\":0,"
           "\"width_us\":120,\"lease_ms\":100}",
           "FI_CAMP_SHAPE_PLAN 4 2048 0 300 0 120 100\n",
           "OK unit=us staged=1 compiled=0 kind=4 steps=0 baseline_code=2048 "
           "delta_code=0 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=0\n",
           20u);
    a_step(3u,
           "{\"op\":\"a_campaign_shape_anchor\",\"index\":0,\"at_us\":0,"
           "\"delta_code\":-331}",
           "FI_CAMP_SHAPE_ANCHOR 0 0 -331\n", "OK index=0 at_us=0 delta_code=-331\n", 30u);
    sent[0] = 0;
    feed(202u, 4u,
         "{\"op\":\"a_campaign_shape_dormant_anchor\",\"index\":1,\"at_us\":120,"
         "\"delta_code\":-180}",
         40u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(5u,
           "{\"op\":\"a_campaign_shape_dormant_anchor\",\"index\":1,\"at_us\":60,"
           "\"delta_code\":-180}",
           "FI_CAMP_SHAPE_DORMANT_ANCHOR 1 60 -180\n",
           "OK index=1 at_us=60 delta_code=-180\n", 50u);
    a_step(6u, "{\"op\":\"a_campaign_shape_compile\"}", "FI_CAMP_SHAPE_COMPILE\n",
           compiled, 60u);
    a_step(7u, "{\"op\":\"a_campaign_shape_readback\"}", "FI_CAMP_SHAPE?\n", compiled,
           70u);
    a_step(8u, "{\"op\":\"a_campaign_shape_anchor_readback\",\"index\":0}",
           "FI_CAMP_SHAPE_ANCHOR? 0\n", "OK index=0 at_us=0 delta_code=-331\n", 80u);
    a_step(9u, "{\"op\":\"a_campaign_shape_dormant_anchor_readback\",\"index\":1}",
           "FI_CAMP_SHAPE_DORMANT_ANCHOR? 1\n", "OK index=1 at_us=60 delta_code=-180\n",
           90u);
    assert(b.devices[BRIDGE_A].a_shape_anchor_readback_mask == 3u);
    /* Board A validates the whole Cartesian grid at COMMIT, so axis order is free. */
    a_step(10u,
           "{\"op\":\"a_campaign_shape_axis\",\"field\":\"anchor_at_us\","
           "\"anchor_index\":1,\"first\":60,\"step\":20,\"choices\":2}",
           "FI_CAMP_SHAPE_AXIS 15 1 60 20 2\n",
           "OK index=0 field=15 anchor_index=1 first=60 step=20 choices=2\n", 100u);
    a_step(11u,
           "{\"op\":\"a_campaign_shape_axis\",\"field\":\"anchor_count\","
           "\"anchor_index\":0,\"first\":2,\"step\":0,\"choices\":1}",
           "FI_CAMP_SHAPE_AXIS 14 0 2 0 1\n",
           "OK index=1 field=14 anchor_index=0 first=2 step=0 choices=1\n", 110u);
    assert(b.devices[BRIDGE_A].a_shape_sweep_axis_count == 2u);
    a_step(12u, "{\"op\":\"a_campaign_shape_axis_readback\",\"index\":0}",
           "FI_CAMP_SHAPE_AXIS? 0\n",
           "OK index=0 field=15 anchor_index=1 first=60 step=20 choices=2\n", 120u);
    a_step(13u, "{\"op\":\"a_campaign_shape_axis_readback\",\"index\":1}",
           "FI_CAMP_SHAPE_AXIS? 1\n",
           "OK index=1 field=14 anchor_index=0 first=2 step=0 choices=1\n", 130u);
    assert(b.devices[BRIDGE_A].a_shape_sweep_axis_readback_mask == 3u);
    a_step(14u, "{\"op\":\"a_campaign_shape_axis_clear\"}",
           "FI_CAMP_SHAPE_AXIS_CLEAR\n", "OK axes=0 total=0 ready=0 anchor_mask=3\n", 140u);
    assert(b.devices[BRIDGE_A].a_shape_sweep_axis_count == 0u);
    a_step(15u,
           "{\"op\":\"a_campaign_shape_axis\",\"field\":\"anchor_count\","
           "\"anchor_index\":0,\"first\":1,\"step\":1,\"choices\":2}",
           "FI_CAMP_SHAPE_AXIS 14 0 1 1 2\n",
           "OK index=0 field=14 anchor_index=0 first=1 step=1 choices=2\n", 150u);
    a_step(16u,
           "{\"op\":\"a_campaign_shape_axis\",\"field\":\"offset_us\","
           "\"anchor_index\":0,\"first\":-60,\"step\":-10,\"choices\":2}",
           "FI_CAMP_SHAPE_AXIS 5 0 -60 -10 2\n",
           "OK index=1 field=5 anchor_index=0 first=-60 step=-10 choices=2\n", 155u);
    a_step(17u, "{\"op\":\"a_campaign_shape_axis_readback\",\"index\":1}",
           "FI_CAMP_SHAPE_AXIS? 1\n",
           "OK index=1 field=5 anchor_index=0 first=-60 step=-10 choices=2\n", 157u);
    sent[0] = 0;
    feed(202u, 18u,
         "{\"op\":\"a_campaign_shape_axis\",\"field\":\"width_us\","
         "\"anchor_index\":0,\"first\":120,\"step\":1,\"choices\":32}",
         158u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 19u, "{\"op\":\"a_campaign_shape_grid_readback\"}", 159u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_A].a_rule_node_count = 1u;
    b.devices[BRIDGE_A].a_response_active = true;
    b.devices[BRIDGE_A].a_predicate_mode_active = true;
    a_step(20u,
           "{\"op\":\"a_campaign_shape_dormant_anchor\",\"index\":1,\"at_us\":80,"
           "\"delta_code\":-170}",
           "FI_CAMP_SHAPE_DORMANT_ANCHOR 1 80 -170\n",
           "OK index=1 at_us=80 delta_code=-170\n", 160u);
    assert(!b.devices[BRIDGE_A].a_shape_compiled);
    assert(b.devices[BRIDGE_A].a_shape_sweep_axis_count == 0u);
    assert(b.devices[BRIDGE_A].a_rule_node_count == 0u);
    assert(!b.devices[BRIDGE_A].a_response_active);
    assert(!b.devices[BRIDGE_A].a_predicate_mode_active);
}

static void test_connected_development_shape_grid_commit_gate(void)
{
    static const char *shape =
        "OK unit=us staged=1 compiled=1 kind=1 steps=0 baseline_code=2048 "
        "delta_code=-331 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
        "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
        "anchor_count=0 events=2\n";
    static const char *commit =
        "{\"op\":\"a_campaign_commit_ram_unwired\",\"ack_reduced_protection\":1}";
    static const char *run =
        "{\"op\":\"a_campaign_run_ram_unwired\",\"ack_reduced_protection\":1}";
    init();
    open_a_safe(10u);
    a_step(2u,
           "{\"op\":\"a_campaign_shape_plan\",\"kind\":1,\"baseline_code\":2048,"
           "\"delta_code\":-331,\"delay_us\":300,\"offset_us\":0,"
           "\"width_us\":120,\"lease_ms\":100}",
           "FI_CAMP_SHAPE_PLAN 1 2048 -331 300 0 120 100\n",
           "OK unit=us staged=1 compiled=0 kind=1 steps=0 baseline_code=2048 "
           "delta_code=-331 delay_us=300 offset_us=0 width_us=120 gap_us=0 "
           "pulse_count=1 interval_us=0 burst_count=1 lease_ms=100 max_lateness_us=10 "
           "anchor_count=0 events=0\n",
           20u);
    a_step(3u, "{\"op\":\"a_campaign_shape_compile\"}", "FI_CAMP_SHAPE_COMPILE\n", shape,
           30u);
    a_step(4u, "{\"op\":\"a_campaign_shape_readback\"}", "FI_CAMP_SHAPE?\n", shape, 40u);
    a_step(5u,
           "{\"op\":\"a_campaign_shape_axis\",\"field\":\"width_us\","
           "\"anchor_index\":0,\"first\":120,\"step\":20,\"choices\":2}",
           "FI_CAMP_SHAPE_AXIS 6 0 120 20 2\n",
           "OK index=0 field=6 anchor_index=0 first=120 step=20 choices=2\n", 50u);
    sent[0] = 0;
    feed(202u, 6u, commit, 55u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(7u, "{\"op\":\"a_campaign_shape_axis_readback\",\"index\":0}",
           "FI_CAMP_SHAPE_AXIS? 0\n",
           "OK index=0 field=6 anchor_index=0 first=120 step=20 choices=2\n", 60u);
    a_step(8u, "{\"op\":\"a_campaign_rule_begin\",\"nodes\":1,\"stages\":1,\"timeout_ms\":900}",
           "FI_CAMP_RULE_BEGIN 1 1 900\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
           "us_mode=1 trig=8 rule_nodes=1 rule_stages=1 axes=0\n",
           70u);
    a_step(9u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":3,\"lo\":7,\"hi\":4,"
           "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 3 7 4 0 0 0\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
           "us_mode=1 trig=8 rule_nodes=1 rule_stages=1 axes=0\n",
           80u);
    a_step(10u,
           "{\"op\":\"a_campaign_rule_stage\",\"index\":0,\"first\":0,\"count\":1,"
           "\"min_ms\":0,\"max_ms\":900}",
           "FI_CAMP_RULE_STAGE 0 0 1 0 900\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
           "us_mode=1 trig=8 rule_nodes=1 rule_stages=1 axes=0\n",
           90u);
    a_step(11u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}",
           "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=3 lo=7 hi=4 aux_lo=0 aux_hi=0 age_ms=0\n", 100u);
    a_step(12u, "{\"op\":\"a_campaign_rule_stage_readback\",\"index\":0}",
           "FI_CAMP_RULE_STAGE? 0\n", "OK index=0 first=0 count=1 min_ms=0 max_ms=900\n",
           110u);
    a_step(13u, "{\"op\":\"a_campaign_rule_readback\"}", "FI_CAMP_RULE?\n",
           "OK nodes=1 stages=1 node_mask=1 stage_mask=1 timeout_ms=900 "
           "hash=923778056 valid=1 sampled_pwm=1\n",
           120u);
    a_step(14u,
           "{\"op\":\"a_campaign_response_begin\",\"nodes\":1,\"window_start_ms\":0,"
           "\"window_end_ms\":300,\"timeout_ms\":500,\"cooldown_ms\":0,"
           "\"active_watchdog_ms\":600}",
           "FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 axes=0\n",
           130u);
    a_step(15u,
           "{\"op\":\"a_campaign_response_node\",\"index\":0,\"kind\":2,\"lower\":200,"
           "\"upper\":400,\"run_length\":0,\"maximum_gap_ms\":0}",
           "FI_CAMP_RESPONSE_NODE 0 2 200 400 0 0\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 axes=0\n",
           140u);
    a_step(16u, "{\"op\":\"a_campaign_response_node_readback\",\"index\":0}",
           "FI_CAMP_RESPONSE_NODE? 0\n",
           "OK index=0 node_kind=2 lower=200 upper=400 run_length=0 maximum_gap_ms=0\n",
           150u);
    a_step(17u, "{\"op\":\"a_campaign_response_readback\"}", "FI_CAMP_RESPONSE?\n",
           "OK nodes=1 node_mask=1 window_start_ms=0 window_end_ms=300 timeout_ms=500 "
           "cooldown_ms=0 active_watchdog_ms=600 hash=2379829834 valid=1\n",
           160u);
    a_step(18u, commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n",
           "OK state=0 error=0 ready=1 attempt=0 total=2 log_used=0 log_free=128 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 us_mode=1 "
           "storage=ram volatile=1 log_volatile=0\n",
           170u);
    assert(b.devices[BRIDGE_A].a_campaign_ram_committed);
    sent[0] = 0;
    feed(202u, 19u, run, 175u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(20u, "{\"op\":\"a_campaign_shape_grid_readback\"}",
           "FI_CAMP_SHAPE_GRID?\n", "OK axes=1 total=2 ready=1 anchor_mask=0\n", 180u);
    assert(b.devices[BRIDGE_A].a_shape_sweep_grid_verified);
    a_step(21u, run, "FI_CAMP_RUN_RAM_UNWIRED 1\n",
           "OK state=1 error=0 ready=1 attempt=0 total=2 log_used=27 log_free=101 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 us_mode=1 "
           "storage=ram volatile=1 log_volatile=1\n",
           190u);
    assert(b.devices[BRIDGE_A].a_campaign_active);
}

static void test_connected_development_shape_grid_reply_failure(void)
{
    struct bridge_device *d;

    init();
    open_a_safe(10u);
    d = &b.devices[BRIDGE_A];
    d->a_shape_staged = true;
    d->a_shape_compiled = true;
    d->a_shape_sweep_axis_count = 1u;
    d->a_shape_sweep_axis_field[0] = 6u;
    d->a_shape_sweep_axis_first[0] = 120;
    d->a_shape_sweep_axis_step[0] = 20;
    d->a_shape_sweep_axis_choices[0] = 2u;
    d->a_shape_sweep_axis_readback_mask = 1u;
    d->a_campaign_ram_committed = true;
    sent[0] = 0;
    feed(202u, 2u, "{\"op\":\"a_campaign_shape_grid_readback\"}", 20u);
    assert(!strcmp(sent, "FI_CAMP_SHAPE_GRID?\n"));
    uart(BRIDGE_A, "OK axes=1 total=3 ready=1 anchor_mask=0\n", 21u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!d->verified && !d->a_campaign_ram_committed && !d->a_shape_staged);

    init();
    open_a_safe(10u);
    d = &b.devices[BRIDGE_A];
    d->a_shape_staged = true;
    d->a_shape_compiled = true;
    d->a_shape_sweep_axis_count = 1u;
    d->a_shape_sweep_axis_field[0] = 6u;
    d->a_shape_sweep_axis_first[0] = 120;
    d->a_shape_sweep_axis_step[0] = 20;
    d->a_shape_sweep_axis_choices[0] = 2u;
    d->a_shape_sweep_axis_readback_mask = 1u;
    d->a_campaign_ram_committed = true;
    sent[0] = 0;
    feed(202u, 2u, "{\"op\":\"a_campaign_shape_grid_readback\"}", 20u);
    assert(!strcmp(sent, "FI_CAMP_SHAPE_GRID?\n"));
    bridge_tick(&b, BRIDGE_TIMEOUT_US + 20u);
    assert(strstr(reply(), "uart_timeout"));
    assert(!d->verified && !d->a_campaign_ram_committed && !d->a_shape_staged);
}
#endif
static void test_connected_development_campaign_us_plan(void)
{
    static const char *const invalid_plans[] = {
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":0,\"delta_code\":0,\"delay_us\":100,"
        "\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":4095,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":4094,\"delay_"
        "us\":100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":-4094,\"delay_"
        "us\":100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":1,\"delta_code\":-1,\"delay_us\":100,"
        "\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "58001,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":19,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":10001,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":10001,\"count\":1,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":0,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":65,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":99}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":1001}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":2,\"lease_ms\":100}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_us\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100,\"extra\":1}",
        "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,\"delta_code\":0,\"delay_ms\":"
        "100,\"width_us\":20,\"gap_us\":0,\"count\":1,\"lease_ms\":100}",
    };
    static const char *const incorrect_ack[] = {
        "OK unit=ms baseline_code=2048 delta_code=-480 delay_us=30100 offset_us=0 width_us=100 "
        "gap_us=20 count=2 lease_ms=1000 points=1 trig=8\n",
        "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 offset_us=0 width_us=100 "
        "gap_us=20 count=2 lease_ms=1000 points=1 trig=7\n",
        "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 offset_us=0 width_us=100 "
        "gap_us=20 count=2 lease_ms=1000 points=1 trig=8 extra=1\n",
        "OK unit=us baseline_code=2048 delta_code=-480 offset_us=0 delay_us=30100 width_us=100 "
        "gap_us=20 count=2 lease_ms=1000 points=1 trig=8\n",
        "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 offset_us=0 width_us=100 "
        "gap_us=20 count=2 lease_ms=1000 points=1 trig=8 \n",
    };
    static const char *const invalid_status[] = {
        "OK state=5 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 offset_us=0 "
        "us_terminal=6 us_fault=9 us_detail=8\n",
        "OK state=5 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 offset_us=0 "
        "us_terminal=7 us_fault=9 us_detail=1\n",
        "OK state=5 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 offset_us=0 "
        "us_terminal=6 us_fault=10 us_detail=1\n",
    };
    const char *plan = "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,"
                       "\"delta_code\":-480,\"delay_us\":30100,\"width_us\":100,"
                       "\"gap_us\":20,\"count\":2,\"lease_ms\":1000}";
    const char *ack = "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 "
                      "offset_us=0 width_us=100 gap_us=20 count=2 lease_ms=1000 points=1 trig=8\n";
    const char *offset_ack = "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 "
                             "offset_us=-30000 width_us=100 gap_us=20 count=2 "
                             "lease_ms=1000 points=1 trig=8\n";
    size_t index;
    uint32_t sequence;
    char status[256];

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n", ack, 200u);
    assert(b.devices[BRIDGE_A].a_campaign_us_plan);
    assert(!b.devices[BRIDGE_A].a_campaign_us_plan_verified);
    sent[0] = 0;
    feed(202u, 14u, "{\"op\":\"a_campaign_commit_ram_unwired\",\"ack_reduced_protection\":1}",
         210u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(15u, "{\"op\":\"a_campaign_offset_us\",\"offset_us\":-30000}",
           "FI_CAMP_OFFSET_US -30000\n", offset_ack, 220u);
    a_step(16u, "{\"op\":\"a_campaign_us_plan_readback\"}", "FI_CAMP_US_PLAN?\n", offset_ack, 230u);
    assert(b.devices[BRIDGE_A].a_campaign_us_plan_verified);
    a_step(17u, "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 us_mode=1 offset_us=-30000 us_terminal=0 us_fault=0 us_detail=0\n",
           240u);
    sent[0] = 0;
    feed(202u, 18u, "{\"op\":\"a_campaign_commit\"}", 250u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 19u, "{\"op\":\"a_campaign_offset_us\",\"offset_us\":58001}", 260u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 20u, "{\"op\":\"a_campaign_offset_us\",\"offset_us\":-58001}", 270u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    for (index = 1u; index <= 7u; ++index)
    {
        (void)snprintf(status, sizeof status,
                       "OK state=5 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
                       "us_mode=1 offset_us=-30000 us_terminal=6 us_fault=9 us_detail=%u\n",
                       (unsigned)index);
        a_step((uint32_t)(20u + index), "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n", status,
               280u + (uint64_t)index);
    }
    sequence = 28u;
    for (index = 0u; index < sizeof invalid_plans / sizeof invalid_plans[0]; ++index)
    {
        sent[0] = 0;
        feed(202u, sequence++, invalid_plans[index], 280u + (uint64_t)index);
        assert(!*sent && (strstr(reply(), "unsupported") || strstr(reply(), "invalid_json")));
        drain();
    }

    for (index = 0u; index < sizeof incorrect_ack / sizeof incorrect_ack[0]; ++index)
    {
        prepare_connected_program(true);
        sent[0] = 0;
        feed(202u, 13u, plan, 200u);
        assert(!strcmp(sent, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n"));
        uart(BRIDGE_A, incorrect_ack[index], 201u);
        assert(strstr(reply(), "a_command_or_readback_failed"));
        assert(!b.devices[BRIDGE_A].verified);
        drain();
    }

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n", ack, 200u);
    sent[0] = 0;
    feed(202u, 14u, "{\"op\":\"a_campaign_us_plan_readback\"}", 210u);
    assert(!strcmp(sent, "FI_CAMP_US_PLAN?\n"));
    uart(BRIDGE_A,
         "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 offset_us=0 "
         "width_us=100 gap_us=20 count=2 lease_ms=1000 points=2 trig=8\n",
         211u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    for (index = 0u; index < sizeof invalid_status / sizeof invalid_status[0]; ++index)
    {
        prepare_connected_program(true);
        a_step(13u, plan, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n", ack, 200u);
        sent[0] = 0;
        feed(202u, 14u, "{\"op\":\"a_campaign_status\"}", 210u);
        assert(!strcmp(sent, "FI_CAMP?\n"));
        uart(BRIDGE_A, invalid_status[index], 211u);
        assert(strstr(reply(), "a_command_or_readback_failed"));
        assert(!b.devices[BRIDGE_A].verified);
        drain();
    }
}

static void test_connected_development_campaign_us_axes(void)
{
    struct axis_case
    {
        const char *field;
        const char *first_direction;
        unsigned first_magnitude;
        const char *step_direction;
        unsigned step_magnitude;
        unsigned choices;
        int first;
        int step;
    };
    static const struct axis_case axes[] = {
        {"delay_us", "up", 30100u, "up", 50u, 2u, 30100, 50},
        {"offset_us", "down", 100u, "up", 50u, 2u, -100, 50},
        {"width_us", "up", 100u, "up", 20u, 2u, 100, 20},
        {"gap_us", "up", 20u, "up", 0u, 1u, 20, 0},
        {"baseline_code", "up", 2048u, "up", 0u, 1u, 2048, 0},
        {"delta_code", "down", 480u, "up", 0u, 1u, -480, 0},
        {"count", "up", 2u, "up", 0u, 1u, 2, 0},
        {"lease_ms", "up", 800u, "up", 0u, 1u, 800, 0},
    };
    const char *plan = "{\"op\":\"a_campaign_pwm_plan_us\",\"baseline_code\":2048,"
                       "\"delta_code\":-480,\"delay_us\":30100,\"width_us\":100,"
                       "\"gap_us\":20,\"count\":2,\"lease_ms\":1000}";
    const char *ack = "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 "
                      "offset_us=0 width_us=100 gap_us=20 count=2 lease_ms=1000 points=1 trig=8\n";
    char request[256], command[128], status[256], readback[128];
    uint32_t sequence;
    size_t index;

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n", ack, 200u);
    a_step(14u, "{\"op\":\"a_campaign_us_plan_readback\"}", "FI_CAMP_US_PLAN?\n", ack, 210u);
    sent[0] = 0;
    feed(202u, 15u,
         "{\"op\":\"a_campaign_axis\",\"field\":\"delay_ms\","
         "\"first_direction\":\"up\",\"first\":1,"
         "\"step_direction\":\"up\",\"step\":1,\"choices\":2}",
         220u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 16u,
         "{\"op\":\"a_campaign_axis_point\",\"index\":0,"
         "\"field\":\"delta_code\",\"first_direction\":\"up\","
         "\"first\":100,\"step_direction\":\"up\",\"step\":1,\"choices\":2}",
         230u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sequence = 17u;
    for (index = 0u; index < sizeof axes / sizeof axes[0]; ++index)
    {
        const struct axis_case *axis = &axes[index];
        (void)snprintf(request, sizeof request,
                       "{\"op\":\"a_campaign_axis\",\"field\":\"%s\","
                       "\"first_direction\":\"%s\",\"first\":%u,"
                       "\"step_direction\":\"%s\",\"step\":%u,\"choices\":%u}",
                       axis->field, axis->first_direction, axis->first_magnitude,
                       axis->step_direction, axis->step_magnitude, axis->choices);
        (void)snprintf(command, sizeof command, "FI_CAMP_AXIS %s %d %d %u\n", axis->field,
                       axis->first, axis->step, axis->choices);
        (void)snprintf(status, sizeof status,
                       "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 "
                       "log_free=128 dac_on=0 us_mode=1 axes=%u\n",
                       (unsigned)(index + 1u));
        a_step(sequence++, request, command, status, 240u + (uint64_t)index * 10u);
    }
    assert(b.devices[BRIDGE_A].a_campaign_us_axis_count == 8u);
    assert(!b.devices[BRIDGE_A].a_campaign_us_axis_readback_mask);
    sent[0] = 0;
    feed(202u, sequence++,
         "{\"op\":\"a_campaign_commit_ram_unwired\","
         "\"ack_reduced_protection\":1}",
         330u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    for (index = 0u; index < 7u; ++index)
    {
        const struct axis_case *axis = &axes[index];
        (void)snprintf(request, sizeof request,
                       "{\"op\":\"a_campaign_us_axis_readback\",\"index\":%u}", (unsigned)index);
        (void)snprintf(command, sizeof command, "FI_CAMP_US_AXIS? %u\n", (unsigned)index);
        (void)snprintf(readback, sizeof readback,
                       "OK index=%u field=%s first=%d step=%d choices=%u\n", (unsigned)index,
                       axis->field, axis->first, axis->step, axis->choices);
        a_step(sequence++, request, command, readback, 340u + (uint64_t)index * 10u);
    }
    sent[0] = 0;
    feed(202u, sequence++,
         "{\"op\":\"a_campaign_commit_ram_unwired\","
         "\"ack_reduced_protection\":1}",
         415u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(sequence++, "{\"op\":\"a_campaign_us_axis_readback\",\"index\":7}",
           "FI_CAMP_US_AXIS? 7\n", "OK index=7 field=lease_ms first=800 step=0 choices=1\n", 420u);
    assert(b.devices[BRIDGE_A].a_campaign_us_axis_readback_mask == 255u);
    sent[0] = 0;
    feed(202u, sequence++,
         "{\"op\":\"a_campaign_commit_ram_unwired\","
         "\"ack_reduced_protection\":1}",
         430u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(sequence++,
           "{\"op\":\"a_campaign_rule_begin\",\"nodes\":1,"
           "\"stages\":1,\"timeout_ms\":900}",
           "FI_CAMP_RULE_BEGIN 1 1 900\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
           "us_mode=1 trig=8 rule_nodes=1 rule_stages=1 axes=8\n",
           440u);
    a_step(sequence++,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,"
           "\"kind\":3,\"lo\":7,\"hi\":4,\"aux_lo\":0,\"aux_hi\":0,"
           "\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 3 7 4 0 0 0\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
           "us_mode=1 trig=8 rule_nodes=1 rule_stages=1 axes=8\n",
           450u);
    a_step(sequence++,
           "{\"op\":\"a_campaign_rule_stage\",\"index\":0,"
           "\"first\":0,\"count\":1,\"min_ms\":0,\"max_ms\":900}",
           "FI_CAMP_RULE_STAGE 0 0 1 0 900\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 "
           "us_mode=1 trig=8 rule_nodes=1 rule_stages=1 axes=8\n",
           460u);
    a_step(sequence++, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}",
           "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=3 lo=7 hi=4 aux_lo=0 aux_hi=0 age_ms=0\n", 470u);
    a_step(sequence++, "{\"op\":\"a_campaign_rule_stage_readback\",\"index\":0}",
           "FI_CAMP_RULE_STAGE? 0\n", "OK index=0 first=0 count=1 min_ms=0 max_ms=900\n", 480u);
    a_step(sequence++, "{\"op\":\"a_campaign_rule_readback\"}", "FI_CAMP_RULE?\n",
           "OK nodes=1 stages=1 node_mask=1 stage_mask=1 timeout_ms=900 "
           "hash=923778056 valid=1 sampled_pwm=1\n",
           490u);
    a_step(sequence++,
           "{\"op\":\"a_campaign_response_begin\",\"nodes\":1,"
           "\"window_start_ms\":0,\"window_end_ms\":300,"
           "\"timeout_ms\":500,\"cooldown_ms\":0,"
           "\"active_watchdog_ms\":600}",
           "FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 axes=8\n", 500u);
    a_step(sequence++,
           "{\"op\":\"a_campaign_response_node\",\"index\":0,"
           "\"kind\":2,\"lower\":200,\"upper\":400,\"run_length\":0,"
           "\"maximum_gap_ms\":0}",
           "FI_CAMP_RESPONSE_NODE 0 2 200 400 0 0\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 axes=8\n", 510u);
    a_step(sequence++, "{\"op\":\"a_campaign_response_node_readback\",\"index\":0}",
           "FI_CAMP_RESPONSE_NODE? 0\n",
           "OK index=0 node_kind=2 lower=200 upper=400 run_length=0 maximum_gap_ms=0\n", 520u);
    a_step(sequence++, "{\"op\":\"a_campaign_response_readback\"}", "FI_CAMP_RESPONSE?\n",
           "OK nodes=1 node_mask=1 window_start_ms=0 window_end_ms=300 timeout_ms=500 "
           "cooldown_ms=0 active_watchdog_ms=600 hash=2379829834 valid=1\n",
           530u);
    sent[0] = 0;
    feed(202u, sequence++,
         "{\"op\":\"a_campaign_commit_ram_unwired\","
         "\"ack_reduced_protection\":1}",
         540u);
    assert(!strcmp(sent, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n"));
    assert(b.devices[BRIDGE_A].pending);
    uart(BRIDGE_A,
         "OK state=0 ready=1 total=8 log_used=0 log_free=128 flash_status=0 "
         "flash_used=17 flash_free=2031 dac_on=0 us_mode=1 axes=8 "
         "storage=ram volatile=1 log_volatile=0\n",
         541u);
    assert(strstr(reply(), "uart_hex"));
    if (!b.devices[BRIDGE_A].a_campaign_ram_committed)
        fprintf(stderr, "US commit ACK rejection: %s\n", reply());
    assert(b.devices[BRIDGE_A].a_campaign_ram_committed);
    drain();
    a_step(sequence++, "{\"op\":\"a_campaign_offset_us\",\"offset_us\":1}", "FI_CAMP_OFFSET_US 1\n",
           "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 "
           "offset_us=1 width_us=100 gap_us=20 count=2 lease_ms=1000 points=1 trig=8\n",
           550u);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_committed);
    assert(!b.devices[BRIDGE_A].a_campaign_us_plan_verified);
    a_step(sequence++, "{\"op\":\"a_campaign_us_plan_readback\"}", "FI_CAMP_US_PLAN?\n",
           "OK unit=us baseline_code=2048 delta_code=-480 delay_us=30100 "
           "offset_us=1 width_us=100 gap_us=20 count=2 lease_ms=1000 points=1 trig=8\n",
           560u);
    sent[0] = 0;
    feed(202u, sequence++,
         "{\"op\":\"a_campaign_run_ram_unwired\","
         "\"ack_reduced_protection\":1}",
         570u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n", ack, 200u);
    a_step(14u,
           "{\"op\":\"a_campaign_axis\",\"field\":\"offset_us\","
           "\"first_direction\":\"down\",\"first\":58000,"
           "\"step_direction\":\"up\",\"step\":116000,\"choices\":2}",
           "FI_CAMP_AXIS offset_us -58000 116000 2\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 axes=1\n", 210u);
    a_step(15u, "{\"op\":\"a_campaign_us_axis_readback\",\"index\":0}", "FI_CAMP_US_AXIS? 0\n",
           "OK index=0 field=offset_us first=-58000 step=116000 choices=2\r\n", 220u);
    sent[0] = 0;
    feed(202u, 16u,
         "{\"op\":\"a_campaign_axis\",\"field\":\"gap_us\","
         "\"first_direction\":\"up\",\"first\":0,"
         "\"step_direction\":\"up\",\"step\":1,\"choices\":501}",
         230u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000\n", ack, 200u);
    a_step(14u,
           "{\"op\":\"a_campaign_axis\",\"field\":\"delay_us\","
           "\"first_direction\":\"up\",\"first\":30100,"
           "\"step_direction\":\"up\",\"step\":50,\"choices\":2}",
           "FI_CAMP_AXIS delay_us 30100 50 2\n",
           "OK state=0 ready=0 total=0 log_used=0 log_free=128 dac_on=0 us_mode=1 axes=1\n", 210u);
    sent[0] = 0;
    feed(202u, 15u, "{\"op\":\"a_campaign_us_axis_readback\",\"index\":0}", 220u);
    assert(!strcmp(sent, "FI_CAMP_US_AXIS? 0\n"));
    uart(BRIDGE_A, "OK index=0 field=delay_ms first=30100 step=50 choices=2\n", 221u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();
}
static void test_connected_development_ram_campaign(void)
{
    const char *plan = "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
                       "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
                       "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}";
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                             "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
                             "storage=flash volatile=0 log_volatile=0\n";
    const char *committed = "OK state=0 error=0 ready=1 attempt=0 total=1 log_used=0 log_free=128 "
                            "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
                            "storage=ram volatile=1 log_volatile=0\n";
    const char *running = "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=21 log_free=107 "
                          "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
                          "storage=ram volatile=1 log_volatile=1\n";
    const char *ram_commit =
        "{\"op\":\"a_campaign_commit_ram_unwired\",\"ack_reduced_protection\":1}";
    const char *ram_run = "{\"op\":\"a_campaign_run_ram_unwired\",\"ack_reduced_protection\":1}";

    prepare_connected_program(true);
    sent[0] = 0;
    feed(202u, 13u, ram_commit, 190u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(14u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    sent[0] = 0;
    feed(202u, 15u, "{\"op\":\"a_campaign_commit_ram_unwired\"}", 210u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 16u, ram_run, 220u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(17u, ram_commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n", committed, 230u);
    assert(b.devices[BRIDGE_A].a_campaign_ram_mode);
    assert(b.devices[BRIDGE_A].a_campaign_ram_committed);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_log_volatile);
    assert(b.devices[BRIDGE_A].a_campaign_ram_flash_used == 17u);
    sent[0] = 0;
    feed(202u, 18u, "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}", 240u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(19u, ram_run, "FI_CAMP_RUN_RAM_UNWIRED 1\n", running, 250u);
    assert(b.devices[BRIDGE_A].a_campaign_active);
    assert(b.devices[BRIDGE_A].a_campaign_ram_log_volatile);
    b_step(3u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 260u);
    a_step(20u, "{\"op\":\"a_campaign_log\",\"index\":0}", "FI_LOG? 0\n",
           "OK event=6 flags=0 seq=0 attempt=0 uptime_ms=123 data0=1 data1=2\n", 270u);
    a_step(21u, "{\"op\":\"a_campaign_log\",\"index\":1}", "FI_LOG? 1\n",
           "OK event=6 flags=1 seq=1 attempt=0 uptime_ms=123 data0=3 data1=4\n", 275u);
    a_step(22u, "{\"op\":\"a_campaign_log\",\"index\":19}", "FI_LOG? 19\n",
           "OK event=6 flags=19 seq=19 attempt=0 uptime_ms=123 data0=5 data1=6\n", 278u);
    a_step(23u, "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n",
           "OK state=2 error=0 ready=1 attempt=0 total=1 log_used=22 log_free=106 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=1 "
           "storage=ram volatile=1 log_volatile=1\n",
           280u);
    a_step(24u, "{\"op\":\"a_campaign_cancel\"}", "FI_CAMP_CANCEL\n",
           "OK state=5 error=0 ready=1 attempt=0 total=1 log_used=23 log_free=105 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
           "storage=ram volatile=1 log_volatile=1\n",
           290u);
    assert(!b.devices[BRIDGE_A].a_campaign_active);
    a_step(25u, "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n",
           "OK state=5 error=0 ready=1 attempt=0 total=1 log_used=23 log_free=105 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
           "storage=ram volatile=1 log_volatile=1\n",
           300u);
    a_step(26u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 310u);
    a_step(27u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=23 log_free=105 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
           "storage=flash volatile=0 log_volatile=1\n",
           320u);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_mode);
    assert(b.devices[BRIDGE_A].a_campaign_ram_log_volatile);
    a_step(28u, "{\"op\":\"a_campaign_log\",\"index\":19}", "FI_LOG? 19\n",
           "OK event=6 flags=19 seq=19 attempt=0 uptime_ms=123 data0=5 data1=6\n", 330u);
    a_step(29u, "{\"op\":\"a_campaign_clear\"}", "FI_LOG_CLEAR\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=0 "
           "storage=flash volatile=0 log_volatile=0\n",
           340u);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_mode);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_committed);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_log_volatile);
    sent[0] = 0;
    feed(202u, 30u, "{\"op\":\"a_campaign_log\",\"index\":0}", 350u);
    assert(!strcmp(sent, "FI_LOG? 0\n"));
    uart(BRIDGE_A, "OK event=6 flags=0 seq=0 attempt=0 uptime_ms=123 data0=1 data1=2\n", 351u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    sent[0] = 0;
    feed(202u, 14u, ram_commit, 210u);
    assert(!strcmp(sent, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n"));
    uart(BRIDGE_A,
         "OK state=0 error=0 ready=1 attempt=0 total=1 log_used=0 log_free=128 "
         "flash_used=17 dac_on=0 storage=ram volatile=0 log_volatile=0\n",
         211u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    a_step(14u, ram_commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n", committed, 210u);
    sent[0] = 0;
    feed(202u, 15u, ram_run, 220u);
    assert(!strcmp(sent, "FI_CAMP_RUN_RAM_UNWIRED 1\n"));
    uart(BRIDGE_A,
         "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
         "flash_used=18 dac_on=0 storage=ram volatile=1 log_volatile=1\n",
         221u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    a_step(14u, ram_commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n", committed, 210u);
    a_step(15u, ram_run, "FI_CAMP_RUN_RAM_UNWIRED 1\n", running, 220u);
    sent[0] = 0;
    bridge_connect(&b, false, 221u);
    assert(!strncmp(sent, "STOP\n", 5u));
    assert(!b.devices[BRIDGE_A].a_campaign_ram_mode);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_committed);

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    a_step(14u, ram_commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n", committed, 210u);
    a_step(15u, ram_run, "FI_CAMP_RUN_RAM_UNWIRED 1\n", running, 220u);
    a_step(16u, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 230u);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_mode);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_committed);

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    a_step(14u, ram_commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n", committed, 210u);
    sent[0] = 0;
    feed(202u, 15u, ram_run, 220u);
    assert(!strcmp(sent, "FI_CAMP_RUN_RAM_UNWIRED 1\n"));
    sent[0] = 0;
    feed(202u, 16u, "{\"op\":\"stop\"}", 221u);
    assert(!strcmp(sent, "STOP\n"));
    assert(strstr(reply(), "stop_sent_unconfirmed"));
    assert(!b.devices[BRIDGE_A].verified);
    assert(!b.devices[BRIDGE_A].a_campaign_ram_mode);

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 200u);
    a_step(14u, ram_commit, "FI_CAMP_COMMIT_RAM_UNWIRED 1\n", committed, 210u);
    a_step(15u, ram_run, "FI_CAMP_RUN_RAM_UNWIRED 1\n", running, 220u);
    a_step(16u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 dac_on=0 unwired=0\n", 230u);
    sent[0] = 0;
    feed(202u, 17u, ram_run, 240u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 18u, ram_commit, 250u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(19u, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 260u);
}

static void test_connected_development_no_output_ports(void)
{
    init();
    open_a_safe(20u);
    a_step(2u, "{\"op\":\"a_period_status\"}", "FI_PERIOD?\n",
           "OK mode=hrtim_dma_unwired_dev run_available=0 active=0 ready=0 steps=0 periods=0 "
           "prepare_cycles=0 armed=0 out=0 unwired=0\n", 30u);
    a_step(3u, "{\"op\":\"a_pmbus_status\"}", "FI_PMBUS?\n",
           "OK mode=unwired_preview target_profile=0 bus_open=0 run_available=0 "
           "clock_hz=170000000\n", 40u);
    a_step(4u, "{\"op\":\"a_pmbus_dry_run\"}", "FI_PMBUS_DRYRUN\n",
           "OK mode=synthetic_only bus_open=0 run_available=0 events=5 "
           "unwired_refused=1\n", 50u);
    a_step(5u,
           "{\"op\":\"a_period_begin\",\"background_code\":2048,"
           "\"post_code\":2048,\"lease_periods\":22,\"step_count\":2,"
           "\"minimum_code\":1000,\"maximum_code\":3000}",
           "FI_PERIOD_BEGIN 2048 2048 22 2 1000 3000\n",
           "OK ready=0 steps=2 period=8059\n", 60u);
    a_step(6u,
           "{\"op\":\"a_period_step\",\"index\":0,\"start_period\":0,"
           "\"end_period\":10,\"duty_code\":2048}",
           "FI_PERIOD_STEP 0 0 10 2048\n", "OK index=0 staged=1\n", 70u);
    a_step(7u,
           "{\"op\":\"a_period_step\",\"index\":1,\"start_period\":10,"
           "\"end_period\":20,\"duty_code\":2500}",
           "FI_PERIOD_STEP 1 10 20 2500\n", "OK index=1 staged=2\n", 80u);
    a_step(8u, "{\"op\":\"a_period_commit\"}", "FI_PERIOD_COMMIT\n",
           "OK ready=1 periods=20 transfer=21 prepare_cycles=3000\n", 90u);
    a_step(9u, "{\"op\":\"a_period_status\"}", "FI_PERIOD?\n",
           "OK mode=hrtim_dma_unwired_dev run_available=0 active=0 ready=1 steps=2 periods=20 "
           "prepare_cycles=3000 armed=0 out=0 unwired=0\n", 100u);
    sent[0] = 0;
    feed(202u, 10u, "{\"op\":\"a_period_run_unwired\"}", 110u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(11u, "{\"op\":\"a_timing_status\"}", "CNT?\n",
           "OK up=100 cmds=2 errs=0 unknown=0 rx_err=0 loop_max_ns=2500 "
           "cmd_max_us=35 tick_max_ns=1800\n", 120u);

    init();
    open_a_safe(20u);
    sent[0] = 0;
    feed(202u, 2u,
         "{\"op\":\"a_period_begin\",\"background_code\":2048,"
         "\"post_code\":2048,\"lease_periods\":22,\"step_count\":33,"
         "\"minimum_code\":1000,\"maximum_code\":3000}",
         30u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}

static void test_connected_development_commands(void)
{
    char long_line[BRIDGE_LINE_MAX + 1u];
    const char *uart_hex;
    const char *uart_hex_end;
    const char *sweep_configured =
        "OK mode=pwm_in_edge_shift_sweep configured=1 committed=0 active=0 armed=0 out=0\n";
    const char *campaign_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 events=0\n";
    const char *pattern_two_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 trig_steps=2 events=0\n";

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"clone_sweep_base_unwired\",\"duration_ms\":2,\"delta_counts\":400,"
           "\"direction\":\"up\",\"delay_ms\":100,\"width_ms\":100,\"interval_ms\":100,"
           "\"count\":1,\"lease_ms\":400,\"ack_reduced_protection\":1}",
           "FI_CLONE_SWEEP_BASE_UNWIRED 2 400 100 100 100 1 400 1\n", sweep_configured, 200u);
    a_step(14,
           "{\"op\":\"clone_sweep_predicate_mode\",\"mode\":\"outside\","
           "\"sense_min_mv\":900,\"sense_max_mv\":1100,\"cooldown_ms\":100}",
           "FI_CLONE_SWEEP_PRED_MODE outside 900 1100 100\n", sweep_configured, 201u);
    sent[0] = 0;
    feed(202u, 15u,
         "{\"op\":\"clone_sweep_predicate_mode\",\"mode\":\"unknown\","
         "\"sense_min_mv\":900,\"sense_max_mv\":1100,\"cooldown_ms\":100}",
         202u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 16u,
         "{\"op\":\"clone_sweep_predicate_mode\",\"mode\":\"inside\","
         "\"sense_min_mv\":900,\"sense_max_mv\":1100,\"cooldown_ms\":5001}",
         203u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_campaign_plan\",\"baseline_mv\":1500,\"delta_mv\":300,"
           "\"direction\":\"up\",\"delay_ms\":100,\"width_ms\":100,"
           "\"interval_ms\":100,\"count\":1,\"lease_ms\":400}",
           "FI_CAMP_PLAN 1500 300 100 100 100 1 400\n", campaign_configured, 200u);
    a_step(14, "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":2,\"timeout_ms\":900}",
           "FI_CAMP_TRIG_PWM_PATTERN 2 900\n", pattern_two_configured, 201u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_count == 2u);
    a_step(15,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":0,"
           "\"minimum_ticks\":140,\"maximum_ticks\":180}",
           "FI_CAMP_TRIG_PWM_STEP 0 140 180\n", campaign_configured, 202u);
    a_step(16,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":1,"
           "\"minimum_ticks\":200,\"maximum_ticks\":240}",
           "FI_CAMP_TRIG_PWM_STEP 1 200 240\n", campaign_configured, 203u);
    sent[0] = 0;
    feed(202u, 17u,
         "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":2,"
         "\"minimum_ticks\":200,\"maximum_ticks\":240}",
         204u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 18u,
         "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":1,"
         "\"minimum_ticks\":241,\"maximum_ticks\":240}",
         205u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 19u, "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":17,\"timeout_ms\":900}",
         206u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(20u,
           "{\"op\":\"a_campaign_trigger_pwm_period_step\",\"index\":0,"
           "\"minimum_period_ticks\":248,\"maximum_period_ticks\":256}",
           "FI_CAMP_TRIG_PWM_PERIOD_STEP 0 248 256\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0 trig_period_steps=1\n",
           207u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_period_mask == 1u);
    sent[0] = 0;
    feed(202u, 21u,
         "{\"op\":\"a_campaign_trigger_pwm_period_step\",\"index\":2,"
         "\"minimum_period_ticks\":248,\"maximum_period_ticks\":256}",
         208u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 22u,
         "{\"op\":\"a_campaign_trigger_pwm_period_step\",\"index\":1,"
         "\"minimum_period_ticks\":248,\"maximum_period_ticks\":247}",
         209u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 23u,
         "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":0,"
         "\"minimum_ticks\":256,\"maximum_ticks\":300}",
         210u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 24u, "{\"op\":\"clone_sweep_status\"}", 211u);
    assert(!strcmp(sent, "FI_CLONE_SWEEP?\n"));
    uart(BRIDGE_A,
         "OK mode=pwm_in_edge_shift_sweep active=1 total=2 attempted=1 result=2 "
         "error=0 armed=0 out=0\n",
         212u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(strstr(reply(), "\"uart_hex\":\"4f4b20"));
    assert(strstr(reply(), "\"pending_kind\":"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    sent[0] = 0;
    feed(202u, 13u, "{\"op\":\"clone_sweep_status\"}", 200u);
    assert(!strcmp(sent, "FI_CLONE_SWEEP?\n"));
    memset(long_line, 'Q', BRIDGE_LINE_MAX - 1u);
    long_line[BRIDGE_LINE_MAX - 1u] = '\n';
    long_line[BRIDGE_LINE_MAX] = '\0';
    uart(BRIDGE_A, long_line, 201u);
    assert(strstr(reply(), "\"uart_len\":768"));
    uart_hex = strstr(reply(), "\"uart_hex\":\"");
    assert(uart_hex);
    uart_hex += strlen("\"uart_hex\":\"");
    uart_hex_end = strchr(uart_hex, '"');
    assert(uart_hex_end);
    assert((size_t)(uart_hex_end - uart_hex) == BRIDGE_LINE_MAX * 2u);
    assert(uart_hex_end[-2] == '0' && uart_hex_end[-1] == 'a');
    assert(((unsigned)bridge_peek(&b)->bytes[16] | ((unsigned)bridge_peek(&b)->bytes[17] << 8u)) <=
           BRIDGE_MAX_PAYLOAD);
    assert(!b.devices[BRIDGE_A].verified);
    drain();
}
static void test_connected_development_maximum_pattern(void)
{
    const char *campaign_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 events=0\n";
    const char *pattern_sixteen_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 trig_steps=16 events=0\n";
    char json[192];
    char command[96];
    char line[128];
    uint32_t index;
    uint32_t sequence;
    uint64_t now;

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", campaign_configured, 200u);
    a_step(14u, "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":16,\"timeout_ms\":900}",
           "FI_CAMP_TRIG_PWM_PATTERN 16 900\n", pattern_sixteen_configured, 210u);
    sequence = 15u;
    now = 220u;
    for (index = 0u; index < 16u; ++index)
    {
        (void)snprintf(json, sizeof json,
                       "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":%u,"
                       "\"minimum_ticks\":70,\"maximum_ticks\":95}",
                       (unsigned)index);
        (void)snprintf(command, sizeof command, "FI_CAMP_TRIG_PWM_STEP %u 70 95\n",
                       (unsigned)index);
        a_step(sequence, json, command, campaign_configured, now);
        sequence += 1u;
        now += 10u;
    }
    assert(b.devices[BRIDGE_A].a_pwm_pattern_high_mask == UINT16_MAX);
    a_step(sequence,
           "{\"op\":\"a_campaign_trigger_pwm_period_step\",\"index\":15,"
           "\"minimum_period_ticks\":240,\"maximum_period_ticks\":260}",
           "FI_CAMP_TRIG_PWM_PERIOD_STEP 15 240 260\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0 trig_period_steps=1\n",
           now);
    sequence += 1u;
    now += 10u;
    a_step(sequence, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":15}",
           "FI_CAMP_TRIG_PWM_STEP? 15\n",
           "OK index=15 hi_min=70 hi_max=95 per_min=240 per_max=260\n", now);
    sequence += 1u;
    now += 10u;
    assert(b.devices[BRIDGE_A].a_pwm_pattern_period_mask == 0x8000u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == 0x8000u);
    sent[0] = 0;
    feed(202u, sequence,
         "{\"op\":\"a_campaign_run_unwired\","
         "\"ack_reduced_protection\":1}",
         now);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sequence += 1u;
    now += 10u;
    for (index = 0u; index < 15u; ++index)
    {
        (void)snprintf(json, sizeof json,
                       "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":%u}",
                       (unsigned)index);
        (void)snprintf(command, sizeof command, "FI_CAMP_TRIG_PWM_STEP? %u\n", (unsigned)index);
        (void)snprintf(line, sizeof line, "OK index=%u hi_min=70 hi_max=95 per_min=0 per_max=0\n",
                       (unsigned)index);
        a_step(sequence, json, command, line, now);
        sequence += 1u;
        now += 10u;
    }
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == UINT16_MAX);
    a_step(sequence, "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}",
           "FI_CAMP_RUN_UNWIRED 1\n",
           "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
           "dac_on=0\n",
           now);

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", campaign_configured, 200u);
    sent[0] = 0;
    feed(202u, 14u,
         "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":16,"
         "\"timeout_ms\":900}",
         210u);
    assert(!strcmp(sent, "FI_CAMP_TRIG_PWM_PATTERN 16 900\n"));
    uart(BRIDGE_A,
         "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
         "dac_on=0 trig_steps=15 events=0\n",
         211u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

}

static void test_connected_development_pattern_readback(void)
{
    const char *campaign_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 events=0\n";
    const char *pattern_one_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 trig_steps=1 events=0\n";
    const char *pattern_two_configured =
        "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
        "dac_on=0 trig_steps=2 events=0\n";
    const char *plan = "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
                       "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
                       "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}";
    const char *run = "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}";

    prepare_connected_program(true);
    sent[0] = 0;
    feed(202u, 13u, run, 200u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(14u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", campaign_configured, 210u);
    a_step(15u, "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":2,\"timeout_ms\":900}",
           "FI_CAMP_TRIG_PWM_PATTERN 2 900\n", pattern_two_configured, 220u);
    a_step(16u,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":0,"
           "\"minimum_ticks\":70,\"maximum_ticks\":95}",
           "FI_CAMP_TRIG_PWM_STEP 0 70 95\n", campaign_configured, 230u);
    a_step(17u,
           "{\"op\":\"a_campaign_trigger_pwm_period_step\",\"index\":0,"
           "\"minimum_period_ticks\":240,\"maximum_period_ticks\":260}",
           "FI_CAMP_TRIG_PWM_PERIOD_STEP 0 240 260\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0 trig_period_steps=1\n",
           240u);
    a_step(18u,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":1,"
           "\"minimum_ticks\":80,\"maximum_ticks\":100}",
           "FI_CAMP_TRIG_PWM_STEP 1 80 100\n", campaign_configured, 250u);
    sent[0] = 0;
    feed(202u, 19u, run, 260u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(20u, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":0}",
           "FI_CAMP_TRIG_PWM_STEP? 0\n", "OK index=0 hi_min=70 hi_max=95 per_min=240 per_max=260\n",
           270u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == 1u);
    sent[0] = 0;
    feed(202u, 21u, run, 280u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(22u, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":1}",
           "FI_CAMP_TRIG_PWM_STEP? 1\n", "OK index=1 hi_min=80 hi_max=100 per_min=0 per_max=0\n",
           290u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == 3u);
    a_step(23u,
           "{\"op\":\"a_campaign_trigger_pwm_period_step\",\"index\":0,"
           "\"minimum_period_ticks\":242,\"maximum_period_ticks\":258}",
           "FI_CAMP_TRIG_PWM_PERIOD_STEP 0 242 258\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0 trig_period_steps=1\n",
           295u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == 2u);
    sent[0] = 0;
    feed(202u, 24u, run, 296u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(25u, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":0}",
           "FI_CAMP_TRIG_PWM_STEP? 0\n", "OK index=0 hi_min=70 hi_max=95 per_min=242 per_max=258\n",
           297u);
    a_step(26u, run, "FI_CAMP_RUN_UNWIRED 1\n",
           "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
           "dac_on=0\n",
           300u);

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", campaign_configured, 200u);
    a_step(14u, "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":1,\"timeout_ms\":900}",
           "FI_CAMP_TRIG_PWM_PATTERN 1 900\n", pattern_one_configured, 210u);
    a_step(15u,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":0,"
           "\"minimum_ticks\":70,\"maximum_ticks\":95}",
           "FI_CAMP_TRIG_PWM_STEP 0 70 95\n", campaign_configured, 220u);
    a_step(16u, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":0}",
           "FI_CAMP_TRIG_PWM_STEP? 0\n", "OK index=0 hi_min=70 hi_max=95 per_min=0 per_max=0\n",
           230u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == 1u);
    a_step(17u,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":0,"
           "\"minimum_ticks\":80,\"maximum_ticks\":100}",
           "FI_CAMP_TRIG_PWM_STEP 0 80 100\n", campaign_configured, 240u);
    assert(b.devices[BRIDGE_A].a_pwm_pattern_readback_mask == 0u);
    sent[0] = 0;
    feed(202u, 18u, run, 250u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(19u, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":0}",
           "FI_CAMP_TRIG_PWM_STEP? 0\n", "OK index=0 hi_min=80 hi_max=100 per_min=0 per_max=0\n",
           260u);
    a_step(20u, run, "FI_CAMP_RUN_UNWIRED 1\n",
           "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
           "dac_on=0\n",
           270u);

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", campaign_configured, 200u);
    a_step(14u, "{\"op\":\"a_campaign_trigger_pwm_pattern\",\"steps\":1,\"timeout_ms\":900}",
           "FI_CAMP_TRIG_PWM_PATTERN 1 900\n", pattern_one_configured, 210u);
    a_step(15u,
           "{\"op\":\"a_campaign_trigger_pwm_step\",\"index\":0,"
           "\"minimum_ticks\":70,\"maximum_ticks\":95}",
           "FI_CAMP_TRIG_PWM_STEP 0 70 95\n", campaign_configured, 220u);
    sent[0] = 0;
    feed(202u, 16u, "{\"op\":\"a_campaign_trigger_pwm_step_readback\",\"index\":0}", 230u);
    assert(!strcmp(sent, "FI_CAMP_TRIG_PWM_STEP? 0\n"));
    uart(BRIDGE_A, "OK index=0 hi_min=70 hi_max=96 per_min=0 per_max=0\n", 231u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

}
static void test_connected_development_lease_axis(void)
{
    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_axis\",\"field\":\"lease_ms\","
           "\"first_direction\":\"up\",\"first\":1200,"
           "\"step_direction\":\"down\",\"step\":100,\"choices\":3}",
           "FI_CAMP_AXIS lease_ms 1200 -100 3\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           200u);
    sent[0] = 0;
    feed(202u, 14u,
         "{\"op\":\"a_campaign_axis\",\"field\":\"lease_ms\","
         "\"first_direction\":\"up\",\"first\":4001,"
         "\"step_direction\":\"up\",\"step\":0,\"choices\":1}",
         210u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
static void test_connected_development_offset(void)
{
    const char *plan = "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
                       "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
                       "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}";
    const char *base = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                       "dac_on=0 offset_ms=0 events=0\n";
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                             "dac_on=0 offset_ms=5 events=0\n";

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", base, 195u);
    a_step(14u, "{\"op\":\"a_campaign_offset\",\"offset_ms\":5}", "FI_CAMP_OFFSET 5\n", configured,
           200u);
    a_step(15u,
           "{\"op\":\"a_campaign_axis\",\"field\":\"offset_ms\","
           "\"first_direction\":\"up\",\"first\":5,"
           "\"step_direction\":\"up\",\"step\":2,\"choices\":3}",
           "FI_CAMP_AXIS offset_ms 5 2 3\n", configured, 210u);
    sent[0] = 0;
    feed(202u, 16u, "{\"op\":\"a_campaign_offset\",\"offset_ms\":2148}", 220u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 17u,
         "{\"op\":\"a_campaign_axis\",\"field\":\"offset_ms\","
         "\"first_direction\":\"up\",\"first\":1,"
         "\"step_direction\":\"down\",\"step\":2,\"choices\":2}",
         230u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", base, 195u);
    sent[0] = 0;
    feed(202u, 14u, "{\"op\":\"a_campaign_offset\",\"offset_ms\":5}", 200u);
    assert(!strcmp(sent, "FI_CAMP_OFFSET 5\n"));
    uart(BRIDGE_A,
         "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
         "dac_on=0 offset_ms=6 events=0\n",
         201u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

}
static void test_connected_development_predicate_mode(void)
{
    const char *plan = "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
                       "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
                       "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}";
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                             "dac_on=0 events=0\n";
    const char *mode = "{\"op\":\"a_campaign_predicate_mode\",\"mode\":2,\"minimum_mv\":900,"
                       "\"maximum_mv\":1100,\"cooldown_ms\":25,\"timeout_ms\":900}";
    const char *readback =
        "OK mode=2 min_mv=900 max_mv=1100 cooldown_ms=25 trigger_timeout_ms=900\n";

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 195u);
    a_step(14u, mode, "FI_CAMP_PRED_MODE 2 900 1100 25 900\n", configured, 200u);
    sent[0] = 0;
    feed(202u, 15u, "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}", 205u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(16u, "{\"op\":\"a_campaign_predicate_mode_readback\"}", "FI_CAMP_PRED?\n", readback,
           210u);
    assert(b.devices[BRIDGE_A].a_predicate_mode_verified);
    sent[0] = 0;
    feed(202u, 17u, "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}", 220u);
    assert(!strcmp(sent, "FI_CAMP_RUN_UNWIRED 1\n"));
    uart(BRIDGE_A,
         "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
         "dac_on=0\n",
         221u);
    assert(strstr(reply(), "uart_hex"));
    drain();

    prepare_connected_program(true);
    a_step(13u, plan, "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n", configured, 195u);
    a_step(14u, mode, "FI_CAMP_PRED_MODE 2 900 1100 25 900\n", configured, 200u);
    sent[0] = 0;
    feed(202u, 15u, "{\"op\":\"a_campaign_predicate_mode_readback\"}", 210u);
    assert(!strcmp(sent, "FI_CAMP_PRED?\n"));
    uart(BRIDGE_A, "OK mode=2 min_mv=900 max_mv=1101 cooldown_ms=25 trigger_timeout_ms=900\n",
         211u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

}
static void test_connected_development_rule_extended_kinds(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                             "dac_on=0 events=0 trig=8 rule_nodes=1 rule_stages=1\n";

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           200u);
    a_step(14u, "{\"op\":\"a_campaign_rule_begin\",\"nodes\":1,\"stages\":1,\"timeout_ms\":900}",
           "FI_CAMP_RULE_BEGIN 1 1 900\n", configured, 210u);
    a_step(15u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":10,\"lo\":80,\"hi\":90,"
           "\"aux_lo\":3,\"aux_hi\":1,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 10 80 90 3 1 0\n", configured, 220u);
    a_step(16u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=10 lo=80 hi=90 aux_lo=3 aux_hi=1 age_ms=0\n", 230u);
    a_step(17u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":15,\"lo\":10,\"hi\":20,"
           "\"aux_lo\":1,\"aux_hi\":2,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 15 10 20 1 2 0\n", configured, 240u);
    a_step(18u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=15 lo=10 hi=20 aux_lo=1 aux_hi=2 age_ms=0\n", 250u);
    a_step(19u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":3,\"lo\":7,\"hi\":4,"
           "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 3 7 4 0 0 0\n", configured, 260u);
    a_step(20u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=3 lo=7 hi=4 aux_lo=0 aux_hi=0 age_ms=0\n", 270u);
    a_step(21u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":16,\"lo\":4900,\"hi\":5100,"
           "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":2}",
           "FI_CAMP_RULE_NODE 0 16 4900 5100 0 0 2\n", configured, 280u);
    a_step(22u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=16 lo=4900 hi=5100 aux_lo=0 aux_hi=0 age_ms=2\n", 290u);
    a_step(23u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":17,\"lo\":4900,\"hi\":5100,"
           "\"aux_lo\":3,\"aux_hi\":1,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 17 4900 5100 3 1 0\n", configured, 300u);
    a_step(24u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=17 lo=4900 hi=5100 aux_lo=3 aux_hi=1 age_ms=0\n", 310u);
    sent[0] = 0;
    feed(202u, 25u,
         "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":3,\"lo\":8,\"hi\":8,"
         "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":0}",
         320u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 26u,
         "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":16,\"lo\":0,\"hi\":10001,"
         "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":0}",
         330u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 27u,
         "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":17,\"lo\":0,\"hi\":10000,"
         "\"aux_lo\":1,\"aux_hi\":1,\"age_ms\":0}",
         340u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
static void test_connected_development_rule_readback(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                             "dac_on=0 events=0 trig=8 rule_nodes=3 rule_stages=1\n";
    const char *run = "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}";

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           200u);
    a_step(14u, "{\"op\":\"a_campaign_rule_begin\",\"nodes\":3,\"stages\":1,\"timeout_ms\":900}",
           "FI_CAMP_RULE_BEGIN 3 1 900\n", configured, 210u);
    a_step(15u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":1,\"lo\":70,\"hi\":95,"
           "\"aux_lo\":240,\"aux_hi\":260,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 1 70 95 240 260 0\n", configured, 220u);
    a_step(16u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":1,\"kind\":2,\"lo\":900,\"hi\":1100,"
           "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":1}",
           "FI_CAMP_RULE_NODE 1 2 900 1100 0 0 1\n", configured, 230u);
    a_step(17u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":2,\"kind\":5,\"lo\":0,\"hi\":0,"
           "\"aux_lo\":0,\"aux_hi\":0,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 2 5 0 0 0 0 0\n", configured, 240u);
    a_step(18u,
           "{\"op\":\"a_campaign_rule_stage\",\"index\":0,\"first\":0,\"count\":3,"
           "\"min_ms\":0,\"max_ms\":900}",
           "FI_CAMP_RULE_STAGE 0 0 3 0 900\n", configured, 250u);
    sent[0] = 0;
    feed(202u, 19u, run, 260u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(20u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=1 lo=70 hi=95 aux_lo=240 aux_hi=260 age_ms=0\n", 270u);
    a_step(21u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":1}", "FI_CAMP_RULE_NODE? 1\n",
           "OK index=1 node_kind=2 lo=900 hi=1100 aux_lo=0 aux_hi=0 age_ms=1\n", 280u);
    a_step(22u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":2}", "FI_CAMP_RULE_NODE? 2\n",
           "OK index=2 node_kind=5 lo=0 hi=0 aux_lo=0 aux_hi=0 age_ms=0\n", 290u);
    a_step(23u, "{\"op\":\"a_campaign_rule_stage_readback\",\"index\":0}",
           "FI_CAMP_RULE_STAGE? 0\n", "OK index=0 first=0 count=3 min_ms=0 max_ms=900\n", 300u);
    sent[0] = 0;
    feed(202u, 24u, run, 310u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(25u, "{\"op\":\"a_campaign_rule_readback\"}", "FI_CAMP_RULE?\n",
           "OK nodes=3 stages=1 node_mask=7 stage_mask=1 timeout_ms=900 hash=3896231542 "
           "valid=1 sampled_pwm=1\n",
           320u);
    assert(b.devices[BRIDGE_A].a_rule_summary_verified);
    a_step(26u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":1,\"lo\":70,\"hi\":95,"
           "\"aux_lo\":240,\"aux_hi\":260,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 1 70 95 240 260 0\n", configured, 325u);
    assert(!b.devices[BRIDGE_A].a_rule_summary_verified);
    assert(b.devices[BRIDGE_A].a_rule_node_readback_mask == 6u);
    sent[0] = 0;
    feed(202u, 27u, run, 326u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(28u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", "FI_CAMP_RULE_NODE? 0\n",
           "OK index=0 node_kind=1 lo=70 hi=95 aux_lo=240 aux_hi=260 age_ms=0\n", 327u);
    a_step(29u, "{\"op\":\"a_campaign_rule_readback\"}", "FI_CAMP_RULE?\n",
           "OK nodes=3 stages=1 node_mask=7 stage_mask=1 timeout_ms=900 hash=3896231542 "
           "valid=1 sampled_pwm=1\n",
           328u);
    a_step(30u, run, "FI_CAMP_RUN_UNWIRED 1\n",
           "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
           "dac_on=0\n",
           330u);
    assert(b.devices[BRIDGE_A].a_campaign_active);
    sent[0] = 0;
    bridge_connect(&b, false, 331u);
    assert(!strncmp(sent, "STOP\n", 5u));
    assert(!b.devices[BRIDGE_A].a_campaign_active);

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           200u);
    sent[0] = 0;
    feed(202u, 14u, run, 210u);
    assert(!strcmp(sent, "FI_CAMP_RUN_UNWIRED 1\n"));
    assert(b.devices[BRIDGE_A].pending && b.devices[BRIDGE_A].a_campaign_active);
    sent[0] = 0;
    bridge_connect(&b, false, 211u);
    assert(!strncmp(sent, "STOP\n", 5u));
    assert(!b.devices[BRIDGE_A].a_campaign_active);

    prepare_connected_program(true);
    b.devices[BRIDGE_A].a_campaign_active = true;
    a_step(13u, "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n",
           "OK state=4 error=0 ready=1 attempt=1 total=1 log_used=4 log_free=124 "
           "dac_on=0 events=2\n",
           200u);
    assert(!b.devices[BRIDGE_A].a_campaign_active);
    sent[0] = 0;
    bridge_connect(&b, false, 201u);
    assert(strncmp(sent, "STOP\n", 5u));

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           200u);
    a_step(14u, "{\"op\":\"a_campaign_rule_begin\",\"nodes\":3,\"stages\":1,\"timeout_ms\":900}",
           "FI_CAMP_RULE_BEGIN 3 1 900\n", configured, 210u);
    a_step(15u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":1,\"lo\":70,\"hi\":95,"
           "\"aux_lo\":240,\"aux_hi\":260,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 1 70 95 240 260 0\n", configured, 220u);
    sent[0] = 0;
    feed(202u, 16u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", 230u);
    assert(!strcmp(sent, "FI_CAMP_RULE_NODE? 0\n"));
    uart(BRIDGE_A, "OK index=0 kind=1 lo=70 hi=95 aux_lo=240 aux_hi=260 age_ms=0\n", 231u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":1,\"width_ms\":1,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 1 1 0 1 1000\n",
           "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           200u);
    a_step(14u, "{\"op\":\"a_campaign_rule_begin\",\"nodes\":3,\"stages\":1,\"timeout_ms\":900}",
           "FI_CAMP_RULE_BEGIN 3 1 900\n", configured, 210u);
    a_step(15u,
           "{\"op\":\"a_campaign_rule_node\",\"index\":0,\"kind\":1,\"lo\":70,\"hi\":95,"
           "\"aux_lo\":240,\"aux_hi\":260,\"age_ms\":0}",
           "FI_CAMP_RULE_NODE 0 1 70 95 240 260 0\n", configured, 220u);
    sent[0] = 0;
    feed(202u, 16u, "{\"op\":\"a_campaign_rule_node_readback\",\"index\":0}", 230u);
    assert(!strcmp(sent, "FI_CAMP_RULE_NODE? 0\n"));
    uart(BRIDGE_A, "OK index=0 node_kind=1 lo=70 hi=96 aux_lo=240 aux_hi=260 age_ms=0\n", 231u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();
}
static void test_connected_development_response_rule(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 log_used=0 log_free=128 "
                             "dac_on=0 events=0\n";
    const char *begin = "{\"op\":\"a_campaign_response_begin\",\"nodes\":1,\"window_start_ms\":0,"
                        "\"window_end_ms\":300,\"timeout_ms\":500,\"cooldown_ms\":0,"
                        "\"active_watchdog_ms\":600}";
    const char *node = "{\"op\":\"a_campaign_response_node\",\"index\":0,\"kind\":2,"
                       "\"lower\":200,\"upper\":400,\"run_length\":0,\"maximum_gap_ms\":0}";
    const char *run = "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}";

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":5,\"width_ms\":20,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 5 20 0 1 1000\n", configured, 200u);
    a_step(14u, begin, "FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600\n", configured, 210u);
    assert(b.devices[BRIDGE_A].a_response_active);
    a_step(15u, node, "FI_CAMP_RESPONSE_NODE 0 2 200 400 0 0\n", configured, 220u);
    sent[0] = 0;
    feed(202u, 16u, run, 225u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(17u, "{\"op\":\"a_campaign_response_node_readback\",\"index\":0}",
           "FI_CAMP_RESPONSE_NODE? 0\n",
           "OK index=0 node_kind=2 lower=200 upper=400 run_length=0 maximum_gap_ms=0\n", 230u);
    assert(b.devices[BRIDGE_A].a_response_readback_mask == 1u);
    sent[0] = 0;
    feed(202u, 18u, run, 235u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(19u, "{\"op\":\"a_campaign_response_readback\"}", "FI_CAMP_RESPONSE?\n",
           "OK nodes=1 node_mask=1 window_start_ms=0 window_end_ms=300 timeout_ms=500 "
           "cooldown_ms=0 active_watchdog_ms=600 hash=2379829834 valid=1\n",
           240u);
    assert(b.devices[BRIDGE_A].a_response_summary_verified);
    sent[0] = 0;
    feed(202u, 20u, run, 245u);
    assert(!strcmp(sent, "FI_CAMP_RUN_UNWIRED 1\n"));
    uart(BRIDGE_A,
         "OK state=1 error=0 ready=1 attempt=0 total=1 log_used=1 log_free=127 "
         "dac_on=0\n",
         246u);
    assert(strstr(reply(), "uart_hex"));
    drain();

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":5,\"width_ms\":20,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 5 20 0 1 1000\n", configured, 200u);
    a_step(14u, begin, "FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600\n", configured, 210u);
    sent[0] = 0;
    feed(202u, 15u,
         "{\"op\":\"a_campaign_response_node\",\"index\":0,\"kind\":3,"
         "\"lower\":1,\"upper\":0,\"run_length\":0,\"maximum_gap_ms\":0}",
         215u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(16u, node, "FI_CAMP_RESPONSE_NODE 0 2 200 400 0 0\n", configured, 220u);
    sent[0] = 0;
    feed(202u, 17u, "{\"op\":\"a_campaign_response_node_readback\",\"index\":0}", 230u);
    assert(!strcmp(sent, "FI_CAMP_RESPONSE_NODE? 0\n"));
    uart(BRIDGE_A, "OK index=0 node_kind=2 lower=201 upper=400 run_length=0 maximum_gap_ms=0\n",
         231u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    a_step(13u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":5,\"width_ms\":20,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 5 20 0 1 1000\n", configured, 200u);
    a_step(14u, begin, "FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600\n", configured, 210u);
    assert(b.devices[BRIDGE_A].a_response_active);
    a_step(15u, "{\"op\":\"a_campaign_clear\"}", "FI_LOG_CLEAR\n", configured, 220u);
    assert(!b.devices[BRIDGE_A].a_response_active);
    a_step(16u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":5,\"width_ms\":20,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 5 20 0 1 1000\n", configured, 230u);
    a_step(17u, begin, "FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600\n", configured, 240u);
    assert(b.devices[BRIDGE_A].a_response_active);
    a_step(18u,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2048,\"delta_code\":480,"
           "\"direction\":\"up\",\"delay_ms\":5,\"width_ms\":20,"
           "\"interval_ms\":0,\"count\":1,\"lease_ms\":1000}",
           "FI_CAMP_PWM_PLAN 2048 480 5 20 0 1 1000\n", configured, 250u);
    assert(!b.devices[BRIDGE_A].a_response_active);
}
static void test_connected_development_variable_duty_follow(void)
{
    const char *run = "{\"op\":\"clone_follow_unwired\",\"capture_ms\":1,"
                      "\"period_min_ticks\":248,\"period_max_ticks\":256,"
                      "\"high_min_ticks\":50,\"high_max_ticks\":190,\"lease_ms\":1000,"
                      "\"ack_reduced_protection\":1}";
    const char *active =
        "OK mode=pwm_in_variable_duty_identity configured=1 active=1 capture_ms=1 "
        "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
        "extend_counts=0 "
        "lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 input_per_max=253 "
        "input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=250 line_per_mean=252 "
        "line_per_max=253 line_hi_min=61 "
        "line_hi_max=181 timeout_per=12800 source_edges=120 loss=0 lease_left_ms=999 "
        "armed=1 out=1 unwired=1\n";
    const char *stopped =
        "OK mode=pwm_in_variable_duty_identity configured=1 active=0 capture_ms=1 "
        "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
        "extend_counts=0 "
        "lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 input_per_max=253 "
        "input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=250 line_per_mean=252 "
        "line_per_max=253 line_hi_min=61 "
        "line_hi_max=181 timeout_per=12800 source_edges=120 loss=0 lease_left_ms=0 "
        "armed=0 out=0 unwired=0\n";

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    sent[0] = 0;
    feed(202u, 13u,
         "{\"op\":\"clone_follow_unwired\",\"capture_ms\":1,"
         "\"period_min_ticks\":248,\"period_max_ticks\":256,"
         "\"high_min_ticks\":50,\"high_max_ticks\":190,\"lease_ms\":1000}",
         200u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(14u, run, "FI_CLONE_FOLLOW_UNWIRED 1 248 256 50 190 1000 1\n", active, 210u);
    assert(b.devices[BRIDGE_A].running && b.devices[BRIDGE_A].a_output_unwired);
    a_step(15u, "{\"op\":\"clone_follow_status\"}", "FI_CLONE_FOLLOW?\n", active, 220u);
    sent[0] = 0;
    feed(101u, 3u, "{\"op\":\"query\",\"query\":\"status\"}", 221u);
    assert(!strcmp(sent, "ST?\n"));
    bridge_tick(&b, 222u);
    assert(b.devices[BRIDGE_A].running && !strcmp(sent, "ST?\n"));
    uart(BRIDGE_B, "OK out=1 drive=1 passive=0 source_lease_active=1 acq_busy=0 dacs=-1 dacg=-1\n",
         223u);
    assert(strstr(reply(), "uart_hex") && b.devices[BRIDGE_A].running);
    drain();
    sent[0] = 0;
    feed(101u, 4u,
         "{\"op\":\"v2_delay\",\"reference\":\"GPU\",\"signal\":\"LINE\","
         "\"edge\":\"F\",\"selector\":900,\"duration_ms\":100}",
         224u);
    assert(!strcmp(sent, "DLY GPU LINE F 900 100\n"));
    uart(BRIDGE_B, "OK n=10 per_mean=1000 dly_mean=500 snap=2\n", 225u);
    assert(strstr(reply(), "uart_hex") && b.devices[BRIDGE_A].running);
    drain();
    a_step(16u, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 230u);
    a_step(17u, "{\"op\":\"clone_follow_status\"}", "FI_CLONE_FOLLOW?\n", stopped, 240u);
    assert(!b.devices[BRIDGE_A].running);

    b.devices[BRIDGE_A].running = true;
    b.devices[BRIDGE_A].a_output_mode = 2u;
    sent[0] = 0;
    feed(202u, 18u, "{\"op\":\"clone_follow_status\"}", 250u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    sent[0] = 0;
    feed(202u, 13u, run, 200u);
    assert(!strcmp(sent, "FI_CLONE_FOLLOW_UNWIRED 1 248 256 50 190 1000 1\n"));
    uart(BRIDGE_A,
         "OK mode=pwm_in_variable_duty_identity configured=1 active=1 capture_ms=1 "
         "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
         "extend_counts=0 "
         "lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 input_per_max=253 "
         "input_hi_min=60 input_hi_max=191 line_n=675 line_per_min=250 line_per_mean=252 "
         "line_per_max=253 line_hi_min=61 "
         "line_hi_max=181 timeout_per=12800 source_edges=120 loss=0 lease_left_ms=999 "
         "armed=1 out=1 unwired=1\n",
         201u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    sent[0] = 0;
    feed(202u, 13u, run, 200u);
    assert(!strcmp(sent, "FI_CLONE_FOLLOW_UNWIRED 1 248 256 50 190 1000 1\n"));
    uart(BRIDGE_A,
         "OK mode=pwm_in_variable_duty_identity configured=1 active=1 capture_ms=1 "
         "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
         "extend_counts=0 "
         "lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=251 input_per_max=253 "
         "input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=252 line_per_mean=256 "
         "line_per_max=256 line_hi_min=61 "
         "line_hi_max=181 timeout_per=12800 source_edges=120 loss=0 lease_left_ms=999 "
         "armed=1 out=1 unwired=1\n",
         201u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    a_step(13u, run, "FI_CLONE_FOLLOW_UNWIRED 1 248 256 50 190 1000 1\n", active, 210u);
    b_step(3u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z drive=0 passive=1 source_lease_active=1 acq_busy=0 dacs=-1 dacg=-1\n", 220u);
    assert(!b.devices[BRIDGE_B].b_gpu_on && b.devices[BRIDGE_A].running);
    sent[0] = 0;
    bridge_tick(&b, 222u);
    assert(!strcmp(sent, "STOP\n") && !b.devices[BRIDGE_A].verified);
    drain();
}
static void test_connected_development_variable_duty_extend(void)
{
    const char *run = "{\"op\":\"clone_follow_extend_unwired\",\"capture_ms\":1,"
                      "\"period_min_ticks\":248,\"period_max_ticks\":256,"
                      "\"high_min_ticks\":50,\"high_max_ticks\":190,\"extend_counts\":400,"
                      "\"lease_ms\":1000,\"ack_reduced_protection\":1}";
    const char *active =
        "OK mode=pwm_in_variable_duty_extend configured=1 active=1 capture_ms=1 "
        "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
        "extend_counts=400 lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 "
        "input_per_max=253 input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=250 "
        "line_per_mean=252 line_per_max=253 line_hi_min=61 line_hi_max=181 "
        "timeout_per=12800 source_edges=120 loss=0 lease_left_ms=999 "
        "armed=1 out=1 unwired=1\n";
    const char *stopped =
        "OK mode=pwm_in_variable_duty_extend configured=1 active=0 capture_ms=1 "
        "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
        "extend_counts=400 lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 "
        "input_per_max=253 input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=250 "
        "line_per_mean=252 line_per_max=253 line_hi_min=61 line_hi_max=181 "
        "timeout_per=12800 source_edges=120 loss=0 lease_left_ms=0 "
        "armed=0 out=0 unwired=0\n";

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    sent[0] = 0;
    feed(202u, 13u,
         "{\"op\":\"clone_follow_extend_unwired\",\"capture_ms\":1,"
         "\"period_min_ticks\":248,\"period_max_ticks\":256,"
         "\"high_min_ticks\":50,\"high_max_ticks\":190,\"extend_counts\":400,"
         "\"lease_ms\":1000}",
         200u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 14u,
         "{\"op\":\"clone_follow_extend_unwired\",\"capture_ms\":1,"
         "\"period_min_ticks\":248,\"period_max_ticks\":256,"
         "\"high_min_ticks\":50,\"high_max_ticks\":190,\"extend_counts\":95,"
         "\"lease_ms\":1000,\"ack_reduced_protection\":1}",
         201u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    sent[0] = 0;
    feed(202u, 15u,
         "{\"op\":\"clone_follow_extend_unwired\",\"capture_ms\":1,"
         "\"period_min_ticks\":248,\"period_max_ticks\":256,"
         "\"high_min_ticks\":50,\"high_max_ticks\":190,\"extend_counts\":833,"
         "\"lease_ms\":1000,\"ack_reduced_protection\":1}",
         202u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(16u, run, "FI_CLONE_FOLLOW_EXTEND_UNWIRED 1 248 256 50 190 400 1000 1\n", active, 210u);
    a_step(17u, "{\"op\":\"clone_follow_status\"}", "FI_CLONE_FOLLOW?\n", active, 220u);
    a_step(18u, "{\"op\":\"stop\"}", "STOP\n", "OK armed=0 out=0 pa9=1 unwired=0\n", 230u);
    a_step(19u, "{\"op\":\"clone_follow_status\"}", "FI_CLONE_FOLLOW?\n", stopped, 240u);
    assert(!b.devices[BRIDGE_A].running);

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    sent[0] = 0;
    feed(202u, 13u, run, 200u);
    assert(!strcmp(sent, "FI_CLONE_FOLLOW_EXTEND_UNWIRED 1 248 256 50 190 400 1000 1\n"));
    uart(BRIDGE_A,
         "OK mode=pwm_in_variable_duty_extend configured=1 active=1 capture_ms=1 "
         "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
         "extend_counts=399 lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 "
         "input_per_max=253 input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=250 "
         "line_per_mean=252 line_per_max=253 line_hi_min=61 line_hi_max=181 "
         "timeout_per=12800 source_edges=120 loss=0 lease_left_ms=999 "
         "armed=1 out=1 unwired=1\n",
         201u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    prepare_connected_program(true);
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_streaming = false;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 200u;
    sent[0] = 0;
    feed(202u, 13u, run, 200u);
    assert(!strcmp(sent, "FI_CLONE_FOLLOW_EXTEND_UNWIRED 1 248 256 50 190 400 1000 1\n"));
    uart(BRIDGE_A,
         "OK mode=pwm_in_variable_duty_identity configured=1 active=1 capture_ms=1 "
         "period_min_ticks=248 period_max_ticks=256 high_min_ticks=50 high_max_ticks=190 "
         "extend_counts=400 lease_ms=1000 input_n=675 input_per_min=250 input_per_mean=252 "
         "input_per_max=253 input_hi_min=60 input_hi_max=180 line_n=675 line_per_min=250 "
         "line_per_mean=252 line_per_max=253 line_hi_min=61 line_hi_max=181 "
         "timeout_per=12800 source_edges=120 loss=0 lease_left_ms=999 "
         "armed=1 out=1 unwired=1\n",
         201u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();
}
static void diag_test_put32(uint8_t *bytes, size_t *pos, uint32_t value)
{
    bytes[(*pos)++] = (uint8_t)value;
    bytes[(*pos)++] = (uint8_t)(value >> 8u);
    bytes[(*pos)++] = (uint8_t)(value >> 16u);
    bytes[(*pos)++] = (uint8_t)(value >> 24u);
}
static uint32_t diag_test_crc(uint32_t state, uint32_t expected, uint32_t count,
                              const uint16_t *codes, const uint32_t *ticks)
{
    uint8_t bytes[4u + 7u * 4u + 32u * 8u];
    uint32_t i;
    size_t pos = 0u;
    memcpy(bytes, "FAD1", 4u);
    pos += 4u;
    diag_test_put32(bytes, &pos, 7u);
    diag_test_put32(bytes, &pos, 10u);
    diag_test_put32(bytes, &pos, expected);
    diag_test_put32(bytes, &pos, 100u);
    diag_test_put32(bytes, &pos, 200u);
    diag_test_put32(bytes, &pos, count);
    diag_test_put32(bytes, &pos, state);
    for (i = 0u; i < count; ++i)
    {
        bytes[pos++] = (uint8_t)i;
        bytes[pos++] = (uint8_t)(i >> 8u);
        bytes[pos++] = (uint8_t)codes[i];
        bytes[pos++] = (uint8_t)(codes[i] >> 8u);
        diag_test_put32(bytes, &pos, ticks[i]);
    }
    return bridge_crc32(bytes, pos);
}
static void test_connected_development_diagnostics(void)
{
    const uint16_t codes[3] = {120u, 250u, 180u};
    const uint32_t ticks[3] = {1000u, 1010u, 1020u};
    const uint32_t complete_crc = diag_test_crc(3u, 3u, 3u, codes, ticks);
    const uint32_t cancelled_crc = diag_test_crc(4u, 3u, 0u, codes, ticks);
    char status[320], page[320];

    init();
    open_b();
    open_a_safe(30u);
    feed(202u, 2u,
         "{\"op\":\"a_diag_config\",\"interval_ms\":9,\"count\":3,"
         "\"low_code\":100,\"high_code\":200}",
         40u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(3u,
           "{\"op\":\"a_diag_config\",\"interval_ms\":10,\"count\":3,"
           "\"low_code\":100,\"high_code\":200}",
           "FI_DIAG_CFG SENSE 10 3 100 200\n",
           "OK diag=cfg channel=SENSE interval_ms=10 expected=3 low_code=100 high_code=200\n", 50u);
    a_step(4u, "{\"op\":\"a_diag_start\"}", "FI_DIAG_START\n",
           "OK diag=start id=7 state=running count=0 expected=3 interval_ms=10 "
           "low_code=100 high_code=200 crc=0\n",
           60u);
    assert(b.devices[BRIDGE_A].a_diag_running && !b.devices[BRIDGE_A].running);
    sent[0] = 0;
    feed(202u, 5u,
         "{\"op\":\"a_dac_set_unwired\",\"millivolts\":1000,"
         "\"lease_ms\":1000,\"ack_reduced_protection\":1}",
         70u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(6u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n",
           "OK diag=status configured=1 id=7 state=running count=1 expected=3 "
           "interval_ms=10 low_code=100 high_code=200 below=0 above=0 crc=0 "
           "armed=0 out=0\n",
           80u);
    snprintf(status, sizeof status,
             "OK diag=status configured=1 id=7 state=complete count=3 expected=3 "
             "interval_ms=10 low_code=100 high_code=200 below=0 above=1 crc=%u "
             "armed=0 out=0\n",
             (unsigned)complete_crc);
    a_step(7u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n", status, 90u);
    assert(b.devices[BRIDGE_A].a_diag_terminal && !b.devices[BRIDGE_A].a_diag_running);
    sent[0] = 0;
    feed(202u, 8u, "{\"op\":\"a_diag_page\",\"page\":1}", 100u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    snprintf(page, sizeof page,
             "OK diag=page id=7 state=complete page=0 first=0 n=3 total=3 "
             "crc=%u d=120:1000,250:1010,180:1020\n",
             (unsigned)complete_crc);
    a_step(9u, "{\"op\":\"a_diag_page\",\"page\":0}", "FI_DIAG_PAGE 0\n", page, 110u);
    assert(b.devices[BRIDGE_A].a_diag_next_page == 1u);
    sent[0] = 0;
    feed(202u, 10u, "{\"op\":\"a_diag_page\",\"page\":0}", 120u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(11u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n", status, 130u);
    snprintf(page, sizeof page,
             "OK diag=page id=7 state=complete page=0 first=0 n=3 total=3 "
             "crc=%u d=121:1000,250:1010,180:1020\n",
             (unsigned)complete_crc);
    sent[0] = 0;
    feed(202u, 12u, "{\"op\":\"a_diag_page\",\"page\":0}", 140u);
    assert(!strcmp(sent, "FI_DIAG_PAGE 0\n"));
    uart(BRIDGE_A, page, 141u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    init();
    open_b();
    open_a_safe(30u);
    a_step(2u,
           "{\"op\":\"a_diag_config\",\"interval_ms\":10,\"count\":3,"
           "\"low_code\":100,\"high_code\":200}",
           "FI_DIAG_CFG SENSE 10 3 100 200\n",
           "OK diag=cfg channel=SENSE interval_ms=10 expected=3 low_code=100 high_code=200\n", 50u);
    a_step(3u, "{\"op\":\"a_diag_start\"}", "FI_DIAG_START\n",
           "OK diag=start id=7 state=running count=0 expected=3 interval_ms=10 "
           "low_code=100 high_code=200 crc=0\n",
           60u);
    snprintf(status, sizeof status, "OK diag=cancel id=7 state=cancelled count=0 crc=%u\n",
             (unsigned)cancelled_crc);
    a_step(4u, "{\"op\":\"a_diag_cancel\"}", "FI_DIAG_CANCEL\n", status, 70u);
    assert(!b.devices[BRIDGE_A].a_diag_running && b.devices[BRIDGE_A].a_diag_terminal);
    sent[0] = 0;
    feed(202u, 5u, "{\"op\":\"a_diag_page\",\"page\":0}", 80u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    init();
    open_b();
    open_a_safe(30u);
    snprintf(status, sizeof status,
             "OK diag=status configured=1 id=7 state=complete count=3 expected=3 "
             "interval_ms=10 low_code=100 high_code=200 below=0 above=1 crc=%u "
             "armed=0 out=0\n",
             (unsigned)complete_crc);
    a_step(2u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n", status, 40u);
    snprintf(page, sizeof page,
             "OK diag=page id=7 state=complete page=0 first=1 n=3 total=3 "
             "crc=%u d=120:1000,250:1010,180:1020\n",
             (unsigned)complete_crc);
    sent[0] = 0;
    feed(202u, 3u, "{\"op\":\"a_diag_page\",\"page\":0}", 50u);
    assert(!strcmp(sent, "FI_DIAG_PAGE 0\n"));
    uart(BRIDGE_A, page, 51u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    {
        const uint16_t many_codes[10] = {120u, 121u, 122u, 123u, 124u,
                                         125u, 126u, 127u, 128u, 129u};
        const uint32_t many_ticks[10] = {1000u, 1010u, 1020u, 1030u, 1040u,
                                         1050u, 1060u, 1070u, 1080u, 1090u};
        const uint32_t many_crc = diag_test_crc(3u, 10u, 10u, many_codes, many_ticks);
        init();
        open_b();
        open_a_safe(30u);
        snprintf(status, sizeof status,
                 "OK diag=status configured=1 id=7 state=complete count=10 expected=10 "
                 "interval_ms=10 low_code=100 high_code=200 below=0 above=0 crc=%u "
                 "armed=0 out=0\n",
                 (unsigned)many_crc);
        a_step(2u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n", status, 40u);
        sent[0] = 0;
        feed(202u, 3u, "{\"op\":\"a_diag_page\",\"page\":1}", 50u);
        assert(!*sent && strstr(reply(), "unsupported"));
        drain();
        snprintf(page, sizeof page,
                 "OK diag=page id=7 state=complete page=0 first=0 n=8 total=10 "
                 "crc=%u d=120:1000,121:1010,122:1020,123:1030,124:1040,125:1050,"
                 "126:1060,127:1070\n",
                 (unsigned)many_crc);
        a_step(4u, "{\"op\":\"a_diag_page\",\"page\":0}", "FI_DIAG_PAGE 0\n", page, 60u);
        snprintf(page, sizeof page,
                 "OK diag=page id=7 state=complete page=1 first=8 n=2 total=10 "
                 "crc=%u d=128:1080,129:1090\n",
                 (unsigned)many_crc);
        a_step(5u, "{\"op\":\"a_diag_page\",\"page\":1}", "FI_DIAG_PAGE 1\n", page, 70u);
        assert(b.devices[BRIDGE_A].a_diag_next_page == 2u);
    }

    init();
    open_b();
    open_a_safe(30u);
    sent[0] = 0;
    feed(202u, 2u, "{\"op\":\"a_diag_status\"}", 40u);
    assert(!strcmp(sent, "FI_DIAG?\n"));
    uart(BRIDGE_A,
         "OK diag=status configured=1 id=7 state=complete count=3 expected=3 "
         "interval_ms=10 low_code=100 high_code=200 below=4294967295 above=2 crc=0 "
         "armed=0 out=0\n",
         41u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    {
        const uint16_t many_codes[10] = {120u, 121u, 122u, 123u, 124u,
                                         125u, 126u, 127u, 128u, 129u};
        const uint32_t many_ticks[10] = {1000u, 1010u, 1020u, 1030u, 1040u,
                                         1050u, 1060u, 1070u, 1080u, 1090u};
        const uint32_t many_crc = diag_test_crc(3u, 10u, 10u, many_codes, many_ticks);
        init();
        open_b();
        open_a_safe(30u);
        snprintf(status, sizeof status,
                 "OK diag=status configured=1 id=7 state=complete count=10 expected=10 "
                 "interval_ms=10 low_code=100 high_code=200 below=0 above=0 crc=%u "
                 "armed=0 out=0\n",
                 (unsigned)many_crc);
        a_step(2u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n", status, 40u);
        snprintf(page, sizeof page,
                 "OK diag=page id=7 state=complete page=0 first=0 n=8 total=10 "
                 "crc=%u d=120:1000,121:1010,122:1020,123:1030,124:1040,125:1050,"
                 "126:1060,127:1070\n",
                 (unsigned)many_crc);
        a_step(3u, "{\"op\":\"a_diag_page\",\"page\":0}", "FI_DIAG_PAGE 0\n", page, 50u);
        snprintf(page, sizeof page,
                 "OK diag=page id=7 state=complete page=1 first=8 n=2 total=10 "
                 "crc=%u d=128:1090,129:1100\n",
                 (unsigned)many_crc);
        sent[0] = 0;
        feed(202u, 4u, "{\"op\":\"a_diag_page\",\"page\":1}", 60u);
        assert(!strcmp(sent, "FI_DIAG_PAGE 1\n"));
        uart(BRIDGE_A, page, 61u);
        assert(strstr(reply(), "a_command_or_readback_failed"));
        assert(!b.devices[BRIDGE_A].verified);
        drain();
    }

    init();
    open_b();
    open_a_safe(30u);
    snprintf(status, sizeof status,
             "OK diag=status configured=1 id=7 state=complete count=3 expected=3 "
             "interval_ms=10 low_code=100 high_code=200 below=1 above=0 crc=%u "
             "armed=0 out=0\n",
             (unsigned)complete_crc);
    a_step(2u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n", status, 40u);
    snprintf(page, sizeof page,
             "OK diag=page id=7 state=complete page=0 first=0 n=3 total=3 "
             "crc=%u d=120:1000,250:1010,180:1020\n",
             (unsigned)complete_crc);
    sent[0] = 0;
    feed(202u, 3u, "{\"op\":\"a_diag_page\",\"page\":0}", 50u);
    assert(!strcmp(sent, "FI_DIAG_PAGE 0\n"));
    uart(BRIDGE_A, page, 51u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    drain();

    init();
    open_b();
    open_a_safe(30u);
    a_step(2u, "{\"op\":\"a_diag_status\"}", "FI_DIAG?\n",
           "OK diag=status configured=0 id=0 state=empty count=0 expected=0 "
           "interval_ms=0 low_code=0 high_code=0 below=0 above=0 crc=0 armed=0 out=0\n",
           40u);
}
#endif
#if defined(PICO_V63_CONNECTED_A)
static void test_connected_a_dac(void)
{
    prepare_connected_program(true);
    sent[0] = 0;
    feed(202, 13, "{\"op\":\"a_dac_set_unwired\",\"millivolts\":1000,\"lease_ms\":1000}", 200);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(14,
           "{\"op\":\"a_dac_set_unwired\",\"millivolts\":1000,"
           "\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "FI_DAC_SET_UNWIRED 1000 1000 1\n",
           "OK mode=direct on=1 unwired=1 mv=1000 adc_mv=1003 dac_code=1242 "
           "lease_left_ms=999 samples=0 overrun=0 error=0\n",
           210);
    assert(!b.devices[BRIDGE_A].a_status_safe);
    a_step(15, "{\"op\":\"a_dac_status\"}", "FI_DAC?\n",
           "OK mode=direct on=1 unwired=1 mv=1000 adc_mv=1004 dac_code=1242 "
           "lease_left_ms=900 samples=0 overrun=0 error=0\n",
           220);
    a_step(16, "{\"op\":\"a_dac_off\"}", "FI_DAC_OFF\n",
           "OK mode=off on=0 unwired=0 mv=1000 adc_mv=0 dac_code=0 "
           "lease_left_ms=0 samples=0 overrun=0 error=0\n",
           230);

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_dac_sense_unwired\",\"source_max_mv\":3000,"
           "\"baseline_mv\":1000,\"gain_q16\":65536,"
           "\"offset_mv\":250,\"direction\":\"up\",\"delay_samples\":0,"
           "\"sample_ms\":1,\"lease_ms\":1000,\"ack_reduced_protection\":1}",
           "FI_DAC_SENSE_RAW_UNWIRED 0 3000 1000 65536 250 0 1 1000 1\n",
           "OK mode=sense_raw on=1 unwired=1 mv=1000 adc_mv=996 dac_code=1240 "
           "lease_left_ms=999 samples=0 overrun=0 error=0\n",
           210);
    a_step(14, "{\"op\":\"a_dac_status\"}", "FI_DAC?\n",
           "OK mode=sense_raw on=1 unwired=1 mv=1250 adc_mv=1248 dac_code=1551 "
           "lease_left_ms=900 samples=90 overrun=0 error=0\n",
           220);
    a_step(15, "{\"op\":\"a_dac_off\"}", "FI_DAC_OFF\n",
           "OK mode=off on=0 unwired=0 mv=1250 adc_mv=0 dac_code=0 "
           "lease_left_ms=0 samples=90 overrun=0 error=0\n",
           230);
#if defined(PICO_V64_CONNECTED_A)
    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_dac_pulse_unwired\",\"baseline_mv\":1500,"
           "\"delta_mv\":300,\"direction\":\"up\",\"delay_ms\":200,"
           "\"width_ms\":300,\"interval_ms\":100,\"count\":2,"
           "\"lease_ms\":1200,\"ack_reduced_protection\":1}",
           "FI_DAC_PULSE_UNWIRED 1500 300 200 300 100 2 1200 1\n",
           "OK mode=pulse on=1 unwired=1 mv=1500 adc_mv=1498 dac_code=1862 "
           "lease_left_ms=1199 events=0 error=0\n",
           210);
    a_step(14, "{\"op\":\"a_dac_status\"}", "FI_DAC?\n",
           "OK mode=pulse on=1 unwired=1 mv=1800 adc_mv=1798 dac_code=2235 "
           "lease_left_ms=900 events=1 error=0\n",
           220);
    a_step(15, "{\"op\":\"a_dac_off\"}", "FI_DAC_OFF\n",
           "OK mode=off on=0 unwired=0 mv=1800 adc_mv=0 dac_code=0 "
           "lease_left_ms=0 events=1 error=0\n",
           230);
#endif
}
#endif
#if defined(PICO_V65_CONNECTED_A)
static void test_connected_a_campaign(void)
{
    const char *empty = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                        "log_used=0 log_free=128 dac_on=0 events=0\n";
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                             "log_used=0 log_free=128 dac_on=0 events=0\n";

    prepare_connected_program(true);
    a_step(13, "{\"op\":\"a_campaign_clear\"}", "FI_LOG_CLEAR\n", empty, 200);
    a_step(14,
           "{\"op\":\"a_campaign_plan\",\"baseline_mv\":1500,"
           "\"delta_mv\":300,\"direction\":\"up\",\"delay_ms\":100,"
           "\"width_ms\":100,\"interval_ms\":100,\"count\":1,\"lease_ms\":400}",
           "FI_CAMP_PLAN 1500 300 100 100 100 1 400\n", configured, 210);
    a_step(15,
           "{\"op\":\"a_campaign_axis\",\"field\":\"delta_mv\","
           "\"first\":300,\"first_direction\":\"up\",\"step\":100,"
           "\"step_direction\":\"up\",\"choices\":2}",
           "FI_CAMP_AXIS delta_mv 300 100 2\n", configured, 220);
    a_step(16,
           "{\"op\":\"a_campaign_predicate\",\"minimum_mv\":2000,"
           "\"maximum_mv\":2100,\"cooldown_ms\":50,\"timeout_ms\":100}",
           "FI_CAMP_PRED 2000 2100 50 100\n", configured, 230);
    a_step(17, "{\"op\":\"a_campaign_commit\"}", "FI_CAMP_COMMIT\n",
           "OK state=0 error=0 ready=1 attempt=0 total=2 log_used=0 log_free=128 "
           "dac_on=0 events=0\n",
           240);
    sent[0] = 0;
    feed(202, 18, "{\"op\":\"a_campaign_run_unwired\"}", 250);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(19, "{\"op\":\"a_campaign_run_unwired\",\"ack_reduced_protection\":1}",
           "FI_CAMP_RUN_UNWIRED 1\n",
           "OK state=1 error=0 ready=1 attempt=0 total=2 log_used=1 log_free=127 "
           "dac_on=0 events=0\n",
           260);
    a_step(20, "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n",
           "OK state=2 error=0 ready=1 attempt=0 total=2 log_used=2 log_free=126 "
           "dac_on=1 events=1\n",
           270);
    a_step(21, "{\"op\":\"a_campaign_log\",\"index\":0}", "FI_LOG? 0\n",
           "OK event=1 flags=0 seq=0 attempt=0 uptime_ms=123 data0=2 data1=3\n", 280);
    a_step(22, "{\"op\":\"a_campaign_cancel\"}", "FI_CAMP_CANCEL\n",
           "OK state=5 error=0 ready=1 attempt=0 total=2 log_used=4 log_free=124 "
           "dac_on=0 events=1\n",
           290);
}
#endif
#if defined(PICO_V66_CONNECTED_A)
static void test_connected_a_flash_archive(void)
{
    prepare_connected_program(true);
    a_step(13, "{\"op\":\"a_flash_status\"}", "FI_FLASH?\n",
           "OK status=0 used=24 free=2024 next_seq=24\n", 200);
    a_step(14, "{\"op\":\"a_flash_log\",\"index\":0}", "FI_FLASH_LOG? 0\n",
           "OK event=6 flags=0 seq=0 attempt=0 uptime_ms=123 data0=1 data1=66\n", 210);
    a_step(15, "{\"op\":\"a_flash_diag\"}", "FI_FLASH_DIAG?\n",
           "OK calls=1 address=134676480 reason=0 sr=1 cr=2147483648 "
           "low=1179208775 high=17170432\n",
           215);
    sent[0] = 0;
    feed(202, 16, "{\"op\":\"a_flash_log\",\"index\":2048}", 220);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
#endif
#if defined(PICO_V67_CONNECTED_A)
static void test_connected_a_pwm_campaign(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                             "log_used=0 log_free=128 dac_on=0 mode=1 events=0\n";

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":2000,"
           "\"delta_code\":200,\"direction\":\"up\",\"delay_ms\":20,"
           "\"width_ms\":30,\"interval_ms\":10,\"count\":2,\"lease_ms\":200}",
           "FI_CAMP_PWM_PLAN 2000 200 20 30 10 2 200\n", configured, 200);
    a_step(14,
           "{\"op\":\"a_campaign_axis\",\"field\":\"baseline_code\","
           "\"first\":2000,\"first_direction\":\"up\",\"step\":50,"
           "\"step_direction\":\"up\",\"choices\":2}",
           "FI_CAMP_AXIS baseline_code 2000 50 2\n", configured, 210);
    sent[0] = 0;
    feed(202, 15,
         "{\"op\":\"a_campaign_pwm_plan\",\"baseline_code\":4095,"
         "\"delta_code\":200,\"direction\":\"up\",\"delay_ms\":20,"
         "\"width_ms\":30,\"interval_ms\":10,\"count\":2,\"lease_ms\":200}",
         220);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}

#if defined(PICO_V68_CONNECTED_A)
static void test_connected_a_shape_point(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                             "log_used=0 log_free=128 dac_on=0 mode=1 points=2 events=0\n";

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_campaign_point\",\"at_ms\":20,\"delta\":200,"
           "\"direction\":\"down\"}",
           "FI_CAMP_POINT 20 -200\n", configured, 200);
    sent[0] = 0;
    feed(202, 14,
         "{\"op\":\"a_campaign_point\",\"at_ms\":0,\"delta\":200,"
         "\"direction\":\"down\"}",
         210);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
#endif

#if defined(PICO_V69_CONNECTED_A)
static void test_connected_a_point_axis(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                             "log_used=0 log_free=128 dac_on=0 mode=1 points=3 axes=1 events=0\n";

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_campaign_axis_point\",\"index\":2,"
           "\"field\":\"delta_code\",\"first\":600,"
           "\"first_direction\":\"up\",\"step\":200,"
           "\"step_direction\":\"up\",\"choices\":2}",
           "FI_CAMP_AXIS_POINT 2 delta_code 600 200 2\n", configured, 200);
    a_step(14,
           "{\"op\":\"a_campaign_axis_point\",\"index\":1,"
           "\"field\":\"at_ms\",\"first\":100,"
           "\"first_direction\":\"up\",\"step\":10,"
           "\"step_direction\":\"down\",\"choices\":2}",
           "FI_CAMP_AXIS_POINT 1 at_ms 100 -10 2\n", configured, 210);
    sent[0] = 0;
    feed(202, 15,
         "{\"op\":\"a_campaign_axis_point\",\"index\":0,"
         "\"field\":\"at_ms\",\"first\":100,"
         "\"first_direction\":\"up\",\"step\":10,"
         "\"step_direction\":\"up\",\"choices\":2}",
         220);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
#endif

#if defined(PICO_V71_CONNECTED_A)
static void test_connected_a_sense_trigger(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                             "log_used=0 log_free=128 dac_on=0 mode=1 trig=2 trig_wait=0 "
                             "events=0\n";

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_campaign_trigger_sense\",\"minimum_mv\":1900,"
           "\"maximum_mv\":2100,\"timeout_ms\":800}",
           "FI_CAMP_TRIG_SENSE 1900 2100 800\n", configured, 200);
    sent[0] = 0;
    feed(202, 14,
         "{\"op\":\"a_campaign_trigger_sense\",\"minimum_mv\":2100,"
         "\"maximum_mv\":1900,\"timeout_ms\":800}",
         210);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
#endif

#if defined(PICO_V73_CONNECTED_A)
static void test_connected_a_pwm_high_trigger(void)
{
    const char *configured = "OK state=0 error=0 ready=0 attempt=0 total=0 "
                             "log_used=0 log_free=128 dac_on=0 mode=1 trig=1 trig_wait=0 "
                             "events=0\n";

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"a_campaign_trigger_pwm_high\",\"minimum_ticks\":140,"
           "\"maximum_ticks\":180,\"timeout_ms\":900}",
           "FI_CAMP_TRIG_PWM_HIGH 140 180 900\n", configured, 200);
    sent[0] = 0;
    feed(202, 14,
         "{\"op\":\"a_campaign_trigger_pwm_high\",\"minimum_ticks\":180,"
         "\"maximum_ticks\":140,\"timeout_ms\":900}",
         210);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
}
#endif

static void test_connected_b_duty_log(void)
{
    init();
    open_b();
    b_step(1,
           "{\"op\":\"v2_log_duty\",\"selector\":900,\"every_ms\":1,"
           "\"samples\":4}",
           "LOG DUTY LINE 900 1 4\n", "OK log=DUTY n=4 every=1 vdda=3300\n", 100);
    b_step(2, "{\"op\":\"v2_log_status\"}", "LOG?\n",
           "OK on=0 kind=DUTY every=1 n=4 got=4 m=16 vdda=3300 ovr=0 "
           "mod_ms=-1 first_ms=1000\n",
           110);
    b_step(3, "{\"op\":\"v2_log_dump\",\"offset\":0,\"count\":4}", "LDUMP 0 4\n",
           "OK d=7D008A007D007000\n", 120);
    sent[0] = 0;
    feed(101, 4, "{\"op\":\"v2_log_dump\",\"offset\":0,\"count\":5}", 130);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(5, "{\"op\":\"v2_log_stop\"}", "LOG STOP\n", "OK got=4\n", 140);
}
#endif
static void test_connected_unwired_guards(void)
{
    prepare_connected_program(true);
    sent[0] = 0;
    feed(202, 13,
         "{\"op\":\"run_program_unwired\",\"lease_ms\":1000,\"program_crc\":4209850272,"
         "\"ack_reduced_protection\":1}",
         UINT64_C(600000));
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    prepare_connected_program(true);
    a_step(13,
           "{\"op\":\"run_program_unwired\",\"lease_ms\":1000,\"program_crc\":4209850272,"
           "\"ack_reduced_protection\":1}",
           "RUN_PROGRAM_UNWIRED 1000 1\n",
           "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 segments=1 "
           "duration_ms=400 crc=4209850272 running=0 complete=1 cancelled=0 armed=0 out=0 "
           "unwired=0\n",
           200);
    assert(!b.devices[BRIDGE_A].running && !b.devices[BRIDGE_A].a_output_unwired);

    init();
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", 10);
    uart(BRIDGE_A, TEST_A_IDENTITY, 11);
    drain();
    sent[0] = 0;
    feed(202, 1, "{\"op\":\"query\",\"query\":\"status\"}", 20);
    uart(BRIDGE_A, "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=0 unwired=0\n", 21);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_A].verified);
    assert(strstr(sent, "STOP\n"));
}
#endif
static void test_integrity_boundaries(void)
{
    init();
    open_b();
    char line[128];
    const char *record = "R capture=1 seq=0";
    snprintf(line, sizeof line, "%s crc=%08x\n", record,
             (unsigned)bridge_crc32(record, strlen(record)));
    uart(1, line, 30);
    assert(strstr(reply(), "\"uart_crc_valid\":true"));
    assert(!b.uart_crc_errors);
    drain();
    line[2] = (char)((unsigned)(unsigned char)line[2] ^ 1u);
    uart(1, line, 40);
    assert(strstr(reply(), "\"uart_crc_valid\":false"));
    assert(b.uart_crc_errors == 1);
    drain();
    init();
    feed(1, 0, "{\"op\":\"open\",\"device\":\"B\"}", 10);
    uart(1, "OK fw=monitor_v61 ver=610\n", 20);
    assert(!b.devices[1].verified);
    drain();
    init();
    uint8_t f[128];
    size_t n = bridge_encode(f, sizeof f, 1, 0, 0, "{\"op\":\"hello\"}");
    f[25] = 0;
    uint32_t crc = bridge_crc32(f, n - 4);
    for (unsigned j = 0; j < 4; ++j)
    {
        f[n - 4 + j] = (uint8_t)(crc >> (8 * j));
    }
    bridge_usb_feed(&b, f, n, 30);
    assert(strstr(reply(), "invalid_json"));
    drain();
    init();
    const uint8_t partial[] = {'D', '6', '1', '!', 1};
    bridge_usb_feed(&b, partial, sizeof partial, 10);
    assert(b.incoming_size == 5);
    bridge_connect(&b, true, 100);
    bridge_tick(&b, BRIDGE_FRAME_TIMEOUT_US + 10);
    assert(!b.incoming_size && b.framing_errors == 1);
    init();
    uint32_t seed = 17;
    for (unsigned i = 0; i < 5000; ++i)
    {
        uint8_t bytes[33];
        for (unsigned j = 0; j < sizeof bytes; ++j)
        {
            seed = seed * 1664525u + 1013904223u;
            bytes[j] = (uint8_t)(seed >> 24u);
        }
        bridge_usb_feed(&b, bytes, sizeof bytes, i);
        bridge_tick(&b, i);
        drain();
    }
    assert(b.framing_errors > 0);
}
static void test_full_queue_request_is_not_dispatched(void)
{
    init();
    open_b();
    for (unsigned i = 0; i < 30u; ++i)
    {
        uart(1, "R capture=1 seq=0\n", 100u + i);
    }
    assert(b.q_count == 30u);
    feed(0, 0, "{\"op\":\"diagnostics\"}", 200);
    feed(0, 1, "{\"op\":\"hello\"}", 201);
    assert(b.q_count == BRIDGE_QUEUE_SIZE);
    uint64_t dropped = b.dropped_packets;
    feed(101, 1, "{\"op\":\"configure\",\"mask\":7,\"interval_ms\":20,\"oversample\":4}", 202);
    assert(b.devices[1].next_request == 1u);
    assert(!*sent);
    feed(0, 2, "{\"op\":\"hello\"}", 203);
    assert(b.control_next == 2u);
    assert(b.dropped_packets == dropped + 2u);
    drain();
    feed(0, 2, "{\"op\":\"hello\"}", 204);
    assert(b.control_next == 3u);
    assert(strstr(reply(), "pico_v61"));
    drain();
    feed(101, 1, "{\"op\":\"configure\",\"mask\":7,\"interval_ms\":20,\"oversample\":4}", 205);
    assert(b.devices[1].next_request == 2u);
    assert(!strcmp(sent, "ACQ CONFIG 7 20 4\n"));
    uart(1, "OK command=CONFIG mask=7 interval_ms=20 samples=4\n", 206);
    assert(strstr(reply(), "uart_hex"));
}
#if defined(PICO_V61_CONNECTED_DUAL_B)
static void open_a_safe(uint64_t now)
{
    sent[0] = 0;
    feed(202, 0, "{\"op\":\"open\",\"device\":\"A\"}", now);
    assert(!strcmp(sent, "ID?\n"));
    uart(BRIDGE_A, TEST_A_IDENTITY, now + 1u);
    drain();
    sent[0] = 0;
    feed(202, 1, "{\"op\":\"query\",\"query\":\"status\"}", now + 2u);
    assert(!strcmp(sent, "ST?\n"));
    uart(BRIDGE_A, "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0 lease_ms=0\n",
         now + 3u);
    assert(b.devices[BRIDGE_A].a_status_safe);
    drain();
    sent[0] = 0;
}
static void b_step(uint32_t sequence, const char *json, const char *command, const char *line,
                   uint64_t now)
{
    sent[0] = 0;
    feed(101, sequence, json, now);
    if (strcmp(sent, command) != 0)
    {
        fprintf(stderr, "b_step sequence=%u expected=%s sent=%s reply=%s\n", sequence,
                command, sent, reply());
    }
    assert(!strcmp(sent, command));
    uart(BRIDGE_B, line, now + 1u);
    if (!strstr(reply(), "uart_hex"))
    {
        fprintf(stderr, "b_step sequence=%u reply=%s\n", sequence, reply());
    }
    assert(strstr(reply(), "uart_hex"));
    drain();
}
static void test_dual_dac_s_program(void)
{
    const char *ready =
        "OK profile=connected_b_dac_s output_unit=dac_code_12bit ready=1 segments=1 "
        "crc=4209850272 duration_ms=400 running=0 complete=0 cancelled=0 segment=0 "
        "elapsed_ms=0 sample_index=0 updates=0 dac_code=0 source_lease_active=0 "
        "source_lease_left_ms=0 dac_s_mv=-1 out=0\n";
    init();
    open_b();
    open_a_safe(21u);
    b_step(1, "{\"op\":\"dac_s_table_begin\",\"bank\":0,\"length\":2}",
           "DAC_S_WAVE_TABLE_BEGIN 0 2\n", "OK dac_s_table=begin bank=0 points=2\n", 30);
    b_step(2, "{\"op\":\"dac_s_table_set\",\"bank\":0,\"index\":0,\"value\":2048}",
           "DAC_S_WAVE_TABLE_SET 0 0 2048\n", "OK dac_s_table=set bank=0 index=0 code=2048\n", 40);
    b_step(3, "{\"op\":\"dac_s_table_set\",\"bank\":0,\"index\":1,\"value\":4095}",
           "DAC_S_WAVE_TABLE_SET 0 1 4095\n", "OK dac_s_table=set bank=0 index=1 code=4095\n", 50);
    sent[0] = 0;
    feed(101, 4, "{\"op\":\"dac_s_table_commit\",\"bank\":0,\"crc\":1}", 60);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(5, "{\"op\":\"dac_s_table_commit\",\"bank\":0,\"crc\":714041679}",
           "DAC_S_WAVE_TABLE_COMMIT 0 714041679\n",
           "OK dac_s_table=committed bank=0 crc=714041679\n", 70);
    b_step(6, "{\"op\":\"dac_s_program_begin\",\"segments\":1}", "DAC_S_PROGRAM_BEGIN 1\n",
           "OK dac_s_program=begin count=1\n", 80);
    b_step(7,
           "{\"op\":\"dac_s_program_segment\",\"index\":0,\"bank\":0,"
           "\"period_ms\":200,\"low_code\":128,\"high_code\":3967,\"phase\":0,"
           "\"interpolation\":1,\"repetitions\":2,\"duration_ms\":400}",
           "DAC_S_PROGRAM_SEG 0 0 200 128 3967 0 1 2 400\n", "OK dac_s_program=segment index=0\n",
           90);
    b_step(8, "{\"op\":\"dac_s_program_commit\"}", "DAC_S_PROGRAM_COMMIT\n", ready, 100);
    assert(b.devices[BRIDGE_B].b_dac_program_ready);
    assert(!b.devices[BRIDGE_B].b_dac_program_readback);
    sent[0] = 0;
    feed(101, 9,
         "{\"op\":\"dac_s_run_program\",\"lease_ms\":1000,"
         "\"program_crc\":4209850272}",
         110);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(10, "{\"op\":\"dac_s_program_status\"}", "DAC_S_PROGRAM?\n", ready, 120);
    assert(b.devices[BRIDGE_B].b_dac_program_readback);
    b_step(11, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 130);
    assert(b.devices[BRIDGE_B].b_source_safe);
    b_step(12,
           "{\"op\":\"dac_s_run_program\",\"lease_ms\":1000,"
           "\"program_crc\":4209850272}",
           "DAC_S_RUN_PROGRAM 1000\n",
           "OK profile=connected_b_dac_s output_unit=dac_code_12bit ready=1 segments=1 "
           "crc=4209850272 duration_ms=400 running=1 complete=0 cancelled=0 segment=0 "
           "elapsed_ms=0 sample_index=0 updates=1 dac_code=2048 source_lease_active=1 "
           "source_lease_left_ms=999 source_lease_ms=1000 dac_s_mv=1650 out=1\n",
           140);
    assert(b.devices[BRIDGE_B].b_dac_program_running);
    sent[0] = 0;
    feed(101, 13, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 150);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(14, "{\"op\":\"dac_s_stop\"}", "DAC_S_STOP\n",
           "OK dac_s_program=stopped running=0 out=0 dac_s_mv=-1 source_lease_active=0\n", 160);
    assert(!b.devices[BRIDGE_B].b_dac_program_running);
}
static void test_dual_dac_s_early_completion(void)
{
    init();
    open_b();
    open_a_safe(21u);
    b.devices[BRIDGE_B].a_segment_count = 1u;
    b.devices[BRIDGE_B].a_program_crc = 1234u;
    b.devices[BRIDGE_B].a_program_duration_ms = 1u;
    b.devices[BRIDGE_B].b_dac_program_ready = true;
    b.devices[BRIDGE_B].b_dac_program_readback = true;
    b_step(1, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 30);
    b_step(2, "{\"op\":\"dac_s_run_program\",\"lease_ms\":100,\"program_crc\":1234}",
           "DAC_S_RUN_PROGRAM 100\n",
           "OK profile=connected_b_dac_s output_unit=dac_code_12bit ready=1 segments=1 "
           "crc=1234 duration_ms=1 running=0 complete=1 cancelled=0 segment=0 "
           "elapsed_ms=1 sample_index=1 updates=1 dac_code=0 source_lease_active=0 "
           "source_lease_left_ms=0 source_lease_ms=100 dac_s_mv=-1 out=0\n",
           40);
    assert(!b.devices[BRIDGE_B].b_dac_program_running);
    assert(!b.devices[BRIDGE_B].b_source_lease_active);

    init();
    open_b();
    open_a_safe(21u);
    b.devices[BRIDGE_B].a_segment_count = 1u;
    b.devices[BRIDGE_B].a_program_crc = 1234u;
    b.devices[BRIDGE_B].a_program_duration_ms = 1u;
    b.devices[BRIDGE_B].b_dac_program_ready = true;
    b.devices[BRIDGE_B].b_dac_program_readback = true;
    b_step(1, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 30);
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"dac_s_run_program\",\"lease_ms\":100,\"program_crc\":1234}", 40);
    assert(!strcmp(sent, "DAC_S_RUN_PROGRAM 100\n"));
    sent[0] = 0;
    uart(BRIDGE_B,
         "OK profile=connected_b_dac_s output_unit=dac_code_12bit ready=1 segments=1 "
         "crc=1234 duration_ms=1 running=0 complete=1 cancelled=1 segment=0 "
         "elapsed_ms=1 sample_index=1 updates=1 dac_code=0 source_lease_active=0 "
         "source_lease_left_ms=0 source_lease_ms=100 dac_s_mv=-1 out=0\n",
         41);
    assert(strstr(reply(), "b_dac_command_or_readback_failed"));
    assert(!b.devices[BRIDGE_B].verified);
    assert(!b.devices[BRIDGE_B].b_dac_program_running);
    assert(!strcmp(sent, "DAC_S_STOP\n"));

    init();
    open_b();
    open_a_safe(21u);
    b.devices[BRIDGE_B].a_segment_count = 1u;
    b.devices[BRIDGE_B].a_program_crc = 1234u;
    b.devices[BRIDGE_B].a_program_duration_ms = 1u;
    b.devices[BRIDGE_B].b_dac_program_ready = true;
    b.devices[BRIDGE_B].b_dac_program_readback = true;
    b_step(1, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 30);
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"dac_s_run_program\",\"lease_ms\":100,\"program_crc\":1234}", 40);
    assert(!strcmp(sent, "DAC_S_RUN_PROGRAM 100\n"));
    sent[0] = 0;
    feed(101, 3, "{\"op\":\"dac_s_stop\"}", 41);
    assert(!strcmp(sent, "DAC_S_STOP\n"));
    assert(strstr(reply(), "stop_sent_unconfirmed"));
    assert(!b.devices[BRIDGE_B].verified);
    assert(!b.devices[BRIDGE_B].pending);
}
static void test_dual_b_identity_and_sources(void)
{
    init();
    feed(0, 0, "{\"op\":\"hello\"}", 1);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    assert(strstr(reply(), "\"b_profile\":\"weact_stm32g474ceu6_target_sim_dev\""));
#else
    assert(strstr(reply(), "\"b_profile\":\"connected_b_v61\""));
#endif
    assert(strstr(reply(), "\"b_expected\":\"tester\""));
    drain();
    feed(101, 0, "{\"op\":\"open\",\"device\":\"B\"}", 10);
    uart(BRIDGE_B, TEST_B_WRONG_IDENTITY, 11);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    assert(b.devices[BRIDGE_B].verified);
    assert(b.devices[BRIDGE_B].b_loader_mode == 1u);
    drain();
    sent[0] = 0;
    feed(101, 1, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", 12);
    assert(!*sent && strstr(reply(), "loader_restricted_identity"));
#else
    assert(strstr(reply(), "firmware_identity_mismatch"));
#endif
    drain();

    init();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", 30);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 2, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 40);
    assert(!strcmp(sent, "SOURCE_LEASE 1000\n"));
    uart(BRIDGE_B, "OK source_lease_ms=1000 source_lease_active=1\n", 41);
    assert(b.devices[BRIDGE_B].b_source_lease_active);
    drain();
    sent[0] = 0;
    feed(101, 3, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", 50);
    assert(!strcmp(sent, "GPU OUT 1\n"));
    uart(BRIDGE_B, "OK out=1\n", 51);
    drain();
    sent[0] = 0;
    feed(101, 4, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 60);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 5,
         "{\"op\":\"gpu_mod\",\"shape\":\"step\",\"low_counts\":100,"
         "\"high_counts\":200,\"period_ms\":100,\"cycles\":2}",
         70);
    assert(!strcmp(sent, "GPU MOD STEP 100 200 100 2\n"));
    uart(BRIDGE_B, "OK mod=STEP\n", 71);
    drain();
    sent[0] = 0;
    feed(101, 6, "{\"op\":\"dac_s\",\"millivolts\":1200}", 80);
    assert(!strcmp(sent, "DAC S 1200\n"));
    uart(BRIDGE_B, "OK dac=S mv=1200\n", 81);
    drain();
    sent[0] = 0;
    feed(101, 7, "{\"op\":\"source_lease\",\"lease_ms\":0}", 90);
    assert(!strcmp(sent, "SOURCE_LEASE 0\n"));
    uart(BRIDGE_B, "OK source_lease_ms=0 source_lease_active=0\n", 91);
    assert(!b.devices[BRIDGE_B].b_source_lease_active);
    drain();
    sent[0] = 0;
    feed(101, 8, "{\"op\":\"dac_g\",\"millivolts\":1500}", 100);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 9, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 110);
    assert(!strcmp(sent, "ACQ START stream 0 1000\n"));
    uart(BRIDGE_B, "OK command=START capture=1 mode=stream goal=0 duration_ms=1000\n", 111);
    drain();
    sent[0] = 0;
    feed(101, 10, "{\"op\":\"gpu_out\",\"mode\":\"z\"}", 120);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();

    init();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 30);
    uart(BRIDGE_B, "OK source_lease_ms=1000 source_lease_active=1\n", 31);
    drain();
    sent[0] = 0;
    bridge_connect(&b, false, 40);
    assert(!strcmp(sent, "SOURCE_LEASE 0\n"));

    init();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 30);
    uart(BRIDGE_B, "OK source_lease_ms=1000 source_lease_active=1\n", 31);
    drain();
    bridge_tick(&b, UINT64_C(1000032));
    assert(!b.devices[BRIDGE_B].b_source_lease_active);
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", UINT64_C(1000033));
    assert(!*sent && strstr(reply(), "unsupported"));
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static void test_development_target_sim_gateway(void)
{
    init();
    open_b();
    open_a_safe(21u);
    b_step(1u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 30u);
    sent[0] = 0;
    feed(101u, 2u,
         "{\"op\":\"target_sim_config\",\"period_min_ticks\":252,"
         "\"period_max_ticks\":252,\"high_min_ticks\":96,\"high_max_ticks\":252,"
         "\"match_periods\":2,\"release_periods\":2,\"success_attempt\":3,"
         "\"baseline_mv\":1200,\"response_mv\":1700}",
         40u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(3u,
           "{\"op\":\"target_sim_config\",\"period_min_ticks\":252,"
           "\"period_max_ticks\":252,\"high_min_ticks\":96,\"high_max_ticks\":160,"
           "\"match_periods\":2,\"release_periods\":2,\"success_attempt\":3,"
           "\"baseline_mv\":1200,\"response_mv\":1700}",
           "TARGET_SIM_CONFIG 252 252 96 160 2 2 3 1200 1700\n",
           "OK mode=line_to_sense_target_emulator configured=1 active=0 result=0 "
           "attempts=0 periods=0 matched=0 loss=0 dac_s_mv=-1 lease_left_ms=0\n",
           50u);
    assert(b.devices[BRIDGE_B].b_target_sim_configured);
    b_step(4u, "{\"op\":\"target_sim_run\",\"lease_ms\":1000}", "TARGET_SIM_RUN 1000\n",
           "OK mode=line_to_sense_target_emulator configured=1 active=1 result=1 "
           "attempts=0 periods=0 matched=0 loss=0 dac_s_mv=1200 lease_left_ms=999\n",
           60u);
    assert(b.devices[BRIDGE_B].b_target_sim_active);
    sent[0] = 0;
    feed(101u, 5u, "{\"op\":\"dac_s\",\"millivolts\":1000}", 70u);
    assert(!*sent && strstr(reply(), "target_sim_active"));
    drain();
    b_step(6u, "{\"op\":\"target_sim_status\"}", "TARGET_SIM?\n",
           "OK mode=line_to_sense_target_emulator configured=1 active=1 result=2 "
           "attempts=3 periods=55 matched=1 loss=0 dac_s_mv=1700 lease_left_ms=900\n",
           80u);
    sent[0] = 0;
    feed(101u, 7u, "{\"op\":\"target_sim_attempt\",\"index\":64}", 81u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(8u, "{\"op\":\"target_sim_attempt\",\"index\":2}", "TARGET_SIM_ATTEMPT? 2\n",
           "OK mode=line_to_sense_target_emulator index=2 count=16 per_min=251 "
           "per_max=252 per_sum=4028 hi_min=150 hi_max=152 hi_sum=2416\n",
           82u);
    b_step(9u, "{\"op\":\"target_sim_stop\"}", "TARGET_SIM_STOP\n",
           "OK mode=line_to_sense_target_emulator configured=1 active=0 result=5 "
           "attempts=3 periods=55 matched=1 loss=0 dac_s_mv=-1 lease_left_ms=0\n",
           90u);
    assert(!b.devices[BRIDGE_B].b_target_sim_active);
    assert(!b.devices[BRIDGE_B].b_source_lease_active);
    sent[0] = 0;
    feed(101u, 10u, "{\"op\":\"target_sim_attempt\",\"index\":0}", 100u);
    assert(!strcmp(sent, "TARGET_SIM_ATTEMPT? 0\n"));
    uart(BRIDGE_B,
         "OK mode=line_to_sense_target_emulator index=1 count=16 per_min=251 "
         "per_max=252 per_sum=4028 hi_min=150 hi_max=152 hi_sum=2416\n",
         101u);
    assert(strstr(reply(), "b_target_sim_readback_failed"));
}
static void test_development_v2_watch_line(void)
{
    static const char *report =
        "OK n=5000 per_min=1476470 per_mean=1481454 per_max=1488235 per_sd=100 "
        "hi_min=482352 hi_mean=704000 hi_max=917647 hi_sd=100 "
        "lo_min=570000 lo_max=1000000 per_max_ns=1488 hi_max_ns=917 lo_max_ns=1000 "
        "miss=0 extra=0 ovf=0 gaps=0 tpos=1000 snap=2048 fill=512\n";
    static const char *start =
        "{\"op\":\"v2_watch_line_start\",\"selector\":600,\"trigger_ns\":100,"
        "\"timeout_ms\":1000}";

    init();
    open_b();
    sent[0] = 0;
    feed(101u, 1u, start, 21u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    open_a_safe(25u);
    b_step(2u, "{\"op\":\"source_lease\",\"lease_ms\":3000}", "SOURCE_LEASE 3000\n",
           "OK source_lease_ms=3000 source_lease_active=1\n", 35u);
    b_step(3u, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", "GPU OUT 1\n", "OK out=1\n", 45u);
    b_step(4u, "{\"op\":\"dac_s\",\"millivolts\":1200}", "DAC S 1200\n", "OK dac=S mv=1200\n", 50u);
    b_step(5u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=1 drive=1 passive=0 source_lease_active=1 acq_busy=0 "
           "dacs=1200 dacg=-1\n",
           53u);
    sent[0] = 0;
    feed(101u, 6u,
         "{\"op\":\"v2_watch_line_start\",\"selector\":50,\"trigger_ns\":100,"
         "\"timeout_ms\":1000}",
         55u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(7u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    assert(b.devices[BRIDGE_B].b_v2_watch_active);
    assert(b.devices[BRIDGE_B].b_v2_watch_deadline_us == UINT64_C(1000060));
    sent[0] = 0;
    feed(101u, 8u,
         "{\"op\":\"v2_capture\",\"source\":\"LINE\",\"selector\":600,"
         "\"duration_ms\":20}",
         70u);
    assert(!*sent && strstr(reply(), "watch_active"));
    drain();
    b.devices[BRIDGE_A].a_campaign_active = true;
    b_step(9u, "{\"op\":\"v2_watch_line_finish\"}", "WATCH?\n", report, 80u);
    assert(!b.devices[BRIDGE_B].b_v2_watch_active);
    assert(b.devices[BRIDGE_B].b_v2_capture_samples == 2048u);
    b_step(10u, "{\"op\":\"v2_capture_dump\",\"offset\":1000,\"count\":2}", "DUMP 1000 2\n",
           "OK d=252:82,252:155\n", 90u);
    assert(b.devices[BRIDGE_A].a_campaign_active);
    b.devices[BRIDGE_A].a_campaign_active = false;
    b_step(11u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 100u);
    b_step(12u, "{\"op\":\"v2_watch_line_stop\"}", "WATCH STOP\n", "OK watch=0\n", 110u);
    assert(!b.devices[BRIDGE_B].b_v2_watch_active);
    assert(b.devices[BRIDGE_B].b_v2_capture_samples == 0u);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b.devices[BRIDGE_A].a_campaign_active = true;
    b.devices[BRIDGE_A].a_campaign_ram_mode = true;
    b.devices[BRIDGE_A].a_campaign_ram_log_volatile = true;
    b.devices[BRIDGE_A].a_campaign_ram_flash_used = 17u;
    b.devices[BRIDGE_A].a_status_fresh = false;
    sent[0] = 0;
    feed(101u, 1u, start, 90u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    a_step(2u, "{\"op\":\"a_campaign_status\"}", "FI_CAMP?\n",
           "OK state=2 error=0 ready=1 attempt=0 total=1 log_used=22 log_free=106 "
           "flash_status=0 flash_used=17 flash_free=2031 dac_on=1 "
           "storage=ram volatile=1 log_volatile=1\n",
           100u);
    assert(b.devices[BRIDGE_A].a_campaign_running_checked_us == 101u);
    b_step(2u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 110u);
    sent[0] = 0;
    b_step(3u, "{\"op\":\"v2_watch_line_finish\"}", "WATCH?\n", report, 120u);
    assert(!strstr(sent, "STOP\n") && b.devices[BRIDGE_A].a_campaign_active);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b_step(1u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    b.devices[BRIDGE_A].a_campaign_active = true;
    sent[0] = 0;
    bridge_tick(&b, UINT64_C(1000060));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_B].opened && !b.devices[BRIDGE_A].a_campaign_active);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b_step(1u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    sent[0] = 0;
    bridge_connect(&b, false, 70u);
    assert(strstr(sent, "WATCH STOP\n") && strstr(sent, "SOURCE_LEASE 0\n"));

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b_step(1u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    b.devices[BRIDGE_A].a_campaign_active = true;
    sent[0] = 0;
    feed(101u, 2u, "{\"op\":\"v2_watch_line_finish\"}", 80u);
    assert(!strcmp(sent, "WATCH?\n"));
    sent[0] = 0;
    uart(BRIDGE_B,
         "OK n=5000 per_min=1476470 per_mean=1481454 per_max=1488235 per_sd=100 "
         "hi_min=482352 hi_mean=704000 hi_max=917647 hi_sd=100 "
         "lo_min=570000 lo_max=1000000 per_max_ns=1488 hi_max_ns=917 lo_max_ns=1000 "
         "miss=1 extra=0 ovf=0 gaps=0 tpos=1000 snap=2048 fill=512\n",
         81u);
    assert(strstr(reply(), "b_v2_diagnostic_reply_invalid"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n"));
    assert(!b.devices[BRIDGE_B].verified && !b.devices[BRIDGE_A].a_campaign_active);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b_step(1u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    b.devices[BRIDGE_A].a_campaign_active = true;
    sent[0] = 0;
    uart(BRIDGE_B, "OK unsolicited=1\n", 80u);
    assert(strstr(reply(), "unexpected_uart_line"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n"));
    assert(!b.devices[BRIDGE_A].a_campaign_active);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b_step(1u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    b.devices[BRIDGE_A].a_campaign_active = true;
    sent[0] = 0;
    feed(101u, 2u, "{\"op\":\"query\",\"query\":\"status\"}", 70u);
    assert(!strcmp(sent, "ST?\n"));
    sent[0] = 0;
    uart(BRIDGE_B, "OK fw=unrelated ver=1\n", 71u);
    assert(strstr(reply(), "firmware_identity_changed"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n"));
    assert(!b.devices[BRIDGE_A].a_campaign_active);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    b_step(1u, start, "WATCH LINE 600 100\n", "OK watch=1\n", 60u);
    b.devices[BRIDGE_A].a_campaign_active = true;
    sent[0] = 0;
    feed(101u, 2u, "{\"op\":\"close\"}", 80u);
    assert(strstr(reply(), "closed"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].a_campaign_active && !b.devices[BRIDGE_B].opened);

    init();
    open_b();
    open_a_safe(25u);
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 50u;
    sent[0] = 0;
    feed(101u, 1u, start, 60u);
    assert(!strcmp(sent, "WATCH LINE 600 100\n") && b.devices[BRIDGE_B].pending);
    b.devices[BRIDGE_A].a_campaign_active = true;
    sent[0] = 0;
    bridge_tick(&b, BRIDGE_TIMEOUT_US + 61u);
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].a_campaign_active && !b.devices[BRIDGE_B].opened);
}
static void test_development_a_us_watch_bridge(void)
{
    static const char *idle =
        "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
        "active=0 terminal=0 applied=0 due_us=0 armed=0 out=0 unwired=0\n";
    static const char *started =
        "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
        "active=1 terminal=0 applied=0 due_us=291 armed=1 out=1 unwired=1\n";
    static const char *progress =
        "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
        "active=1 terminal=0 applied=2 due_us=639 armed=1 out=1 unwired=1\n";
    static const char *done =
        "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
        "active=0 terminal=1 applied=6 due_us=0 armed=0 out=0 unwired=0\n";
    static const char *watch =
        "OK n=5000 per_min=1476470 per_mean=1481454 per_max=1488235 per_sd=100 "
        "hi_min=482352 hi_mean=704000 hi_max=917647 hi_sd=100 "
        "lo_min=570000 lo_max=1000000 per_max_ns=1488 hi_max_ns=917 lo_max_ns=1000 "
        "miss=0 extra=0 ovf=0 gaps=0 tpos=1000 snap=2048 fill=512\n";
    static const char *shot =
        "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":1,"
        "\"baseline_code\":2048,\"delta_code\":331,\"delay_us\":351,"
        "\"offset_us\":-60,\"width_us\":198,\"gap_us\":150,\"count\":3,"
        "\"lease_ms\":100}";

    init();
    open_b();
    open_a_safe(25u);
    a_step(2u, "{\"op\":\"a_us_status\"}", "FI_US?\n", idle, 30u);
    assert(b.devices[BRIDGE_A].a_us_supported);
    a_step(3u, "{\"op\":\"set_period\",\"period_counts\":8059}", "PER 8059\n",
           "OK per=8059 f_mHz=21000000 f_Hz=21000\n", 35u);
    assert(!b.devices[BRIDGE_A].a_us_supported);
    a_step(4u, "{\"op\":\"set_limits\",\"min_counts\":96,\"max_counts\":7963}",
           "LIM 96 7963\n", "OK lo=96 hi=7963\n", 40u);
    assert(!b.devices[BRIDGE_A].a_us_supported);
    a_step(5u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0\n", 45u);

    b_step(1u, "{\"op\":\"source_lease\",\"lease_ms\":3000}", "SOURCE_LEASE 3000\n",
           "OK source_lease_ms=3000 source_lease_active=1\n", 55u);
    b_step(2u, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", "GPU OUT 1\n", "OK out=1\n",
           60u);
    b_step(3u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=1 drive=1 passive=0 source_lease_active=1 acq_busy=0 "
           "dacs=-1 dacg=-1\n",
           65u);
    b_step(4u,
           "{\"op\":\"v2_watch_line_start\",\"selector\":900,\"trigger_ns\":90,"
           "\"timeout_ms\":1000}",
           "WATCH LINE 900 90\n", "OK watch=1\n", 70u);
    sent[0] = 0;
    feed(202u, 6u, shot, 72u);
    assert(!*sent && strstr(reply(), "unsupported")); /* Stale A capability cache. */
    assert(b.devices[BRIDGE_B].b_v2_watch_active);
    drain();
    a_step(7u, "{\"op\":\"a_us_status\"}", "FI_US?\n", idle, 75u);
    assert(b.devices[BRIDGE_A].a_us_supported);
    a_step(8u, shot, "FI_US_RUN_UNWIRED 1 2048 331 351 -60 198 150 3 100\n", started,
           80u);
    assert(b.devices[BRIDGE_A].a_us_active && b.devices[BRIDGE_A].running);
    sent[0] = 0;
    bridge_tick(&b, 90u);
    assert(!*sent && b.devices[BRIDGE_A].verified);
    feed(101u, 5u, "{\"op\":\"v2_watch_line_finish\"}", 91u);
    assert(!*sent && strstr(reply(), "a_us_active"));
    drain();
    feed(202u, 9u, "{\"op\":\"query\",\"query\":\"status\"}", 92u);
    assert(!*sent && strstr(reply(), "a_us_active"));
    drain();
    a_step(10u, "{\"op\":\"a_us_status\"}", "FI_US?\n", progress, 100u);
    a_step(11u, "{\"op\":\"a_us_status\"}", "FI_US?\n", done, 120u);
    assert(!b.devices[BRIDGE_A].a_us_active && !b.devices[BRIDGE_A].running);
    b_step(6u, "{\"op\":\"v2_watch_line_finish\"}", "WATCH?\n", watch, 130u);
    a_step(12u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0\n", 140u);
    assert(b.devices[BRIDGE_A].a_status_safe);
    b_step(7u, "{\"op\":\"source_lease\",\"lease_ms\":0}", "SOURCE_LEASE 0\n",
           "OK source_lease_ms=0 source_lease_active=0\n", 150u);
    sent[0] = 0;
    bridge_tick(&b, 160u);
    assert(!*sent);
}
static void test_development_a_us_rejection_and_abort(void)
{
    static const char *idle =
        "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
        "active=0 terminal=0 applied=0 due_us=0 armed=0 out=0 unwired=0\n";
    static const char *invalid_first =
        "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":1,"
        "\"baseline_code\":2048,\"delta_code\":331,\"delay_us\":351,"
        "\"offset_us\":-400,\"width_us\":198,\"gap_us\":150,\"count\":3,"
        "\"lease_ms\":100}";
    static const char *valid =
        "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":1,"
        "\"baseline_code\":2048,\"delta_code\":-331,\"delay_us\":351,"
        "\"offset_us\":-60,\"width_us\":198,\"gap_us\":150,\"count\":3,"
        "\"lease_ms\":100}";

    init();
    open_b();
    open_a_safe(25u);
    a_step(2u, "{\"op\":\"a_us_status\"}", "FI_US?\n", idle, 30u);
    b.devices[BRIDGE_A].a_period_counts = 8059u;
    b.devices[BRIDGE_A].a_min_counts = 96u;
    b.devices[BRIDGE_A].a_max_counts = 7963u;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 32u;
    b.devices[BRIDGE_B].b_v2_watch_active = true;
    b.devices[BRIDGE_B].b_v2_watch_deadline_us = UINT64_C(1000000);

    sent[0] = 0;
    feed(202u, 3u, invalid_first, 40u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(202u, 4u,
         "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":1,"
         "\"baseline_code\":2048,\"delta_code\":331,\"delay_us\":351,"
         "\"offset_us\":-0,\"width_us\":198,\"gap_us\":150,\"count\":3,"
         "\"lease_ms\":100}",
         41u);
    assert(!*sent && strstr(reply(), "invalid_json"));
    drain();
    feed(202u, 4u,
         "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":0,"
         "\"baseline_code\":2048,\"delta_code\":331,\"delay_us\":351,"
         "\"offset_us\":-60,\"width_us\":198,\"gap_us\":150,\"count\":3,"
         "\"lease_ms\":100}",
         42u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(202u, 5u,
         "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":1,"
         "\"baseline_code\":2048,\"delta_code\":331,\"delay_us\":351,"
         "\"offset_us\":-60,\"width_us\":198,\"gap_us\":0,\"count\":3,"
         "\"lease_ms\":100}",
         43u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].b_v2_watch_deadline_us = 100u;
    feed(202u, 6u, valid, 44u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].b_v2_watch_deadline_us = UINT64_C(1000000);
    sent[0] = 0;
    feed(202u, 7u, valid, 45u);
    assert(!strcmp(sent, "FI_US_RUN_UNWIRED 1 2048 -331 351 -60 198 150 3 100\n"));
    assert(b.devices[BRIDGE_A].running);
    sent[0] = 0;
    uart(BRIDGE_A,
         "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
         "active=1 terminal=0 applied=7 due_us=291 armed=1 out=1 unwired=1\n",
         46u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].verified && !b.devices[BRIDGE_B].opened);
}
static void development_a_us_active_fixture(void)
{
    init();
    open_b();
    open_a_safe(25u);
    a_step(2u, "{\"op\":\"a_us_status\"}", "FI_US?\n",
           "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
           "active=0 terminal=0 applied=0 due_us=0 armed=0 out=0 unwired=0\r\n",
           30u);
    b.devices[BRIDGE_A].a_period_counts = 8059u;
    b.devices[BRIDGE_A].a_min_counts = 96u;
    b.devices[BRIDGE_A].a_max_counts = 7963u;
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(3000000);
    b.devices[BRIDGE_B].b_gpu_on = true;
    b.devices[BRIDGE_B].b_gpu_checked_us = 32u;
    b.devices[BRIDGE_B].b_v2_watch_active = true;
    b.devices[BRIDGE_B].b_v2_watch_deadline_us = UINT64_C(1000000);
    a_step(3u,
           "{\"op\":\"a_us_run_unwired\",\"ack_reduced_protection\":1,"
           "\"baseline_code\":2048,\"delta_code\":331,\"delay_us\":351,"
           "\"offset_us\":-60,\"width_us\":198,\"gap_us\":150,\"count\":3,"
           "\"lease_ms\":100}",
           "FI_US_RUN_UNWIRED 1 2048 331 351 -60 198 150 3 100\n",
           "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
           "active=1 terminal=0 applied=0 due_us=291 armed=1 out=1 unwired=1\n",
           40u);
    assert(b.devices[BRIDGE_A].a_us_active && b.devices[BRIDGE_B].b_v2_watch_active);
}
static void test_development_a_us_abort_paths(void)
{
    development_a_us_active_fixture();
    sent[0] = 0;
    feed(101u, 1u, "{\"op\":\"v2_watch_line_stop\"}", 50u);
    assert(strstr(reply(), "a_us_aborted_by_watch_stop"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_B].opened && !b.devices[BRIDGE_A].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    bridge_tick(&b, UINT64_C(1000000));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_B].opened && !b.devices[BRIDGE_A].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    feed(202u, 4u, "{\"op\":\"a_us_cancel\"}", 50u);
    assert(!strcmp(sent, "FI_US_CANCEL\n"));
    sent[0] = 0;
    uart(BRIDGE_A, "ERR FI_US_NOT_RUNNING\n", 51u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_B].opened && !b.devices[BRIDGE_A].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    feed(202u, 4u, "{\"op\":\"a_us_status\"}", 50u);
    assert(!strcmp(sent, "FI_US?\n"));
    sent[0] = 0;
    uart(BRIDGE_A,
         "OK mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit "
         "active=0 terminal=1 applied=6 due_us=0 armed=0 out=0 unwired=0 extra=1\n",
         51u);
    assert(strstr(reply(), "a_command_or_readback_failed"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));

    development_a_us_active_fixture();
    b.devices[BRIDGE_B].b_v2_watch_deadline_us = UINT64_C(4000000);
    b.devices[BRIDGE_B].b_source_lease_until_us = UINT64_C(5000000);
    sent[0] = 0;
    feed(202u, 4u, "{\"op\":\"a_us_status\"}", 50u);
    assert(!strcmp(sent, "FI_US?\n"));
    sent[0] = 0;
    bridge_tick(&b, BRIDGE_TIMEOUT_US + 51u);
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].verified && !b.devices[BRIDGE_B].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    bridge_uart_feed(&b, BRIDGE_A, (const uint8_t *)"\001", 1u, 50u);
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].verified && !b.devices[BRIDGE_B].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    bridge_uart_error(&b, BRIDGE_A, 50u);
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].verified && !b.devices[BRIDGE_B].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    feed(202u, 4u, "{\"op\":\"close\"}", 50u);
    assert(strstr(reply(), "closed"));
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].opened && !b.devices[BRIDGE_B].verified);

    development_a_us_active_fixture();
    sent[0] = 0;
    bridge_connect(&b, false, 50u);
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(!b.devices[BRIDGE_A].opened && !b.devices[BRIDGE_B].opened);

    development_a_us_active_fixture();
    sent[0] = 0;
    feed(202u, 4u, "{\"op\":\"stop\"}", 50u);
    assert(strstr(sent, "STOP\n") && strstr(sent, "WATCH STOP\n") &&
           strstr(sent, "SOURCE_LEASE 0\n"));
    assert(b.devices[BRIDGE_A].pending && !b.devices[BRIDGE_B].verified);
    sent[0] = 0;
    uart(BRIDGE_A, "OK armed=0 out=0 pa9=1 unwired=0\n", 51u);
    assert(strstr(reply(), "uart_hex") && !*sent);
}
static void development_put32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8u);
    bytes[2] = (uint8_t)(value >> 16u);
    bytes[3] = (uint8_t)(value >> 24u);
}
static void test_development_loader_transport(void)
{
    uint8_t image[0x208u];
    uint32_t expected_crc;
    uint32_t sequence = 4u;
    uint32_t offset;
    uint64_t now = 100250u;
    static const char digits[] = "0123456789ABCDEF";
    char json[240], command[128], answer[48], hex[97];
    size_t i, count;

    init();
    feed(101u, 0u, "{\"op\":\"open\",\"device\":\"B\"}", 10u);
    uart(BRIDGE_B, TEST_B_WRONG_IDENTITY, 11u);
    assert(b.devices[BRIDGE_B].verified && b.devices[BRIDGE_B].b_loader_mode == 1u);
    drain();
    open_a_safe(20u);
    b_step(1u, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 30u);
    sent[0] = 0;
    feed(101u, 2u, "{\"op\":\"b_loader_enter\"}", 40u);
    assert(!strcmp(sent, "SOURCE_LEASE 0\n"));
    sent[0] = 0;
    uart(BRIDGE_B, "OK source_lease_ms=0 source_lease_active=0\n", 41u);
    assert(!strcmp(sent, "BOOT\n") && b.devices[BRIDGE_B].pending);
    sent[0] = 0;
    uart(BRIDGE_B, "OK boot=1\n", 42u);
    assert(local_last_action == BRIDGE_LOCAL_B_BAUD);
    assert(b.devices[BRIDGE_B].pending && !*sent);
    bridge_tick(&b, 100100u);
    assert(!strcmp(sent, "ID?\n"));
    sent[0] = 0;
    uart(BRIDGE_B, "OK fw=tboot ver=1 app=1 len=4096 psz=2048\n", 100101u);
    assert(b.devices[BRIDGE_B].b_loader_mode == 2u && !b.devices[BRIDGE_B].pending);
    assert(strstr(reply(), "uart_hex"));
    drain();
    b_step(3u, "{\"op\":\"b_loader_identity\"}", "ID?\n",
           "OK fw=tboot ver=1 app=1 len=4096 psz=2048\n", 100200u);

    memset(image, 0, sizeof image);
    development_put32(image, UINT32_C(0x20010000));
    development_put32(image + 4u, UINT32_C(0x08002051));
    development_put32(image + 32u, 0x200u);
    development_put32(image + 36u, UINT32_C(0x32545354));
    image[40u] = 0xABu;
    development_put32(image + 0x200u, bridge_crc32(image, 0x200u));
    memset(image + 0x204u, 0xFF, 4u);
    expected_crc = bridge_crc32(image, sizeof image);
    b_step(sequence++, "{\"op\":\"b_loader_erase\",\"size\":520}", "ERASE 520\n", "OK pages=1\n",
           now++);
    sent[0] = 0;
    feed(101u, sequence++, "{\"op\":\"b_loader_write\",\"offset\":8,\"data\":\"0000000000000000\"}",
         now++);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    memset(hex, '0', 96u);
    hex[96u] = '\0';
    snprintf(json, sizeof json, "{\"op\":\"b_loader_write\",\"offset\":0,\"data\":\"%s\"}", hex);
    sent[0] = 0;
    feed(101u, sequence++, json, now++);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    for (offset = 0u; offset < sizeof image; offset += (uint32_t)count)
    {
        count = sizeof image - offset;
        if (count > BRIDGE_B_LOADER_CHUNK_MAX)
        {
            count = BRIDGE_B_LOADER_CHUNK_MAX;
        }
        for (i = 0u; i < count; ++i)
        {
            hex[i * 2u] = digits[image[offset + i] >> 4u];
            hex[i * 2u + 1u] = digits[image[offset + i] & 15u];
        }
        hex[count * 2u] = '\0';
        if (offset == 0u)
        {
            hex[81u] = 'b';
            snprintf(json, sizeof json, "{\"op\":\"b_loader_write\",\"offset\":0,\"data\":\"%s\"}",
                     hex);
            sent[0] = 0;
            feed(101u, sequence++, json, now++);
            assert(!*sent && strstr(reply(), "unsupported"));
            drain();
            hex[81u] = 'B';
        }
        snprintf(json, sizeof json, "{\"op\":\"b_loader_write\",\"offset\":%u,\"data\":\"%s\"}",
                 (unsigned)offset, hex);
        snprintf(command, sizeof command, "W %X %s\n", (unsigned)offset, hex);
        snprintf(answer, sizeof answer, "OK n=%u\n", (unsigned)count);
        b_step(sequence++, json, command, answer, now++);
    }
    sent[0] = 0;
    feed(101u, sequence++, "{\"op\":\"b_loader_go\"}", now++);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    snprintf(json, sizeof json, "{\"op\":\"b_loader_crc\",\"size\":520,\"crc\":%u}",
             (unsigned)(expected_crc ^ 1u));
    sent[0] = 0;
    feed(101u, sequence++, json, now++);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    snprintf(json, sizeof json, "{\"op\":\"b_loader_crc\",\"size\":520,\"crc\":%u}",
             (unsigned)expected_crc);
    snprintf(answer, sizeof answer, "OK crc=%u\n", (unsigned)expected_crc);
    b_step(sequence++, json, "CRC 520\n", answer, now++);
    assert(b.devices[BRIDGE_B].b_loader_crc_verified);
    sent[0] = 0;
    feed(101u, sequence++, "{\"op\":\"b_loader_go\"}", now++);
    assert(!strcmp(sent, "GO\n"));
    sent[0] = 0;
    uart(BRIDGE_B, "OK go=1\n", now++);
    assert(b.devices[BRIDGE_B].pending && !*sent);
    bridge_tick(&b, now + 100001u);
    assert(!strcmp(sent, "ID?\n"));
    uart(BRIDGE_B, TEST_B_IDENTITY, now + 100002u);
    assert(!b.devices[BRIDGE_B].pending && b.devices[BRIDGE_B].b_loader_mode == 0u);
    assert(strstr(reply(), "uart_hex"));
    drain();

    init();
    feed(101u, 0u, "{\"op\":\"open\",\"device\":\"B\"}", 10u);
    bridge_tick(&b, BRIDGE_TIMEOUT_US + 11u);
    assert(!strcmp(sent, "ID?\nID?\n"));
    assert(b.devices[BRIDGE_B].b_loader_probe_115200);
    uart(BRIDGE_B, "OK fw=tboot ver=1 app=0 len=0 psz=4096\n", BRIDGE_TIMEOUT_US + 12u);
    assert(b.devices[BRIDGE_B].verified && b.devices[BRIDGE_B].b_loader_mode == 2u);
    drain();
    sent[0] = 0;
    feed(101u, 1u, "{\"op\":\"b_loader_erase\",\"size\":520}", BRIDGE_TIMEOUT_US + 13u);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    open_a_safe(BRIDGE_TIMEOUT_US + 15u);
    sent[0] = 0;
    feed(101u, 2u, "{\"op\":\"b_loader_erase\",\"size\":520}", BRIDGE_TIMEOUT_US + 19u);
    assert(!strcmp(sent, "ERASE 520\n"));
    bridge_tick(&b, BRIDGE_TIMEOUT_US + UINT64_C(6000000));
    assert(b.devices[BRIDGE_A].opened);
    uart(BRIDGE_B, "OK pages=2\n", BRIDGE_TIMEOUT_US + UINT64_C(6000001));
    assert(strstr(reply(), "b_loader_reply_invalid"));
    assert(!b.devices[BRIDGE_B].verified);
}
#endif
static void test_dual_active_status_and_a_race(void)
{
    init();
    open_b();
    open_a_safe(21u);
    b_step(1, "{\"op\":\"source_lease\",\"lease_ms\":1000}", "SOURCE_LEASE 1000\n",
           "OK source_lease_ms=1000 source_lease_active=1\n", 30);
    b_step(2, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", "GPU OUT 1\n", "OK out=1\n", 40);
    b_step(3, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=1 dacs=-1 dacg=-1 drive=1 passive=0 acq_busy=0 "
           "source_lease_enforced=1 source_lease_active=1 source_lease_left_ms=900\n",
           50);
    assert(b.devices[BRIDGE_B].verified);
    assert(!b.devices[BRIDGE_B].b_source_safe);
    b_step(4, "{\"op\":\"gpu_out\",\"mode\":\"z\"}", "GPU OUT Z\n", "OK out=Z\n", 60);
    b_step(5, "{\"op\":\"source_lease\",\"lease_ms\":0}", "SOURCE_LEASE 0\n",
           "OK source_lease_ms=0 source_lease_active=0\n", 70);
    b_step(6, "{\"op\":\"query\",\"query\":\"status\"}", "ST?\n",
           "OK out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0\n", 80);
    assert(b.devices[BRIDGE_B].verified);
    assert(b.devices[BRIDGE_B].b_source_safe);

    init();
    open_b();
    b.devices[BRIDGE_A].opened = true;
    b.devices[BRIDGE_A].verified = true;
    b.devices[BRIDGE_A].running = true;
    b.devices[BRIDGE_B].running = true;
    b_step(1, "{\"op\":\"stop\"}", "ACQ STOP\n", "OK stopped=1\n", 30);
    assert(!b.devices[BRIDGE_B].running && b.devices[BRIDGE_A].running);
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 40);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    bridge_tick(&b, 45u);
    assert(!b.devices[BRIDGE_A].running && !b.devices[BRIDGE_A].verified);
    assert(!strcmp(sent, "STOP\n"));
    sent[0] = 0;
    feed(101, 3, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 46);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].b_source_lease_active = true;
    b.devices[BRIDGE_B].b_source_lease_until_us = 1000000u;
    feed(101, 4, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", 50);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].b_source_lease_active = false;
    b.devices[BRIDGE_B].a_segment_count = 1u;
    b.devices[BRIDGE_B].a_program_crc = 1234u;
    b.devices[BRIDGE_B].a_program_duration_ms = 1u;
    b.devices[BRIDGE_B].b_dac_program_ready = true;
    b.devices[BRIDGE_B].b_dac_program_readback = true;
    b.devices[BRIDGE_B].b_source_safe = true;
    b.devices[BRIDGE_B].b_status_checked_us = 55u;
    feed(101, 5, "{\"op\":\"dac_s_run_program\",\"lease_ms\":100,\"program_crc\":1234}", 60);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_A].opened = false;
    open_a_safe(70u);
    b_step(6, "{\"op\":\"source_lease\",\"lease_ms\":1000}", "SOURCE_LEASE 1000\n",
           "OK source_lease_ms=1000 source_lease_active=1\n", 80);
    b_step(7, "{\"op\":\"gpu_out\",\"mode\":\"on\"}", "GPU OUT 1\n", "OK out=1\n", 90);
}
static void test_dual_v2_measurements(void)
{
    init();
    open_b();
    feed(101, 1, "{\"op\":\"v2_scope_dump\",\"offset\":0,\"count\":1}", 30);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b_step(2, "{\"op\":\"v2_adc\",\"channel\":\"LINE\",\"samples\":256}", "ADC LINE 256\n",
           "OK min=0 mean=5 max=10 mid=0 p1=1 p99=9\n", 40);
    b_step(3,
           "{\"op\":\"v2_meter\",\"source\":\"LINE\",\"selector\":900,"
           "\"duration_ms\":50}",
           "MET LINE 900 50\n", "OK f_mHz=1000000 duty_ppm=500000 edges=100 f_Hz=1000\n", 50);
    b_step(4,
           "{\"op\":\"v2_capture\",\"source\":\"GPU\",\"selector\":2,"
           "\"duration_ms\":50}",
           "CAP GPU 2 50\n", "OK n=10 per_mean=1000 snap=2\n", 60);
    assert(b.devices[BRIDGE_B].b_v2_capture_samples == 2u);
    b_step(5, "{\"op\":\"v2_capture_dump\",\"offset\":0,\"count\":2}", "DUMP 0 2\n",
           "OK d=123:456,789:012\n", 70);
    b_step(6,
           "{\"op\":\"v2_delay\",\"reference\":\"GPU\",\"signal\":\"LINE\","
           "\"edge\":\"F\",\"selector\":2,\"duration_ms\":50}",
           "DLY GPU LINE F 2 50\n", "OK n=10 per_mean=1000 dly_mean=500 snap=2\n", 80);
    b_step(7,
           "{\"op\":\"v2_scope\",\"channel\":\"DACS\",\"samples\":4,"
           "\"sample_time\":7}",
           "SCOPE DACS 4 7\n", "OK n=4 dt_ps=1000 vdda=3300\n", 90);
    assert(b.devices[BRIDGE_B].b_v2_scope_samples == 4u);
    b_step(8, "{\"op\":\"v2_scope_dump\",\"offset\":0,\"count\":4}", "SDUMP 0 4\n",
           "OK d=ABCDEF123456\n", 100);
    b_step(9, "{\"op\":\"v2_info\"}", "INFO?\n", "OK fw=tester ver=3 image=1000 crc=1A2B boots=2\n",
           110);
    b_step(10, "{\"op\":\"v2_crc\"}", "CRC?\n", "OK crc=1A2B len=1000 same=1\n", 120);
    b_step(11, "{\"op\":\"v2_temp\"}", "TEMP?\n", "OK temp_c10=-100 vdda=3300\n", 130);
    b_step(12, "{\"op\":\"v2_counters\"}", "CNT?\n", "OK up=100 cmds=12 errs=0\n", 140);
    b_step(13, "{\"op\":\"v2_events\"}", "EVT?\n",
           "OK total=2 kept=2 boots=1 first=0 d=1:1:1:0,1:2:2:0\n", 150);
    b_step(14, "{\"op\":\"v2_events\",\"first\":1,\"count\":1}", "EVT? 1 1\n",
           "OK total=2 kept=2 boots=1 first=1 d=1:2:2:0\n", 160);
    b_step(15, "{\"op\":\"v2_selftest\"}", "SELFTEST\n", "OK pass=1 fails=0 vdda=3300\n", 170);
}
static void test_dual_v2_guards(void)
{
    init();
    open_b();
    feed(101, 1, "{\"op\":\"v2_adc\",\"channel\":\"WR\",\"samples\":1}", 30);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 2,
         "{\"op\":\"v2_meter\",\"source\":\"LINE\",\"selector\":99,"
         "\"duration_ms\":50}",
         40);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 3,
         "{\"op\":\"v2_delay\",\"reference\":\"LINE\",\"signal\":\"LINE\","
         "\"edge\":\"F\",\"selector\":2,\"duration_ms\":50}",
         50);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 4,
         "{\"op\":\"v2_meter\",\"source\":\"LINE\",\"selector\":900,"
         "\"duration_ms\":5000}",
         60);
    assert(!strcmp(sent, "MET LINE 900 5000\n"));
    bridge_tick(&b, 6000060u);
    assert(b.devices[BRIDGE_B].opened && b.devices[BRIDGE_B].pending);
    uart(BRIDGE_B, "ERR timeout\n", 6000061u);
    assert(strstr(reply(), "\"ok\":false"));
    assert(b.devices[BRIDGE_B].verified && !b.devices[BRIDGE_B].pending);
    drain();

    init();
    open_b();
    b.devices[BRIDGE_B].running = true;
    feed(101, 1, "{\"op\":\"v2_adc\",\"channel\":\"LINE\",\"samples\":16}", 30);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].running = false;
    b.devices[BRIDGE_B].b_dac_program_running = true;
    feed(101, 2, "{\"op\":\"v2_adc\",\"channel\":\"LINE\",\"samples\":16}", 40);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    b.devices[BRIDGE_B].b_dac_program_running = false;
    feed(101, 3, "{\"op\":\"v2_adc\",\"channel\":\"LINE\",\"samples\":16}", 50);
    assert(!strcmp(sent, "ADC LINE 16\n"));
    sent[0] = 0;
    uart(BRIDGE_B, "OK min=10 mean=5 max=11 mid=0 p1=1 p99=9\n", 51);
    assert(strstr(reply(), "b_v2_diagnostic_reply_invalid"));
    assert(!b.devices[BRIDGE_B].verified);
}
static void test_dual_local_ops(void)
{
    init();
    feed(0, 0, "{\"op\":\"pico_gpio\"}", 10);
    assert(local_last_action == BRIDGE_LOCAL_GPIO);
    assert(strstr(reply(), "local_action"));
    drain();
    feed(0, 1, "{\"op\":\"pico_adc\",\"channel\":\"line\",\"samples\":64}", 20);
    assert(local_last_action == BRIDGE_LOCAL_ADC_LINE);
    drain();
    feed(0, 2, "{\"op\":\"pico_adc\",\"channel\":\"line\",\"samples\":1}", 30);
    assert(strstr(reply(), "unsupported"));
    drain();
    feed(0, 3, "{\"op\":\"pico_pwm\",\"mode\":\"low\",\"lease_ms\":100}", 40);
    assert(strstr(reply(), "unsupported") && local_last_action == BRIDGE_LOCAL_ADC_LINE);
    drain();
    feed(0, 4, "{\"op\":\"pico_pwm\",\"mode\":\"high\",\"lease_ms\":100}", 50);
    assert(strstr(reply(), "unsupported") && local_last_action == BRIDGE_LOCAL_ADC_LINE);
    drain();
    feed(0, 5,
         "{\"op\":\"pico_pwm\",\"mode\":\"pwm\",\"frequency_hz\":100000,"
         "\"duty_ppm\":500000,\"lease_ms\":1000}",
         60);
    assert(strstr(reply(), "unsupported") && local_last_action == BRIDGE_LOCAL_ADC_LINE);
    drain();
    feed(0, 6, "{\"op\":\"pico_pwm\",\"mode\":\"off\"}", 70);
    assert(local_last_action == BRIDGE_LOCAL_PWM_OFF);
    drain();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 80);
    uart(BRIDGE_B, "OK source_lease_ms=1000 source_lease_active=1\n", 81);
    drain();
    feed(0, 7, "{\"op\":\"pico_pwm\",\"mode\":\"high\",\"lease_ms\":100}", 90);
    assert(strstr(reply(), "unsupported") && local_last_action == BRIDGE_LOCAL_PWM_OFF);
    drain();
    feed(101, 2, "{\"op\":\"source_lease\",\"lease_ms\":0}", 100);
    uart(BRIDGE_B, "OK source_lease_ms=0 source_lease_active=0\n", 101);
    drain();
    feed(101, 3, "{\"op\":\"start\",\"mode\":\"stream\",\"frames\":0,\"duration_ms\":1000}", 110);
    uart(BRIDGE_B, "OK command=START capture=1 mode=stream goal=0 duration_ms=1000\n", 111);
    drain();
    feed(0, 8, "{\"op\":\"pico_pwm\",\"mode\":\"high\",\"lease_ms\":100}", 120);
    assert(strstr(reply(), "unsupported") && local_last_action == BRIDGE_LOCAL_PWM_OFF);
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static void test_development_passive_observer_ops(void)
{
    init();
    feed(0, 0, "{\"op\":\"pico_observer_arm\",\"rate_mhz\":75,\"duration_us\":13981}",
         10);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_ARM && local_last_a == 75u &&
           local_last_b == 13981u);
    drain();
    feed(0, 1, "{\"op\":\"pico_observer_status\"}", 20);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_STATUS);
    drain();
    feed(0, 2, "{\"op\":\"pico_observer_raw\",\"offset\":12,\"count\":16}", 30);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_RAW_PAGE && local_last_a == 12u &&
           local_last_b == 16u);
    drain();
    feed(0, 3, "{\"op\":\"pico_observer_edges\",\"offset\":24,\"count\":8}", 40);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_EDGE_PAGE && local_last_a == 24u &&
           local_last_b == 8u);
    drain();
    feed(0, 4, "{\"op\":\"pico_observer_arm\",\"rate_mhz\":150,\"duration_us\":13981}",
         50);
    assert(strstr(reply(), "unsupported") &&
           local_last_action == BRIDGE_LOCAL_OBSERVER_EDGE_PAGE);
    drain();
    feed(0, 5, "{\"op\":\"pico_observer_arm\",\"rate_mhz\":100,\"duration_us\":100}",
         60);
    assert(strstr(reply(), "unsupported") &&
           local_last_action == BRIDGE_LOCAL_OBSERVER_EDGE_PAGE);
    drain();
    feed(0, 6, "{\"op\":\"pico_observer_cancel\"}", 70);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_CANCEL);
    drain();
    feed(0, 7, "{\"op\":\"pico_observer_snapshot\",\"rate_mhz\":150,\"duration_us\":6990}", 80);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_SNAPSHOT && local_last_a == 150u &&
           local_last_b == 6990u);
    drain();
    feed(0, 8, "{\"op\":\"pico_observer_snapshot\",\"rate_mhz\":150,\"duration_us\":6991}", 90);
    assert(strstr(reply(), "unsupported") &&
           local_last_action == BRIDGE_LOCAL_OBSERVER_SNAPSHOT);
    drain();
    feed(0, 9, "{\"op\":\"pico_observer_snapshot\",\"rate_mhz\":100,\"duration_us\":100}", 100);
    assert(strstr(reply(), "unsupported") &&
           local_last_action == BRIDGE_LOCAL_OBSERVER_SNAPSHOT);
    drain();
    feed(0, 10, "{\"op\":\"pico_observer_snapshot\",\"rate_mhz\":75,\"duration_us\":13981}",
         110);
    assert(local_last_action == BRIDGE_LOCAL_OBSERVER_SNAPSHOT && local_last_a == 75u &&
           local_last_b == 13981u);
}
#endif
static void test_dual_source_lease_validation(void)
{
    init();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"source_lease\",\"lease_ms\":200}", 30);
    uart(BRIDGE_B, "OK source_lease_ms=200 source_lease_active=1\n", 31);
    drain();
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"gpu_gap\",\"duration_us\":200000,\"level\":0}", 40);
    assert(!*sent && strstr(reply(), "unsupported"));
    drain();
    feed(101, 3, "{\"op\":\"gpu_gap\",\"duration_us\":50000,\"level\":0}", 50);
    assert(!strcmp(sent, "GPU GAP 50000 0\n"));
    uart(BRIDGE_B, "OK gap=50000 level=0\n", 50051);
    drain();

    init();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"source_lease\",\"lease_ms\":1000}", 30);
    assert(!strcmp(sent, "SOURCE_LEASE 1000\n"));
    sent[0] = 0;
    uart(BRIDGE_B, "OK source_lease_ms=999 source_lease_active=1\n", 31);
    assert(!b.devices[BRIDGE_B].verified);
    assert(!b.devices[BRIDGE_B].b_source_lease_active);
    assert(!strcmp(sent, "SOURCE_LEASE 0\n"));
    assert(strstr(reply(), "b_source_lease_unconfirmed"));

    init();
    open_b();
    open_a_safe(21u);
    feed(101, 1, "{\"op\":\"source_lease\",\"lease_ms\":10000}", 30);
    uart(BRIDGE_B, "OK source_lease_ms=10000 source_lease_active=1\n", 31);
    drain();
    sent[0] = 0;
    feed(101, 2, "{\"op\":\"gpu_gap\",\"duration_us\":5000000,\"level\":0}", 40);
    assert(!strcmp(sent, "GPU GAP 5000000 0\n"));
    bridge_tick(&b, UINT64_C(5100000));
    assert(b.devices[BRIDGE_B].opened && b.devices[BRIDGE_B].pending);
    uart(BRIDGE_B, "OK gap=5000000 level=0\n", UINT64_C(5100001));
    assert(b.devices[BRIDGE_B].opened && !b.devices[BRIDGE_B].pending);
    drain();
    bridge_tick(&b, UINT64_C(5200000));
    assert(b.devices[BRIDGE_B].opened);
}
#endif
int main(void)
{
    test_crc();
    test_session();
    test_start_rejection();
    test_whitelist();
    test_faults();
    test_queue();
    test_full_queue_request_is_not_dispatched();
    test_two_devices();
    test_a_profile();
#if defined(PICO_V61_CONNECTED_DUAL_B)
    test_dual_b_identity_and_sources();
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    test_development_target_sim_gateway();
    test_development_v2_watch_line();
    test_development_a_us_watch_bridge();
    test_development_a_us_rejection_and_abort();
    test_development_a_us_abort_paths();
    test_development_loader_transport();
#endif
    test_dual_active_status_and_a_race();
    test_dual_v2_measurements();
    test_dual_v2_guards();
    test_dual_dac_s_program();
    test_dual_dac_s_early_completion();
    test_dual_local_ops();
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    test_development_passive_observer_ops();
#endif
    test_dual_source_lease_validation();
#endif
#if defined(PICO_V61_CONNECTED_V61_A)
    test_connected_control();
    test_connected_abort();
    test_connected_validation();
    test_connected_lease();
    test_connected_unwired_program();
    test_connected_preset_program();
    test_connected_preset_hrpwm();
    test_connected_unwired_hrpwm();
#if defined(PICO_V62_CONNECTED_A)
    test_connected_clone();
#if defined(PICO_V76_CONNECTED_A)
    test_connected_clone_train();
#endif
#if defined(PICO_V78_CONNECTED_A)
    test_connected_clone_sweep();
#endif
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    test_connected_development_shape_rectangle();
    test_connected_development_shape_failure_paths();
    test_connected_development_shape_ramp_triangle();
    test_connected_development_shape_piecewise();
    test_connected_development_shape_grid_with_dormant_anchor();
    test_connected_development_shape_grid_commit_gate();
    test_connected_development_shape_grid_reply_failure();
#endif
    test_connected_development_campaign_us_plan();
    test_connected_development_campaign_us_axes();
    test_connected_development_ram_campaign();
    test_connected_development_no_output_ports();
    test_connected_development_commands();
    test_connected_development_maximum_pattern();
    test_connected_development_pattern_readback();
    test_connected_development_lease_axis();
    test_connected_development_offset();
    test_connected_development_predicate_mode();
    test_connected_development_rule_extended_kinds();
    test_connected_development_rule_readback();
    test_connected_development_response_rule();
    test_connected_development_variable_duty_follow();
    test_connected_development_variable_duty_extend();
    test_connected_development_diagnostics();
#endif
#endif
#if defined(PICO_V63_CONNECTED_A)
    test_connected_a_dac();
#endif
#if defined(PICO_V65_CONNECTED_A)
    test_connected_a_campaign();
#endif
#if defined(PICO_V66_CONNECTED_A)
    test_connected_a_flash_archive();
#endif
#if defined(PICO_V67_CONNECTED_A)
    test_connected_a_pwm_campaign();
    test_connected_b_duty_log();
#if defined(PICO_V68_CONNECTED_A)
    test_connected_a_shape_point();
#endif
#if defined(PICO_V69_CONNECTED_A)
    test_connected_a_point_axis();
#endif
#if defined(PICO_V71_CONNECTED_A)
    test_connected_a_sense_trigger();
#endif
#if defined(PICO_V73_CONNECTED_A)
    test_connected_a_pwm_high_trigger();
#endif
#endif
    test_connected_unwired_guards();
#endif
    test_integrity_boundaries();
#if defined(PICO_V61_CONNECTED_V61_A)
#if defined(PICO_V61_CONNECTED_DUAL_B)
#if defined(PICO_V62_CONNECTED_A)
#if defined(PICO_V63_CONNECTED_A)
#if defined(PICO_V64_CONNECTED_A)
#if defined(PICO_V65_CONNECTED_A)
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    puts("native bridge: 54 scenario groups passed (optional typed shape campaign bridge and "
         "WeAct development modes); 5000 malformed chunks checked");
#else
    puts("native bridge: 50 scenario groups passed (WeAct STM32G474CEU6 development "
         "identity, typed WATCH LINE and microsecond shots, target simulator, loader transport); "
         "5000 malformed chunks checked");
#endif
#elif defined(PICO_V78_CONNECTED_A)
    puts("native bridge: 38 scenario groups passed (V7.8 sweep bridge and earlier modes); "
         "5000 malformed chunks checked");
#elif defined(PICO_V77_CONNECTED_A)
    puts("native bridge: 37 scenario groups passed (V7.7 logged edge shift train and "
         "earlier modes); 5000 malformed chunks checked");
#elif defined(PICO_V76_CONNECTED_A)
    puts("native bridge: 37 scenario groups passed (V7.6 finite edge shift train and "
         "earlier modes); 5000 malformed chunks checked");
#elif defined(PICO_V74_MEASURE)
    puts("native bridge: 36 scenario groups passed (V7.4 clone dual-edge measurement "
         "during active output, PWM-IN trigger, and earlier modes); "
         "5000 malformed chunks checked");
#elif defined(PICO_V74_CONNECTED_A)
    puts("native bridge: 36 scenario groups passed (V7.4 fast PWM-IN high-time trigger, "
         "V7.2 per-attempt SENSE gate, earlier campaign modes and integrity); "
         "5000 malformed chunks checked");
#elif defined(PICO_V73_CONNECTED_A)
    puts("native bridge: 36 scenario groups passed (V7.3 PWM-IN high-time trigger, "
         "V7.2 per-attempt SENSE gate, earlier campaign modes and integrity); "
         "5000 malformed chunks checked");
#elif defined(PICO_V72_CONNECTED_A)
    puts("native bridge: 35 scenario groups passed (V7.2 identity and SENSE trigger, earlier "
         "campaign modes and integrity); 5000 malformed chunks checked");
#elif defined(PICO_V71_CONNECTED_A)
    puts("native bridge: 35 scenario groups passed (V7.1 SENSE trigger, earlier campaign "
         "modes and integrity); 5000 malformed chunks checked");
#elif defined(PICO_V70_CONNECTED_A)
    puts("native bridge: 34 scenario groups passed (V7.0 STOP cancellation, V6.9 indexed "
         "shape sweep, V6.8 campaign shape, baseline sessions/integrity); "
         "5000 malformed chunks checked");
#elif defined(PICO_V69_CONNECTED_A)
    puts("native bridge: 34 scenario groups passed (V6.9 indexed shape sweep, V6.8 campaign "
         "shape, V6.7 PWM campaign and B duty log, baseline sessions/integrity); "
         "5000 malformed chunks checked");
#elif defined(PICO_V68_CONNECTED_A)
    puts("native bridge: 33 scenario groups passed (V6.8 campaign shape, V6.7 PWM campaign "
         "and B duty log, V6.6 flash archive, V6.5 campaign, baseline sessions/integrity); "
         "5000 malformed chunks checked");
#elif defined(PICO_V67_CONNECTED_A)
    puts("native bridge: 32 scenario groups passed (V6.7 PWM campaign and B duty log, V6.6 flash "
         "archive, V6.5 campaign, V6.4 PA4 pulses, V6.3 DAC, V6.2 clone, "
         "baseline sessions/integrity); 5000 malformed chunks checked");
#elif defined(PICO_V66_CONNECTED_A)
    puts("native bridge: 30 scenario groups passed (V6.6 flash archive, V6.5 campaign, "
         "V6.4 PA4 pulses, V6.3 DAC, V6.2 clone, baseline sessions/integrity); "
         "5000 malformed chunks checked");
#else
    puts("native bridge: 29 scenario groups passed (V6.5 on-device campaign control, "
         "V6.4 timed PA4 pulses, V6.3 DAC controls, V6.2 clone, baseline sessions/integrity); "
         "5000 malformed chunks checked");
#endif
#else
    puts("native bridge: 28 scenario groups passed (V6.4 timed PA4 pulses, V6.3 DAC controls, "
         "V6.2 PWM-IN clone, dual B diagnostics, baseline sessions/integrity); "
         "5000 malformed chunks checked");
#endif
#else
    puts("native bridge: 28 scenario groups passed (V6.3 PA4 DAC controls, V6.2 PWM-IN clone, "
         "dual B diagnostics, baseline sessions/integrity); 5000 malformed chunks checked");
#endif
#else
    puts("native bridge: 27 scenario groups passed (V6.2 PWM-IN clone controls, dual B "
         "source lease/identity/DAC S program, typed V2 B diagnostics, Pico probes, "
         "baseline sessions/integrity); 5000 malformed chunks checked");
#endif
#else
    puts("native bridge: 26 scenario groups passed (dual B source lease/identity/DAC S program, "
         "typed V2 B diagnostics, local Pico GPIO/ADC/GP2 high-Z guard, A preset/unwired control, "
         "baseline "
         "sessions/integrity); 5000 malformed chunks checked");
#endif
#else
    puts("native bridge: 19 scenario groups passed (connected A "
         "upload/wired/unwired/preset/abort/lease "
         "plus "
         "baseline CRC/framing, sessions, whitelist, faults, queue, identity and integrity); "
         "5000 malformed chunks checked");
#endif
#else
    puts("native bridge: 10 scenario groups passed (CRC/framing, sessions, whitelist, faults, "
         "queue gaps, full queue request rejection, independent devices, A profile identity, "
         "integrity boundaries, rejected start recovery); 5000 malformed chunks checked");
#endif
    return 0;
}
