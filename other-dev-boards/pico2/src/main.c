#include "bridge.h"
#if defined(PICO_V61_CONNECTED_DUAL_B)
#include "pico_ops.h"
#include "pico/bootrom.h"
#endif
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "pico/rand.h"
#include "hardware/uart.h"
#include "hardware/irq.h"
#include "hardware/watchdog.h"
#include "tusb.h"
#include <stdio.h>
#include <string.h>

#define UART_BUFFER_SIZE 4096u
#define A_TX_PIN 0u
#define A_RX_PIN 1u
#define B_TX_PIN 4u
#define B_RX_PIN 5u
#if defined(PICO_V61_CONNECTED_LEGACY_A) || defined(PICO_V61_CONNECTED_V61_A)
#define A_BAUD 921600u
#else
#define A_BAUD 115200u
#endif
#define B_BAUD 921600u
#define WATCHDOG_MS 2000u
/* One core owns the protocol. IRQ handlers only append bytes; no allocation,
   USB, JSON parsing, or UART transmission occurs in an interrupt. */
struct uart_buffer
{
    volatile uint32_t head, tail;
    volatile bool fault;
    uint8_t data[UART_BUFFER_SIZE];
};
static struct uart_buffer rx[2];
static struct bridge transport;
static size_t usb_offset;
#if defined(PICO_V61_CONNECTED_DUAL_B)
static volatile bool bootloader_requested;
void tud_cdc_line_coding_cb(uint8_t interface, cdc_line_coding_t const *coding)
{
    if (interface == 0u && coding != NULL && coding->bit_rate == 1200u)
    {
        bootloader_requested = true;
    }
}
#endif
static uart_inst_t *uart_instance(unsigned i)
{
    return i ? uart1 : uart0;
}
static void uart_rx(unsigned i)
{
    uart_inst_t *u = uart_instance(i);
    struct uart_buffer *r = &rx[i];
    while (uart_is_readable(u))
    {
        uint32_t dr = uart_get_hw(u)->dr;
        if (dr & 0x0f00u)
        {
            r->fault = true;
        }
        uint32_t next = (r->head + 1u) % UART_BUFFER_SIZE;
        if (next == r->tail)
        {
            r->fault = true;
        }
        else
        {
            r->data[r->head] = (uint8_t)dr;
            __compiler_memory_barrier();
            r->head = next;
        }
    }
}
static void uart0_rx(void)
{
    uart_rx(0);
}
static void uart1_rx(void)
{
    uart_rx(1);
}
static void uart_send(void *context, unsigned device, const char *s, size_t n)
{
    (void)context;
    uart_write_blocking(uart_instance(device), (const uint8_t *)s, n);
}
static void setup_uart(unsigned i, unsigned tx_pin, unsigned rx_pin, unsigned baud)
{
    uart_inst_t *u = uart_instance(i);
    uart_init(u, baud);
    gpio_set_function(tx_pin, GPIO_FUNC_UART);
    gpio_set_function(rx_pin, GPIO_FUNC_UART);
    gpio_disable_pulls(rx_pin);
    uart_set_hw_flow(u, false, false);
    uart_set_format(u, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(u, true);
    unsigned irq = i ? UART1_IRQ : UART0_IRQ;
    irq_set_exclusive_handler(irq, i ? uart1_rx : uart0_rx);
    irq_set_enabled(irq, true);
    uart_set_irq_enables(u, true, false);
}
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
static bool development_local_dispatch(void *context, unsigned action, uint32_t a, uint32_t b,
                                       char *answer, size_t capacity)
{
    if (action == BRIDGE_LOCAL_B_BAUD)
    {
        uint32_t actual;
        int written;
        if (a != 115200u && a != 921600u)
        {
            return false;
        }
        uart_set_irq_enables(uart1, false, false);
        actual = uart_set_baudrate(uart1, a);
        rx[1].tail = rx[1].head;
        rx[1].fault = false;
        uart_set_irq_enables(uart1, true, false);
        written = snprintf(answer, capacity, "{\"ok\":true,\"baud\":%u}", (unsigned)actual);
        return actual != 0u && written >= 0 && (size_t)written < capacity;
    }
    return pico_ops_dispatch(context, action, a, b, answer, capacity);
}
#endif
int main(void)
{
    /* Rig W uses Board B as the PWM IN source. GP2 remains high impedance. */
    setup_uart(0, A_TX_PIN, A_RX_PIN, A_BAUD);
    setup_uart(1, B_TX_PIN, B_RX_PIN, B_BAUD);
#if defined(PICO_V61_CONNECTED_DUAL_B)
    pico_ops_init();
#endif
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);
    uint64_t boot = 0;
    for (unsigned i = 0; i < 8; ++i)
    {
        boot = (boot << 8u) | id.id[i];
    }
    /* Boot token is an epoch identifier, not cryptographic identity. Include
       reset scratch counter maintained by watchdog, and current startup time. */
    uint32_t epoch = watchdog_hw->scratch[0] + 1u;
    watchdog_hw->scratch[0] = epoch;
    boot ^= ((uint64_t)epoch << 32u) ^ time_us_64() ^ get_rand_64();
    bridge_init(&transport, boot, time_us_64(), uart_send, NULL);
#if defined(PICO_V61_CONNECTED_DUAL_B)
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    bridge_set_local(&transport, development_local_dispatch, NULL);
#else
    bridge_set_local(&transport, pico_ops_dispatch, NULL);
#endif
#endif
    tusb_init();
    watchdog_enable(WATCHDOG_MS, true);
    for (;;)
    {
        tud_task();
#if defined(PICO_V61_CONNECTED_DUAL_B)
        pico_ops_poll();
#endif
        uint64_t now = time_us_64();
#if defined(PICO_V61_CONNECTED_DUAL_B)
        if (bootloader_requested)
        {
            /* A 1200-baud USB touch is the unattended recovery path. Stop
               managed A/B outputs before entering the ROM USB bootloader. */
            bridge_connect(&transport, false, now);
            sleep_ms(25);
            reset_usb_boot(0u, 0u);
        }
#endif
        bool connected = tud_cdc_connected();
        if (transport.connected && !connected)
        {
            usb_offset = 0;
        }
        bridge_connect(&transport, connected, now);
        uint8_t bytes[128];
        if (connected)
        {
            uint32_t count = tud_cdc_read(bytes, sizeof bytes);
            if (count)
            {
                bridge_usb_feed(&transport, bytes, count, now);
            }
        }
        for (unsigned i = 0; i < 2; ++i)
        {
            struct uart_buffer *r = &rx[i];
            if (r->fault)
            {
                uint32_t saved = save_and_disable_interrupts();
                r->fault = false;
                r->tail = r->head;
                restore_interrupts(saved);
                bridge_uart_error(&transport, i, now);
            }
            size_t n = 0;
            while (n < sizeof bytes && r->tail != r->head)
            {
                bytes[n++] = r->data[r->tail];
                __compiler_memory_barrier();
                r->tail = (r->tail + 1u) % UART_BUFFER_SIZE;
            }
            if (n)
            {
                bridge_uart_feed(&transport, i, bytes, n, now);
            }
        }
        bridge_tick(&transport, now);
        const struct bridge_packet *packet = bridge_peek(&transport);
        if (connected && packet)
        {
            uint32_t available = tud_cdc_write_available();
            if (available)
            {
                size_t n = packet->size - usb_offset;
                if (n > available)
                {
                    n = available;
                }
                usb_offset += tud_cdc_write(packet->bytes + usb_offset, (uint32_t)n);
                tud_cdc_write_flush();
                if (usb_offset == packet->size)
                {
                    bridge_pop(&transport);
                    usb_offset = 0;
                }
            }
        }
        watchdog_update();
        tight_loop_contents();
    }
}
