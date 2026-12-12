#include "bsp.h"
#define TA (HRTIM1->sTimerxRegs[0])
hrpwm_t pwm = { 8059, 4030, 96, 0xFFFF, 0, -1, 0, 0, 0, 1, 0, 0, 0, 0, 4030, 0 };
static int has_out2;
int hrpwm_dll;
#define M_OFF SH_NONE
static uint16_t tab[256];                                       /* version 3: TAB, compare values of one cycle */
static uint32_t tab_n;

static void apply_level(void)
{
    /* set and reset sources are preloaded: the change lands on a period boundary, without a short pulse */
    if (pwm.level == 1)      { TA.RSTx1R = 0;                 TA.SETx1R = HRTIM_SET1R_PER; }
    else if (pwm.level == 0) { TA.SETx1R = 0;                 TA.RSTx1R = HRTIM_RST1R_CMP1 | HRTIM_RST1R_PER; }
    else                     { TA.SETx1R = HRTIM_SET1R_PER;   TA.RSTx1R = HRTIM_RST1R_CMP1; }
}
int hrpwm_init(int with_out2)
{
    int locked = 0;
    uint32_t i;
    has_out2 = with_out2;
    RCC->APB2ENR |= RCC_APB2ENR_HRTIM1EN; (void)RCC->APB2ENR;
    HRTIM1->sCommonRegs.DLLCR = HRTIM_DLLCR_CALRTE_1 | HRTIM_DLLCR_CALRTE_0 | HRTIM_DLLCR_CALEN;   /* periodic calibration */
    for (i = 0; i < 2000000u; i++) if (HRTIM1->sCommonRegs.ISR & HRTIM_ISR_DLLRDY) { locked = 1; break; }
    hrpwm_dll = locked;
    TA.TIMxCR = HRTIM_TIMCR_CONT;                                /* prescaler field 0: 184 ps steps */
    TA.PERxR = pwm.per; TA.CMP1xR = pwm.cmp;
    TA.SETx1R = HRTIM_SET1R_PER; TA.RSTx1R = HRTIM_RST1R_CMP1;
    TA.SETx2R = 0; TA.RSTx2R = 0;
    /* fault state "inactive" for both; output 2 active low, so that inactive, idle and fault all mean PA9 high */
    TA.OUTxR = HRTIM_OUTR_FAULT1_1 | (with_out2 ? (HRTIM_OUTR_POL2 | HRTIM_OUTR_FAULT2_1) : 0);
    TA.TIMxCR |= HRTIM_TIMCR_PREEN | HRTIM_TIMCR_TRSTU;          /* preload last, update at each period */
#if defined(FI_CLONE_SYNC_PROFILE)
    /* V7.5: COMP2 observes PA7/PWM-IN. Configure rising EEV1 and falling EEV6
       before enabling timer A. The output event mux stays inactive until a
       bounded synchronized replay command explicitly selects it. */
    HRTIM1->sCommonRegs.EECR1 = HRTIM_EECR1_EE1SRC_0 | HRTIM_EECR1_EE1SNS_0;
    HRTIM1->sCommonRegs.EECR2 = HRTIM_EECR2_EE6SRC_0 | HRTIM_EECR2_EE6SNS_1;
#endif
    HRTIM1->sMasterRegs.MCR |= HRTIM_MCR_TACEN;
    if (with_out2) {
        TA.RSTx2R = HRTIM_RST2R_SRT;                             /* make sure the latch behind PA9 is "inactive" */
        HRTIM1->sCommonRegs.OENR = HRTIM_OENR_TA2OEN;
        pin_mode(GPIOA, 9, 2, 13);                               /* pins last: no low pulse on PA9 */
    }
    pin_mode(GPIOA, 8, 2, 13);
    return locked;
}
void hrpwm_out2(int active)
{
    if (active) TA.SETx2R = HRTIM_SET2R_SST; else TA.RSTx2R = HRTIM_RST2R_SRT;
}
void hrpwm_reenable(void)                                        /* after a fault has been cleared */
{
    if (has_out2) { TA.RSTx2R = HRTIM_RST2R_SRT; HRTIM1->sCommonRegs.OENR = HRTIM_OENR_TA2OEN; TA.RSTx2R = HRTIM_RST2R_SRT; }
    if (pwm.out) HRTIM1->sCommonRegs.OENR = HRTIM_OENR_TA1OEN;
}
int hrpwm_in_limits(int32_t v)
{
    uint32_t lo = pwm.lim_lo > 96 ? pwm.lim_lo : 96, hi = pwm.lim_hi < pwm.per - 96 ? pwm.lim_hi : pwm.per - 96;
    return v >= (int32_t)lo && v <= (int32_t)hi;
}
#define in_limits hrpwm_in_limits
static int32_t part(int32_t span, uint32_t num, uint32_t den)   /* span * num / den without library division */
{
    uint32_t q = (uint32_t)udiv64((uint64_t)(uint32_t)(span < 0 ? -span : span) * num, den);
    return span < 0 ? -(int32_t)q : (int32_t)q;
}
static int32_t tab_value(uint32_t ph)                            /* the table as one cycle, straight lines between its entries */
{
    uint32_t pos = ph * tab_n, i = pos >> 16, j = i + 1u < tab_n ? i + 1u : 0u;
    return shape_between(tab[i], tab[j], pos & 0xFFFFu);
}
/* Every millisecond. The value of the modulation (or the DUTY setting), then the slew limit, then the register. The
   compare register is preloaded: a new value lands on the next period boundary, never in the middle of a period. */
void hrpwm_tick(uint32_t now)
{
    int32_t v = (int32_t)pwm.cmp;
    if (pwm.mod != M_OFF) {
        uint32_t t = now - pwm.mt0, ms = (uint32_t)pwm.mms;
        int cyclic = pwm.mod != SH_RAMP && pwm.mod != SH_DITH;
        if (cyclic && pwm.mcyc && t >= pwm.mcyc * ms) {          /* the cycles asked for are done: back to the DUTY setting */
            pwm.mdone = pwm.mcyc; pwm.mod = M_OFF; evt(EV_MODEND, (int)(pwm.mcyc & 0xFFu));
        } else if (pwm.mod == SH_RAMP) v = t >= ms ? pwm.mb : pwm.ma + part(pwm.mb - pwm.ma, t, ms);
        else if (pwm.mod == SH_DITH) { v = pwm.ma; pwm.acc += (uint32_t)pwm.mb; if (pwm.acc >= 1000000u) { pwm.acc -= 1000000u; v = pwm.ma + 1; } }
        else {
            uint32_t ph = shape_phase(t, ms);
            v = pwm.mod == SH_TAB ? tab_value(ph) : shape_between(pwm.ma, pwm.mb, shape_y(pwm.mod, ph));
            pwm.mdone = t / ms;
        }
    }
    if (pwm.slew) {                                              /* version 3: at most this many counts a millisecond */
        int32_t d = v - pwm.now, s = (int32_t)pwm.slew;
        if (d > s) v = pwm.now + s; else if (d < -s) v = pwm.now - s;
    }
    if (v != pwm.now || pwm.mod != M_OFF) { TA.CMP1xR = (uint32_t)v; pwm.now = v; }
    log_tick((uint32_t)pwm.now);
}
static void set_cmp(uint32_t c)                                  /* DUTY and MOD OFF: at once, or by the tick at the slew limit */
{
    __disable_irq(); pwm.mod = M_OFF; pwm.cmp = c;
    if (!pwm.slew) { TA.CMP1xR = c; pwm.now = (int32_t)c; }
    __enable_irq();
}
static void mod_reply(void)
{
    ok(); kvs("mod", SHAPE_NAME[pwm.mod]); kv("a", pwm.ma); kv("b", pwm.mb); kv("ms", pwm.mms); kvu("cyc", pwm.mcyc); kvu("done", pwm.mdone);
    kv("now", pwm.now); kvu("slew", pwm.slew); kvu("tab", tab_n); done();
}
int hrpwm_cmd(char **a, int n)
{
    int32_t x, y, z;
    if (eq(a[0], "PER")) {
        uint32_t c;
        uint64_t f;
        if (n < 2 || !to_int(a[1], &x) || x < 256 || x > 0xFFDF) { err("range"); return 1; }
        c = (uint32_t)udiv64((uint64_t)pwm.cmp * (uint32_t)x, pwm.per);       /* keep the duty */
        if (c < 96) c = 96;
        if (c > (uint32_t)x - 96) c = (uint32_t)x - 96;
        __disable_irq(); pwm.mod = M_OFF; pwm.per = (uint32_t)x; pwm.cmp = c; pwm.now = (int32_t)c;
        TA.PERxR = pwm.per; TA.CMP1xR = pwm.cmp; __enable_irq();      /* both land on the same period boundary */
        f = udiv64((uint64_t)HCLK_HZ * 32u * 1000u, pwm.per);                 /* above 2147 kHz the mHz value stops; f_Hz does not */
        ok(); kv("per", x); kv("f_mHz", f > 0x7FFFFFFFu ? 0x7FFFFFFF : (int32_t)f); kvu("f_Hz", (uint32_t)udiv64((uint64_t)HCLK_HZ * 32u + pwm.per / 2u, pwm.per)); done(); return 1;
    }
    if (eq(a[0], "DUTY")) {
        if (n < 2 || !to_int(a[1], &x) || !in_limits(x)) { err("range"); return 1; }
        set_cmp((uint32_t)x);
        ok(); kv("cmp", x); done(); return 1;
    }
    if (eq(a[0], "OUT")) {
        if (n < 2) { err("syntax"); return 1; }
        if (eq(a[1], "Z")) { pwm.out = 0; pin_mode(GPIOA, 8, 3, 0); HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS; }
        else if (eq(a[1], "1")) { pwm.out = 1; HRTIM1->sCommonRegs.OENR = HRTIM_OENR_TA1OEN; pin_mode(GPIOA, 8, 2, 13); }
        else { pwm.out = 0; HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS; pin_mode(GPIOA, 8, 2, 13); }
        ok(); kvs("out", a[1]); done(); return 1;
    }
    if (eq(a[0], "LEVEL")) {
        if (n < 2) { err("syntax"); return 1; }
        pwm.level = eq(a[1], "P") ? -1 : (eq(a[1], "1") ? 1 : 0); apply_level();
        ok(); kvs("level", a[1]); done(); return 1;
    }
    if (eq(a[0], "MOD?")) { mod_reply(); return 1; }
    if (eq(a[0], "PWM?")) {
        ok(); kvu("per", pwm.per); kvu("cmp", pwm.cmp); kv("now", pwm.now); kvu("lo", pwm.lim_lo); kvu("hi", pwm.lim_hi);
        kv("out", pwm.out); kv("level", pwm.level); kvs("mod", SHAPE_NAME[pwm.mod]); kvu("slew", pwm.slew); done(); return 1;
    }
    if (eq(a[0], "SLEW")) {                                      /* version 3: SLEW n, counts a millisecond; 0 = none */
        if (n != 2 || !to_int(a[1], &x) || x < 0 || x > 65535) { err("range"); return 1; }
        pwm.slew = (uint32_t)x; evt(EV_SLEW, x > 255 ? 255 : (int)x);
        ok(); kvu("slew", pwm.slew); done(); return 1;
    }
    if (eq(a[0], "TAB?")) {
        uint32_t lo = 0xFFFF, hi = 0;
        uint32_t i;
        for (i = 0; i < tab_n; i++) { if (tab[i] < lo) lo = tab[i]; if (tab[i] > hi) hi = tab[i]; }
        ok(); kvu("n", tab_n); kvu("min", tab_n ? lo : 0); kvu("max", hi); done(); return 1;
    }
    if (eq(a[0], "TAB")) {                                       /* version 3: TAB CLR | TAB i v0 v1 ... (up to 10 a line) */
        int i;
        if (n == 2 && eq(a[1], "CLR")) { if (pwm.mod == SH_TAB) { err("state"); return 1; } tab_n = 0; ok(); kv("n", 0); done(); return 1; }
        if (n < 3 || !to_int(a[1], &x) || x < 0 || (uint32_t)x > tab_n || (uint32_t)(x + n - 2) > 256u) { err("range"); return 1; }
        if (pwm.mod == SH_TAB) { err("state"); return 1; }
        for (i = 2; i < n; i++) if (!to_int(a[i], &y) || !in_limits(y)) { err("range"); return 1; }
        for (i = 2; i < n; i++) { to_int(a[i], &y); tab[x + i - 2] = (uint16_t)y; }
        if ((uint32_t)(x + n - 2) > tab_n) tab_n = (uint32_t)(x + n - 2);
        ok(); kvu("n", tab_n); done(); return 1;
    }
    if (eq(a[0], "MOD")) {
        int kind;
        uint32_t cyc = 0, i;
        /* MOD OFF | MOD STEP|TRI|SINE|SAW|RSAW|SQR|TRAP|DC a b ms [cycles] | MOD RAMP a b ms | MOD DITH a ppm | MOD TAB ms [cycles] */
        if (n < 2) { err("syntax"); return 1; }
        if (eq(a[1], "OFF")) { set_cmp(pwm.cmp); evt(EV_MOD, 0); ok(); kvs("mod", "OFF"); done(); return 1; }
        kind = shape_of(a[1]);
        if (kind == SH_TAB) {
            if (n < 3 || !to_int(a[2], &z) || z < 1 || (n > 3 && (!to_int(a[3], &x) || x < 0))) { err("syntax"); return 1; }
            if (tab_n < 2) { err("state"); return 1; }
            for (i = 0; i < tab_n; i++) if (!in_limits(tab[i])) { err("range"); return 1; }   /* LIM may have changed since */
            cyc = n > 3 ? (uint32_t)x : 0u; x = y = 0;
        } else {
            int32_t c;
            if (!kind || n < 4 || !to_int(a[2], &x) || !to_int(a[3], &y)) { err("syntax"); return 1; }
            z = 1; if (n > 4 && !to_int(a[4], &z)) { err("syntax"); return 1; }
            c = 0; if (n > 5 && (!to_int(a[5], &c) || c < 0 || kind == SH_RAMP || kind == SH_DITH)) { err("syntax"); return 1; }
            cyc = (uint32_t)c;
            if (kind == SH_DITH) { if (!in_limits(x) || !in_limits(x + 1) || y < 0 || y > 1000000) { err("range"); return 1; } }
            else if (!in_limits(x) || !in_limits(y) || z < 1) { err("range"); return 1; }   /* every shape stays between a and b */
        }
        if ((uint64_t)cyc * (uint32_t)z > 0x7FFFFFFFu) { err("range"); return 1; }
        __disable_irq(); pwm.ma = x; pwm.mb = y; pwm.mms = z; pwm.mt0 = millis(); pwm.acc = 0; pwm.mcyc = cyc; pwm.mdone = 0; pwm.mod = kind; __enable_irq();
        evt(EV_MOD, kind);
        ok(); kvs("mod", a[1]); done(); return 1;
    }
    return 0;
}
