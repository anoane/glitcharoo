/* Version 3, both programs: what a program can say about itself.
     INFO?          name, version, the chip's unique ID, the CRC-32 of the program in flash (the
   same as zlib.crc32 of the .bin file that was loaded: board A's dut.bin / dut_bus.bin, the second
   WeAct's tester_app.bin without its last 8 bytes), boots and events counted, the last processor
   fault, unused stack, features CRC?           the CRC again, now (does flash still hold what was
   loaded) TEMP?          the chip's temperature sensor, in tenths of a degree (calibration of the
   factory, DS12288) CNT? · CNT CLR commands, errors, receive errors, the longest pass of the main
   loop with and without a command, the longest millisecond tick: how late the program's own checks
   can be EVT? [first n] · EVT CLR   the event log: boot (with its cause), arm, disarm (cause),
   trip, fault clear, modulation start / end, limits, trip settings, watchdog, hang, reset command,
   processor fault. 64 entries in a part of the RAM that a reset does not clear (checked by a
   checksum; after a power cut it starts again) SELFTEST       delay line, crystal, supply,
   temperature, flash CRC, event log, stack, the program's own checks */
#include "bsp.h"
extern void (*const vectors[])(void);
extern uint32_t _eimage, _enoinit, _estack;

volatile uint32_t cnt_cmd, cnt_err, cnt_unknown, cnt_rxerr, tick_max_cyc;
static uint32_t loop_max_cyc, cmd_max_cyc, crc_boot, img_len;
static const char *fw_name = "?", *fw_feat = "";
static int fw_ver, nv_was_valid;

#define NV_MAGIC 0x45564C33u /* "EVL3" */
#define EVTN 64u
#define TST2 0x32545354u /* the mark mkimage.py puts in a tester program */
typedef struct
{
    uint32_t ms;
    uint16_t boot;
    uint8_t code, arg;
} ev_t;
typedef struct
{
    uint32_t magic, boots, total, crash_exc, crash_pc, crash_lr, crash_cfsr, crash_boot;
    ev_t e[EVTN];
    uint32_t sum;
} nv_t;
__attribute__((section(".noinit"))) static nv_t nv;

static uint32_t nv_sum(void)
{
    const volatile uint32_t *p = (const volatile uint32_t *)&nv;
    uint32_t s = 0x12345678u;
    unsigned i;
    for (i = 0; i < sizeof nv / 4u - 1u; i++)
        s = ((s << 5u) | (s >> 27u)) ^ p[i];
    return s;
}
void evt(int code, int arg)
{
    ev_t *e;
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    e = &nv.e[nv.total % EVTN];
    e->ms = millis();
    e->boot = (uint16_t)nv.boots;
    e->code = (uint8_t)code;
    e->arg = (uint8_t)arg;
    nv.total++;
    nv.sum = nv_sum();
    if (!pm)
        __enable_irq();
}
static uint32_t crc32_mem(const uint8_t *p,
                          uint32_t n) /* zlib's CRC-32, one bit at a time: 25 KB in about 5 ms */
{
    uint32_t c = 0xFFFFFFFFu;
    int k;
    while (n--)
    {
        c ^= *p++;
        for (k = 0; k < 8; k++)
            c = (c >> 1u) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static uint32_t image_len(void)
{
    uint32_t base = (uint32_t)vectors, len = *(volatile const uint32_t *)(base + 0x20u),
             mark = *(volatile const uint32_t *)(base + 0x24u);
    if (mark == TST2 && len > 0x100u && len < 0x40000u)
        return len; /* a tester program: its length as mkimage.py wrote it */
    return (uint32_t)&_eimage - base;
}
static uint32_t stack_free(void)
{
    uint32_t n = 0;
    uintptr_t address = (uintptr_t)&_enoinit;
    uintptr_t limit = (uintptr_t)&_estack;

    if (limit <= address || limit - address > 128u * 1024u || ((address | limit) & 3u) != 0u)
        return 0u;
    while (address < limit && *(const volatile uint32_t *)address == 0x5A5A5A5Au)
    {
        address += sizeof(uint32_t);
        n += 4u;
    }
    return n;
}
void health_boot(const char *fw, int ver, const char *feat)
{
    int cause;
    fw_name = fw;
    fw_ver = ver;
    fw_feat = feat;
    nv_was_valid = nv.magic == NV_MAGIC && nv.sum == nv_sum();
    if (!nv_was_valid)
    {
        memset(&nv, 0, sizeof nv);
        nv.magic = NV_MAGIC;
    }
    nv.boots++;
    cause = eq(rst_name, "PIN") ? 1 : eq(rst_name, "IWDG") ? 2 : eq(rst_name, "SW") ? 3 : 0;
    evt(EV_BOOT, cause);
    img_len = image_len();
    crc_boot = crc32_mem((const uint8_t *)vectors, img_len);
}
void health_pass(uint32_t cyc, int had_cmd)
{
    if (had_cmd)
    {
        if (cyc > cmd_max_cyc)
            cmd_max_cyc = cyc;
    }
    else if (cyc > loop_max_cyc)
        loop_max_cyc = cyc;
}
#define TS_CAL1                                                                                    \
    (*(const volatile uint16_t *)0x1FFF75A8u) /* reading at 30 C, VDDA = 3.0 V (DS12288) */
#define TS_CAL2 (*(const volatile uint16_t *)0x1FFF75CAu) /* reading at 130 C */
int temp_c10(void)
{
    uint32_t vdda = adc_vdda_mv(), s = 0;
    uint32_t code;
    int32_t raw, c1, c2;
    int i;
    if (vdda == 0u || !adc_conv_checked(ADC1, 16, 6, &code))
        return -9999;
    for (i = 0; i < 8; i++)
    {
        if (!adc_conv_checked(ADC1, 16, 6, &code))
            return -9999;
        s += code;
    }
    raw =
        (int32_t)udiv64((uint64_t)s * vdda + 12000u, 3000u * 8u); /* as the calibration: at 3.0 V */
    c1 = TS_CAL1;
    c2 = TS_CAL2;
    if (c2 <= c1)
        return -9999;
    return 300 + (raw - c1) * 1000 / (c2 - c1);
}
static uint32_t ns_of(uint32_t cyc)
{
    return (uint32_t)udiv64((uint64_t)cyc * 1000u, 170u);
}
__attribute__((weak)) int selftest_board(void)
{
    return 0;
}
__attribute__((weak)) void fault_safe(void)
{
}

/* Called by Default_Handler (startup.c) with the stacked frame: r0 r1 r2 r3 r12 lr pc xpsr */
__attribute__((used, noinline)) void fault_c(const uint32_t *frame)
{
    uint32_t ipsr;
    fault_safe();
    ipsr = __get_IPSR();
    nv.crash_exc = ipsr;
    nv.crash_pc = frame[6];
    nv.crash_lr = frame[5];
    nv.crash_cfsr = SCB->CFSR;
    nv.crash_boot = nv.boots;
    evt(EV_CRASH, (int)(ipsr & 0xFFu));
#ifdef FAULT_RESET
    *(volatile uint32_t *)0x20000004u =
        0xFA17FA17u; /* the tester's ID? says crash=1 after the restart */
#endif
    NVIC_SystemReset();
    for (;;)
    {
    }
}

int health_cmd(char **a, int n)
{
    int32_t x, y;
    if (eq(a[0], "INFO?"))
    {
        const volatile uint32_t *uid = (const volatile uint32_t *)UID_BASE;
        ok();
        kvs("fw", fw_name);
        kv("ver", fw_ver);
        put(" uid=");
        put_hex(uid[2]);
        put_hex(uid[1]);
        put_hex(uid[0]);
        kv("flash_kb", *(const volatile uint16_t *)FLASHSIZE_BASE);
        kvu("image", img_len);
        put(" crc=");
        put_hex(crc_boot);
        kvu("boots", nv.boots);
        kvu("events", nv.total);
        kv("evt_kept", nv_was_valid);
        kvu("crash_exc", nv.crash_exc);
        put(" crash_pc=");
        put_hex(nv.crash_pc);
        kvu("crash_boot", nv.crash_boot);
        kvu("stack_free", stack_free());
        kvs("feat", fw_feat);
        done();
        return 1;
    }
    if (eq(a[0], "CRC?"))
    {
        uint32_t c = crc32_mem((const uint8_t *)vectors, img_len);
        ok();
        put(" crc=");
        put_hex(c);
        kvu("len", img_len);
        kv("same", c == crc_boot);
        done();
        return 1;
    }
    if (eq(a[0], "TEMP?"))
    {
        int t;
        if (log_busy())
        {
            err("busy");
            return 1;
        }
        t = temp_c10();
        if (t == -9999)
        {
            err("adc");
            return 1;
        }
        ok();
        kv("temp_c10", t);
        kvu("vdda", adc_vdda_last());
        done();
        return 1;
    }
    if (eq(a[0], "CNT?"))
    {
        ok();
        kvu("up", millis());
        kvu("cmds", cnt_cmd);
        kvu("errs", cnt_err);
        kvu("unknown", cnt_unknown);
        kvu("rx_err", cnt_rxerr);
        kvu("loop_max_ns", ns_of(loop_max_cyc));
        kvu("cmd_max_us", ns_of(cmd_max_cyc) / 1000u);
        kvu("tick_max_ns", ns_of(tick_max_cyc));
        done();
        return 1;
    }
    if (eq(a[0], "CNT") && n == 2 && eq(a[1], "CLR"))
    {
        cnt_cmd = cnt_err = cnt_unknown = cnt_rxerr = 0;
        loop_max_cyc = cmd_max_cyc = 0;
        tick_max_cyc = 0;
        ok();
        kv("cnt", 0);
        done();
        return 1;
    }
    if (eq(a[0], "EVT?"))
    {
        uint32_t kept = nv.total < EVTN ? nv.total : EVTN, first = nv.total - kept, cnt = 8;
        uint32_t i;
        if (n == 3)
        {
            if (!to_int(a[1], &x) || !to_int(a[2], &y) || x < 0 || y < 1 || y > 8)
            {
                err("syntax");
                return 1;
            }
            first = (uint32_t)x;
            cnt = (uint32_t)y;
        }
        else if (n != 1)
        {
            err("syntax");
            return 1;
        }
        if (first < nv.total - kept)
            first = nv.total - kept;
        ok();
        kvu("total", nv.total);
        kvu("kept", kept);
        kvu("boots", nv.boots);
        kvu("first", first);
        put(" d=");
        for (i = 0; i < cnt && first + i < nv.total; i++)
        {
            const ev_t *e = &nv.e[(first + i) % EVTN];
            if (i)
                put(",");
            put_int((int32_t)e->boot);
            put(":");
            put_int((int32_t)e->ms);
            put(":");
            put_int(e->code);
            put(":");
            put_int(e->arg);
        }
        done();
        return 1;
    }
    if (eq(a[0], "EVT") && n == 2 && eq(a[1], "CLR"))
    {
        uint32_t boots = nv.boots;
        memset(&nv, 0, sizeof nv);
        nv.magic = NV_MAGIC;
        nv.boots = boots;
        nv.sum = nv_sum();
        ok();
        kv("total", 0);
        done();
        return 1;
    }
    if (eq(a[0], "SELFTEST"))
    {
        uint32_t vdda, sf, fails;
        int t, b, crc_ok, evt_ok;
        if (log_busy())
        {
            err("busy");
            return 1;
        }
        vdda = adc_vdda_mv();
        sf = stack_free();
        fails = 0;
        t = temp_c10();
        b = selftest_board();
        crc_ok = crc32_mem((const uint8_t *)vectors, img_len) == crc_boot;
        evt_ok = nv.magic == NV_MAGIC && nv.sum == nv_sum();
        if (!hrpwm_dll)
            fails |= 1u;
        if (!eq(clk_name, "HSE"))
            fails |= 2u;
        if (vdda < 3100u || vdda > 3500u)
            fails |= 4u;
        if (t < -200 || t > 850)
            fails |= 8u;
        if (!crc_ok)
            fails |= 16u;
        if (!evt_ok)
            fails |= 32u;
        if (sf < 1024u)
            fails |= 64u;
        if (b)
            fails |= 128u;
        ok();
        kv("pass", fails == 0);
        kvu("fails", fails);
        kv("dll", hrpwm_dll);
        kvs("clk", clk_name);
        kvu("vdda", vdda);
        kv("temp_c10", t);
        kv("crc_ok", crc_ok);
        kv("evt_ok", evt_ok);
        kvu("stack_free", sf);
        kv("board", b);
        done();
        return 1;
    }
    return 0;
}
