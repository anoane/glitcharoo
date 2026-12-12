/* Explicitly synthetic transport fixture through the real compiled bridge core. */
#include "bridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct bridge b;
static void send_cb(void *ctx, unsigned dev, const char *s, size_t n)
{
    (void)ctx;
    (void)dev;
    (void)s;
    (void)n;
}
static void request(uint32_t session, uint32_t seq, const char *json, uint64_t now)
{
    uint8_t packet[BRIDGE_FRAME_MAX];
    size_t n = bridge_encode(packet, sizeof packet, 1, session, seq, json);
    assert(n);
    bridge_usb_feed(&b, packet, n, now);
}
static void drain(void)
{
    const struct bridge_packet *p;
    while ((p = bridge_peek(&b)) != NULL)
    {
        assert(fwrite(p->bytes, 1, p->size, stdout) == p->size);
        bridge_pop(&b);
    }
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *source = fopen(argv[1], "r");
    assert(source);
    bridge_init(&b, 61, 0, send_cb, NULL);
    bridge_connect(&b, true, 0);
    request(0, 0, "{\"op\":\"hello\"}", 10);
    drain();
    request(101, 0, "{\"op\":\"open\",\"device\":\"B\"}", 20);
    char line[BRIDGE_LINE_MAX + 1];
    assert(fgets(line, sizeof line, source));
    bridge_uart_feed(&b, 1, (uint8_t *)line, strlen(line), 30);
    assert(b.devices[1].verified);
    drain();
    request(101, 1, "{\"op\":\"start\",\"mode\":\"finite\",\"frames\":4,\"duration_ms\":1000}", 40);
    uint64_t now = 50;
    while (fgets(line, sizeof line, source))
    {
        bridge_uart_feed(&b, 1, (uint8_t *)line, strlen(line), now);
        drain();
        now += 1000;
    }
    fclose(source);
    assert(!b.devices[1].running);
    assert(!b.uart_crc_errors);
    assert(!b.dropped_packets);
    return 0;
}
