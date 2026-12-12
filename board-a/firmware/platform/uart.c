#include "bsp.h"
#include "parse_i32.h"
#ifndef BAUD
#define BAUD 115200u /* the bench builds (dut_bus, tester) are made with -DBAUD=921600 */
#endif
const uint32_t uart_boot_baud = BAUD;
static volatile char rx[256];
static volatile uint8_t rx_w;
static volatile uint8_t rx_r;
static volatile uint8_t rx_poisoned;
static volatile uint8_t rx_drop_until_newline;
static char line[128];
static int ll;
static int line_bad;
static int line_cr_pending;

void USART3_IRQHandler(void)
{
    uint32_t isr = USART3->ISR;
    uint8_t received;
    uint8_t next;

    if ((isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE)) != 0u)
    {
        USART3->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
        ++cnt_rxerr;
        rx_poisoned = 1u;
        rx_drop_until_newline = 1u;
    }
    if ((isr & USART_ISR_RXNE) == 0u)
        return;
    received = (uint8_t)USART3->RDR;
    if (rx_drop_until_newline != 0u)
    {
        if (received == (uint8_t)'\n')
            rx_drop_until_newline = 0u;
        return;
    }
    next = (uint8_t)(rx_w + 1u);
    if (next == rx_r)
    {
        /* Reserve one ring slot so full and empty are never ambiguous.
           Every queued prefix is invalidated before the parser can use it. */
        ++cnt_rxerr;
        rx_poisoned = 1u;
        rx_drop_until_newline = received == (uint8_t)'\n' ? 0u : 1u;
        return;
    }
    rx[rx_w] = (char)received;
    rx_w = next;
}
void uart_init(void)
{
    rx_w = 0u;
    rx_r = 0u;
    rx_poisoned = 0u;
    rx_drop_until_newline = 0u;
    ll = 0;
    line_bad = 0;
    line_cr_pending = 0;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART3EN;
#ifdef UART_ON_BUS /* board A without test points: the serial link runs on the two bus probe leads \
                    */
    pin_mode(GPIOB, 10, 2, 7);
    pin_mode(GPIOB, 11, 2, 7);
    pin_pull(GPIOB, 11,
             1); /* PB10 = TX, on the SCL lead; PB11 = RX, behind RI2 from the SDA lead */
#else
    pin_mode(GPIOC, 10, 2, 7);
    pin_mode(GPIOC, 11, 2, 7);
    pin_pull(GPIOC, 11, 1);
#endif
    USART3->BRR = (HCLK_HZ + BAUD / 2u) / BAUD;
    USART3->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    NVIC_EnableIRQ(USART3_IRQn);
}
int uart_baud(uint32_t baud) /* after the answer has left: the new speed until the next reset */
{
    if (baud < 9600u || baud > 4000000u)
        return 0;
    while (!(USART3->ISR & USART_ISR_TC))
    {
    }
    USART3->CR1 &= ~USART_CR1_UE;
    USART3->BRR = (HCLK_HZ + baud / 2u) / baud;
    USART3->CR1 |= USART_CR1_UE;
    return 1;
}
static void uart_discard_poisoned(void)
{
    uint32_t previous_irq_mask = __get_PRIMASK();

    /* This branch runs only after a receive error. Preserve a new error
       raised by USART3 while resetting the buffered prefix. */
    __disable_irq();
    if (rx_poisoned != 0u)
    {
        rx_r = rx_w;
        rx_poisoned = 0u;
        ll = 0;
        line_bad = 0;
        line_cr_pending = 0;
    }
    if (previous_irq_mask == 0u)
        __enable_irq();
}

static void uart_note_line_error(void)
{
    uint32_t previous_irq_mask = __get_PRIMASK();

    __disable_irq();
    ++cnt_rxerr;
    if (previous_irq_mask == 0u)
        __enable_irq();
}

int uart_line(char *buf, int max)
{
    char received;
    int index;
    int length;

    if (buf == NULL || max < 2)
        return 0;
    for (;;)
    {
        if (rx_poisoned != 0u)
        {
            uart_discard_poisoned();
            continue;
        }
        if (rx_r == rx_w)
            return 0;
        received = rx[rx_r++];
        if (received == '\r')
        {
            if (line_bad == 0)
            {
                if (line_cr_pending != 0)
                {
                    uart_note_line_error();
                    line_bad = 1;
                    line_cr_pending = 0;
                }
                else
                    line_cr_pending = 1;
            }
            continue;
        }
        if (received == '\n')
        {
            line_cr_pending = 0;
            if (rx_poisoned != 0u)
            {
                uart_discard_poisoned();
                continue;
            }
            if (line_bad != 0 || ll == 0)
            {
                ll = 0;
                line_bad = 0;
                continue;
            }
            if (ll >= max)
            {
                uart_note_line_error();
                ll = 0;
                continue;
            }
            length = ll;
            for (index = 0; index < length; ++index)
                buf[index] = line[index];
            buf[length] = '\0';
            ll = 0;
            return 1;
        }
        if (line_cr_pending != 0)
        {
            if (line_bad == 0)
                uart_note_line_error();
            line_bad = 1;
            line_cr_pending = 0;
            continue;
        }
        if (received < ' ' || received > '~')
        {
            if (line_bad == 0)
                uart_note_line_error();
            line_bad = 1;
            continue;
        }
        if (line_bad != 0)
            continue;
        if (ll >= (int)sizeof line - 1)
        {
            uart_note_line_error();
            ll = 0;
            line_bad = 1;
            continue;
        }
        line[ll++] = received;
    }
}
__attribute__((weak)) void uart_idle(void)
{
}
static void putc_(char c)
{
    while (!(USART3->ISR & USART_ISR_TXE))
        uart_idle();
    USART3->TDR = (uint8_t)c;
}
void put(const char *s)
{
    while (*s)
        putc_(*s++);
}
void put_int(int32_t v)
{
    char b[12];
    int i = 0;
    uint32_t u = v < 0 ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
    if (v < 0)
        putc_('-');
    do
    {
        b[i++] = (char)('0' + u % 10);
        u /= 10;
    } while (u);
    while (i)
        putc_(b[--i]);
}
void kv(const char *k, int32_t v)
{
    putc_(' ');
    put(k);
    putc_('=');
    put_int(v);
}
void kvs(const char *k, const char *v)
{
    putc_(' ');
    put(k);
    putc_('=');
    put(v);
}
void ok(void)
{
    put("OK");
}
void done(void)
{
    putc_('\n');
}
void err(const char *code)
{
    cnt_err++;
    if (eq(code, "unknown"))
        cnt_unknown++;
    put("ERR ");
    put(code);
    putc_('\n');
}
int tokens(char *s, char **tok, int max)
{
    int n = 0;
    while (*s && n < max)
    {
        while (*s == ' ')
            s++;
        if (!*s)
            break;
        tok[n++] = s;
        while (*s && *s != ' ')
            s++;
        if (*s)
            *s++ = 0;
    }
    return n;
}
int to_int(const char *s, int32_t *out)
{
    return parse_i32_decimal(s, out);
}
int eq(const char *a, const char *b)
{
    while (*a && *a == *b)
    {
        a++;
        b++;
    }
    return *a == *b;
}
void kvu(const char *k, uint32_t v)
{
    kv(k, v > 0x7FFFFFFFu ? 0x7FFFFFFF : (int32_t)v);
}
void kvu32(const char *k, uint32_t v)
{
    char digits[10];
    int count = 0;

    do
    {
        digits[count++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0u);
    putc_(' ');
    put(k);
    putc_('=');
    while (count != 0)
        putc_(digits[--count]);
}
void put_hex(uint32_t v)
{
    char b[9];
    int i;
    for (i = 0; i < 8; i++)
        b[i] = "0123456789ABCDEF"[(v >> (28u - 4u * (uint32_t)i)) & 15u];
    b[8] = 0;
    put(b);
}
int hex_arg(const char *s, uint32_t *out)
{
    uint32_t v = 0;
    int n = 0;
    for (; *s; s++, n++)
    {
        int h = (*s >= '0' && *s <= '9')   ? *s - '0'
                : (*s >= 'a' && *s <= 'f') ? *s - 'a' + 10
                : (*s >= 'A' && *s <= 'F') ? *s - 'A' + 10
                                           : -1;
        if (h < 0 || n >= 8)
            return 0;
        v = (v << 4u) | (uint32_t)h;
    }
    *out = v;
    return n > 0;
}
void tx_flush(void)
{
    while (!(USART3->ISR & USART_ISR_TC))
    {
    }
}
/* RD addr [n], BAUD n: the same in both programs. 1 when the line was one of them. */
int common_cmd(char **a, int n)
{
    uint32_t u;
    int32_t x;
    if (eq(a[0], "RD") && n >= 2 && hex_arg(a[1], &u))
    {
        int32_t i;

        x = 1;
        if (n > 2 && (!to_int(a[2], &x) || x < 1 || x > 8))
        {
            err("range");
            return 1;
        }
        ok();
        put(" v=");
        for (i = 0; i < x; i++)
        {
            if (i)
                put(",");
            put("x");
            put_hex(*(volatile uint32_t *)((u & ~3u) + 4u * (uint32_t)i));
        }
        done();
        return 1;
    }
    if (eq(a[0], "BAUD") && n == 2 && to_int(a[1], &x))
    {
        if (x < 9600 || x > 4000000)
        {
            err("range");
            return 1;
        }
        ok();
        kv("baud", x);
        done();
        uart_baud((uint32_t)x);
        return 1;
    }
    return 0;
}
