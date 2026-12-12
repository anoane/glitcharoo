/* Version 3: LOG, a record of one quantity at fixed intervals, in RAM (the edge timer's second
   ring, 16384 entries of 16 bits), read back with LDUMP. It runs in the background: the main loop
   keeps answering, and on board A its protections keep running. LOG ADC ch every_ms n [m]      the
   mean of m conversions (1..256, default 16) of a channel, as 0..65535 of the supply LOG CMP
   every_ms n             the compare value in the register (what the PWM really used), from the 1
   ms tick LOG DUTY src sel every_ms n    the duty of src in back-to-back windows of every_ms, as
   0..65535 (the meter's counters) LOG STOP · LOG? · LDUMP off n (n <= 24, 4 hex digits each) An ADC
   value v is the voltage v / 65535 x vdda (LOG? gives vdda): with "nominal_ref_v" = vdda / 1000 it
   is the raw_u16 of the receive-only recorder of the v5.1 tools (evidence/capture.py). */
#include "bsp.h"

enum
{
    L_NONE,
    L_ADC,
    L_CMP,
    L_DUTY
};
static const char *const KIND[] = {"NONE", "ADC", "CMP", "DUTY"};
static struct
{
    volatile int on, kind;
    ADC_TypeDef *adc;
    int ch, m, comp;
    uint32_t every_ms, every_cyc, next, n, tick_ms, vdda, ovr, first_ms, adc_error;
    int32_t mod_ms;
    volatile uint32_t got;
    uint32_t c_prev, g_prev, e_prev;
    const log_hooks_t *h;
} L;

int log_busy(void)
{
    return L.on && (L.kind == L_ADC || L.kind == L_DUTY);
}

static void finish(void)
{
    int k = L.kind;
    L.on = 0;
    if (k == L_DUTY)
        meter_close();
    if (k == L_DUTY && L.h && L.h->after)
        L.h->after();
}
static void put_v(uint32_t v)
{
    uint16_t *b = inst_buf16();
    if (L.got >= L.n)
        return;
    if (L.got == 0)
    {
        L.first_ms = millis();
        L.mod_ms = pwm.mod ? (int32_t)(L.first_ms - pwm.mt0) : -1;
    }
    b[L.got] = (uint16_t)(v > 65535u ? 65535u : v);
    L.got++;
    if (L.got >= L.n)
        finish();
}
void log_tick(uint32_t cmp_now) /* the 1 ms tick, after the PWM's own update */
{
    if (!L.on || L.kind != L_CMP)
        return;
    if (++L.tick_ms < L.every_ms)
        return;
    L.tick_ms = 0;
    put_v(cmp_now);
}
void log_poll(void)
{
    uint32_t now;
    if (!L.on || L.kind == L_CMP)
        return;
    now = DWT->CYCCNT;
    if ((int32_t)(now - L.next) < 0)
        return;
    if ((int32_t)(now - L.next) > (int32_t)L.every_cyc)
        L.ovr++; /* a whole interval late: the main loop was held up */
    L.next += L.every_cyc;
    if (L.kind == L_ADC)
    {
        uint32_t s = 0;
        uint32_t code;
        int i;
        if (!adc_conv_checked(L.adc, L.ch, 3, &code))
        {
            L.adc_error = 1u;
            finish();
            return;
        }
        for (i = 0; i < L.m; i++)
        {
            if (!adc_conv_checked(L.adc, L.ch, 3, &code))
            {
                L.adc_error = 1u;
                finish();
                return;
            }
            s += code;
        }
        put_v((uint32_t)udiv64((uint64_t)s * 65535u + (uint32_t)L.m * 4095u / 2u,
                               (uint32_t)L.m * 4095u));
    }
    else
    {
        uint32_t c, g, e;
        uint32_t dc, dg, de, v;
        meter_read(&c, &g, &e);
        dc = c - L.c_prev;
        dg = g - L.g_prev;
        de = e - L.e_prev;
        L.c_prev = c;
        L.g_prev = g;
        L.e_prev = e;
        v = de ? (uint32_t)udiv64((uint64_t)dg * 65535u + dc / 2u, dc)
               : (comp_out(L.comp) ? 65535u : 0u);
        put_v(v);
    }
}
static void status(void)
{
    ok();
    kv("on", L.on);
    kvs("kind", KIND[L.kind]);
    kvu("every", L.every_ms);
    kvu("n", L.n);
    kvu("got", L.got);
    kv("m", L.m);
    kvu("vdda", L.vdda);
    kvu("ovr", L.ovr);
    kvu("adc_error", L.adc_error);
    kv("mod_ms", L.mod_ms);
    kvu("first_ms", L.first_ms);
    done();
}
int log_cmd(char **a, int n, const log_hooks_t *h)
{
    int32_t x, y, z;
    int kind = 0, m = 16, comp = 0, ch = 0;
    ADC_TypeDef *adc = 0;
    uint32_t every, cnt;
    if (eq(a[0], "LOG?"))
    {
        status();
        return 1;
    }
    if (eq(a[0], "LDUMP"))
    {
        uint16_t *b;
        char d[5];
        int32_t i;
        int k;
        if (n != 3 || !to_int(a[1], &x) || !to_int(a[2], &y) || x < 0 || y < 1 || y > 24)
        {
            err("syntax");
            return 1;
        }
        b = inst_buf16();
        d[4] = 0;
        ok();
        put(" d=");
        for (i = 0; i < y; i++)
        {
            uint32_t v = (uint32_t)(x + i) < L.got ? b[x + i] : 0u;
            for (k = 0; k < 4; k++)
                d[k] = "0123456789ABCDEF"[(v >> (12u - 4u * (uint32_t)k)) & 15u];
            put(d);
        }
        done();
        return 1;
    }
    if (!eq(a[0], "LOG"))
        return 0;
    if (n == 2 && eq(a[1], "STOP"))
    {
        if (L.on)
            finish();
        ok();
        kvu("got", L.got);
        done();
        return 1;
    }
    if (L.on)
    {
        err("busy");
        return 1;
    }
    if (cap.on)
    {
        err("state");
        return 1;
    } /* the record lives in the edge timer's ring */
    if (n >= 5 && eq(a[1], "ADC"))
    {
        if (!h->adc_ch(a[2], &adc, &ch) || !to_int(a[3], &x) || !to_int(a[4], &y) ||
            (n > 5 && (!to_int(a[5], &z) || z < 1 || z > 256)))
        {
            err("syntax");
            return 1;
        }
        if (n > 5)
            m = (int)z;
        kind = L_ADC;
    }
    else if (n == 4 && eq(a[1], "CMP"))
    {
        if (!to_int(a[2], &x) || !to_int(a[3], &y))
        {
            err("syntax");
            return 1;
        }
        kind = L_CMP;
    }
    else if (n == 6 && eq(a[1], "DUTY"))
    {
        comp = h->comp_of(a[2]);
        if (comp < 1 || !to_int(a[3], &z) || !sel_ok(z) || !to_int(a[4], &x) || !to_int(a[5], &y))
        {
            err("syntax");
            return 1;
        }
        kind = L_DUTY;
    }
    else
    {
        err("syntax");
        return 1;
    }
    if (x < 1 || x > 10000 || y < 1 || (uint32_t)y > LOG_MAX)
    {
        err("range");
        return 1;
    }
    every = (uint32_t)x;
    cnt = (uint32_t)y;
    L.h = h;
    L.kind = kind;
    L.adc = adc;
    L.ch = ch;
    L.m = m;
    L.comp = comp;
    L.every_ms = every;
    L.every_cyc = every * (HCLK_HZ / 1000u);
    L.n = cnt;
    L.got = 0;
    L.ovr = 0;
    L.adc_error = 0u;
    L.tick_ms = 0;
    L.mod_ms = -1;
    L.first_ms = 0;
    L.vdda = adc_vdda_mv();
    if (L.vdda == 0u)
    {
        L.adc_error = 1u;
        err("adc");
        return 1;
    }
    if (kind == L_DUTY)
    {
        meter_open(comp, z);
        meter_read(&L.c_prev, &L.g_prev, &L.e_prev);
    }
    L.next = DWT->CYCCNT + L.every_cyc;
    evt(EV_LOG, kind);
    L.on = 1;
    ok();
    kvs("log", KIND[kind]);
    kvu("n", cnt);
    kvu("every", every);
    kvu("vdda", L.vdda);
    done();
    return 1;
}
