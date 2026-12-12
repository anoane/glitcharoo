/* Instruments that need more than a register write: the edge timer and the sampler. Used by both programs. */
#include "bsp.h"

#define CAPN   8192u                            /* entries per ring, a power of two */
static uint32_t bufA[CAPN], bufB[CAPN];
volatile const uint32_t *cap_dma_buffer(unsigned channel)
{
    if (channel == 1u) return bufA;
    if (channel == 2u) return bufB;
    return 0;
}
/* Capture DMA writes only bufA/bufB. Analysis history is CPU-only in CCM. */
#if defined(STM32G474xx)
#define FI_CPU_CCM __attribute__((section(".ccm.data")))
#else
#define FI_CPU_CCM
#endif
static uint16_t snapP[SNAPN] FI_CPU_CCM = {0};
static uint16_t snapH[SNAPN] FI_CPU_CCM = {0};
#define BATCH  512u                             /* periods per call of cap_poll: small enough for 32-bit sums */
static uint32_t tper[BATCH] FI_CPU_CCM = {0};
static uint32_t thi[BATCH] FI_CPU_CCM = {0};
#undef FI_CPU_CCM
static uint32_t scope_n;
cap_t cap;

/* ---------------------------------------------------------------- statistics */
uint32_t ticks_ps(uint32_t t)
{
    uint64_t v = udiv64((uint64_t)t * 100000u, 17u);             /* one count is 1 / 170 MHz = 5882.35 ps */
    return v > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)v;
}
uint32_t ticks_ns(uint32_t t) { return (uint32_t)udiv64((uint64_t)t * 100u, 17u); }     /* up to 4.29 s; the counter itself wraps at 25 s */
uint32_t stat_mean_ps(const stat_t *s)
{
    uint64_t v;
    if (!s->n || s->n > 200000000u) return 0;
    v = udiv64(s->sum * 100000u, 17u * s->n);
    return v > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)v;
}
static uint32_t isqrt64(uint64_t v)
{
    uint64_t r = 0, b = (uint64_t)1 << 62;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (uint32_t)r;
}
uint32_t stat_sd_ps(const stat_t *s)                              /* standard deviation; the 5.88 ns steps alone give about 2400 ps */
{
    uint64_t e2, a, m, m2, sd8, v;
    if (s->n < 2) return 0;
    e2 = s->sq < ((uint64_t)1 << 47) ? udiv64(s->sq << 16, s->n) : udiv64(s->sq, s->n) << 16;   /* mean of d squared, 16 fraction bits */
    a = (uint64_t)(s->sd < 0 ? -s->sd : s->sd);
    m = udiv64(a << 8, s->n);                            /* mean of d, 8 fraction bits */
    m2 = m * m;
    if (m2 >= e2) return 0;
    sd8 = isqrt64(e2 - m2);                              /* 8 fraction bits */
    v = udiv64(sd8 * 100000u, 17u * 256u);
    return v > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)v;
}

/* ---------------------------------------------------------------- edge timer */
/* The inner loop must cost well under one period of the signal: 675 kHz is 251 CPU cycles per period, 1 MHz is 170.
   So it works on local copies with 32-bit sums and folds them into the 64-bit totals once per call. */
RAMHELP static void fold(stat_t *s, uint32_t n, uint32_t mn, uint32_t mx, uint32_t sum, int32_t sd, uint32_t sq)
{
    if (!n) return;
    if (!s->n || mn < s->min) s->min = mn;
    if (!s->n || mx > s->max) s->max = mx;
    s->n += n; s->sum += sum; s->sd += sd; s->sq += sq;
}
RAMHELP static uint32_t absd(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }
/* CMSIS's saturation macros expand to statement expressions under GCC. Keep
   the same ARM instructions without introducing C99 declarations. */
RAMHELP static int32_t saturate_signed_10(int32_t value)
{
    int32_t result;
    __asm volatile ("ssat %0, #10, %1" : "=r"(result) : "r"(value));
    return result;
}
RAMHELP static uint32_t saturate_unsigned_16(uint32_t value)
{
    uint32_t result;
    __asm volatile ("usat %0, #16, %1" : "=r"(result) : "r"(value));
    return result;
}
RAMHELP static void slow_path(uint32_t k, uint32_t per, uint32_t hi)     /* the change trigger; only while it is armed. k: number of this period */
{
    if (cap.tstate == 1) { cap.tafter++; if (--cap.post == 0) cap.tstate = 2; return; }
    if (k < 8) { cap.ref_per += per; cap.ref_hi += hi; if (k == 7) { cap.ref_per /= 8u; cap.ref_hi /= 8u; } }
    else if (absd(per, cap.ref_per) > cap.trig || absd(hi, cap.ref_hi) > cap.trig) { cap.tstate = 1; cap.post = SNAPN / 2u; cap.tafter = 0; }
}
void cap_start(int ti1, int ti2, int fallA, int fallB, uint32_t trig)
{
    uint32_t c;
    memset(&cap, 0, sizeof cap);
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN; RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN; (void)RCC->AHB1ENR;
    TIM2->CR1 = 0; TIM2->DIER = 0; TIM2->CCER = 0; TIM2->SMCR = 0;
    DMA1_Channel1->CCR = 0; DMA1_Channel2->CCR = 0;
    TIM2->TISEL = (uint32_t)ti1 | ((uint32_t)ti2 << TIM_TISEL_TI2SEL_Pos);
    TIM2->CCMR1 = TIM_CCMR1_CC1S_0 | (ti2 ? TIM_CCMR1_CC2S_0 : TIM_CCMR1_CC2S_1);   /* capture 2 on its own input, or on input 1 */
    TIM2->PSC = 0; TIM2->ARR = 0xFFFFFFFFu; TIM2->EGR = TIM_EGR_UG; TIM2->CNT = 0;
    DMAMUX1_Channel0->CCR = 56; DMAMUX1_Channel1->CCR = 57;       /* requests TIM2_CH1, TIM2_CH2 */
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;
    DMA1_Channel1->CPAR = (uint32_t)&TIM2->CCR1; DMA1_Channel1->CMAR = (uint32_t)bufA; DMA1_Channel1->CNDTR = CAPN;
    DMA1_Channel2->CPAR = (uint32_t)&TIM2->CCR2; DMA1_Channel2->CMAR = (uint32_t)bufB; DMA1_Channel2->CNDTR = CAPN;
    c = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_PSIZE_1 | DMA_CCR_MSIZE_1 | DMA_CCR_PL_1;
    DMA1_Channel1->CCR = c | DMA_CCR_EN; DMA1_Channel2->CCR = c | DMA_CCR_EN;
    (void)TIM2->CCR1; (void)TIM2->CCR2; TIM2->SR = 0;
    TIM2->DIER = TIM_DIER_CC1DE | TIM_DIER_CC2DE;                 /* requests before captures: a capture made before its request was on */
    TIM2->CCER = TIM_CCER_CC1E | (fallA ? TIM_CCER_CC1P : 0u) | TIM_CCER_CC2E | (fallB ? TIM_CCER_CC2P : 0u);   /* is never fetched (overrun) */
    TIM2->CR1 = TIM_CR1_CEN;
    cap.on = 1; cap.two = ti2 != 0; cap.trig = trig;
}
/* Where the two DMA writers stand, how many entries each ring holds unread, and whether a ring was lapped.
   Each ring sets one flag at its middle and one at its end: both flags since the last call mean that the writer may
   have gone round once or more, so the difference of the positions no longer says how much was written. */
RAMHELP static void resync(uint32_t wa, uint32_t wb, uint32_t why)
{
    cap.ovf |= why; cap.gaps++;                                   /* 1: a capture before the last was fetched, 2: called too rarely, 4: ring too full */
    cap.ia = wa; cap.ib = wb; cap.wa = wa; cap.wb = wb; cap.pa = 0; cap.pb = 0; cap.haveA = 0;
}
/* Works through the A edges that are older than `margin` counts (a younger one waits: the other ring may still
   receive an older B edge). For each: the first B edge after the previous A edge closes that period.
   At most BATCH periods per call; whatever is left stays in the rings for the next call. */
RAMFUNC void cap_poll(uint32_t margin)
{
    uint32_t fl, wa, wb, now, of, pa, pb;
    uint32_t ia, ib, left, prevA, n, miss, extra, ib0;
    uint32_t ta, tb, wa2, wb2, k, pref, href, base, m, sw;
    int haveA, gotB;
    if (!cap.on) return;
    __disable_irq();
    fl = DMA1->ISR & 0x66u;                              /* half and complete flags of channels 1 and 2 */
    wa = (CAPN - DMA1_Channel1->CNDTR) & (CAPN - 1u); wb = (CAPN - DMA1_Channel2->CNDTR) & (CAPN - 1u);
    now = TIM2->CNT; of = TIM2->SR & (TIM_SR_CC1OF | TIM_SR_CC2OF);
    __enable_irq();
    DMA1->IFCR = fl;
    pa = cap.pa + ((wa - cap.wa) & (CAPN - 1u)); pb = cap.pb + ((wb - cap.wb) & (CAPN - 1u));
    cap.wa = wa; cap.wb = wb;
    if (pa > cap.fill) cap.fill = pa;
    if (of) { TIM2->SR = ~of; resync(wa, wb, 1u); return; }
    if ((fl & 0x06u) == 0x06u || (fl & 0x60u) == 0x60u) { resync(wa, wb, 2u); return; }
    if (pa > CAPN / 2u || pb > CAPN / 2u) { resync(wa, wb, 4u); return; }
    /* First pass: pair the edges; the periods and high times go into two small arrays. Measured with everything in
       one loop: 208 CPU cycles per period (more running values than registers). */
    ia = cap.ia; ib = cap.ib; left = pa; prevA = cap.prevA; n = 0; miss = 0; extra = 0;
    ib0 = ib;
    haveA = cap.haveA;
    while (left && n < BATCH) {
        if (haveA) {
            /* The usual case, edges in turn A B A B: a run of them in one tight loop. An entry needs its own B edge
               before it and the next B edge after it; anything else leaves the run for the general code below. */
            uint32_t c = left, ub = (wb - ib) & (CAPN - 1u);
            if (c > BATCH - n) c = BATCH - n;
            if (c > CAPN - ia) c = CAPN - ia;
            if (c > CAPN - 1u - ib) c = CAPN - 1u - ib;
            if (c + 1u > ub) c = ub ? ub - 1u : 0;
            while (c && now - bufA[ia + c - 1u] < margin) c--;   /* the youngest wait */
            if (c) {
                const uint32_t *qa = &bufA[ia], *qb = &bufB[ib]; uint32_t *op = &tper[n], *oh = &thi[n];
                uint32_t prev = prevA, tb = qb[0], k = 0;
                while (k < c) {
                    uint32_t ta = qa[k], per = ta - prev, hi = tb - prev, tbn = qb[k + 1u];
                    if (hi >= per || (int32_t)(tbn - ta) < 0) break;
                    op[k] = per; oh[k] = hi; prev = ta; tb = tbn; k++;
                }
                n += k; left -= k; ia = (ia + k) & (CAPN - 1u); ib = (ib + k) & (CAPN - 1u); prevA = prev;
                if (k == c) continue;
            }
        }
        ta = bufA[ia];                                   /* the general code: one A edge */
        if (now - ta < margin) break;
        ia = (ia + 1u) & (CAPN - 1u); left--;
        tb = 0; gotB = 0;
        while (ib != wb && (int32_t)(bufB[ib] - ta) < 0) {       /* B edges before this A edge */
            if (!gotB) { tb = bufB[ib]; gotB = 1; } else extra += (uint32_t)haveA;
            ib = (ib + 1u) & (CAPN - 1u);
        }
        if (haveA) { if (gotB) { tper[n] = ta - prevA; thi[n] = tb - prevA; n++; } else miss++; }   /* miss: a period without the second edge */
        prevA = ta; haveA = 1;
    }
    /* A signal much faster than this loop: the writers may have come round to the entries read above. Then drop them. */
    wa2 = (CAPN - DMA1_Channel1->CNDTR) & (CAPN - 1u); wb2 = (CAPN - DMA1_Channel2->CNDTR) & (CAPN - 1u);
    if (pa + ((wa2 - wa) & (CAPN - 1u)) > CAPN - 8u || pb + ((wb2 - wb) & (CAPN - 1u)) > CAPN - 8u) { resync(wa2, wb2, 4u); return; }
    cap.ia = ia; cap.ib = ib; cap.pa = left; cap.pb = pb - ((ib - ib0) & (CAPN - 1u));
    cap.prevA = prevA; cap.haveA = haveA; cap.miss += miss; cap.extra += extra;
    if (!n) return;
    /* Second pass: a few simple loops over the two arrays. */
    if (!cap.per.n) { cap.per.ref = tper[0]; cap.hi.ref = thi[0]; }
    pref = cap.per.ref; href = cap.hi.ref; base = cap.per.n;
    {
        uint32_t pmn = 0xFFFFFFFFu, pmx = 0, psum = 0, hmn = 0xFFFFFFFFu, hmx = 0, hsum = 0;
        uint32_t psq, hsq;
        int32_t psd, hsd;
        for (k = 0; k < n; k++) {
            uint32_t v = tper[k], w = thi[k];
            if (v < pmn) pmn = v;
            if (v > pmx) pmx = v;
            if (w < hmn) hmn = w;
            if (w > hmx) hmx = w;
            psum += v; hsum += w;
        }
        psq = 0; hsq = 0; psd = 0; hsd = 0;
        for (k = 0; k < n; k++) {                                 /* spread: differences from the first period, held within 512 counts */
            int32_t d = saturate_signed_10((int32_t)(tper[k] - pref));
            int32_t e = saturate_signed_10((int32_t)(thi[k] - href));
            psd += d; hsd += e; psq += (uint32_t)(d * d); hsq += (uint32_t)(e * e);
        }
        fold(&cap.per, n, pmn, pmx, psum, psd, psq);
        fold(&cap.hi, n, hmn, hmx, hsum, hsd, hsq);
    }
    if (!cap.two) {                                               /* a loop of its own: merged into the one above it spills registers */
        uint32_t mn = 0xFFFFFFFFu, mx = 0;
        for (k = 0; k < n; k++) { uint32_t v = tper[k] - thi[k]; if (v < mn) mn = v; if (v > mx) mx = v; }
        if (!cap.lo.n || mn < cap.lo.min) cap.lo.min = mn;
        if (!cap.lo.n || mx > cap.lo.max) cap.lo.max = mx;
        cap.lo.n += n;
    }
    /* The record of single periods, and the change trigger that freezes it. */
    m = n;
    if (cap.tstate == 2) m = 0;
    else if (cap.trig)
        for (k = 0; k < n; k++) { slow_path(base + k, tper[k], thi[k]); if (cap.tstate == 2) { m = k + 1u; break; } }
    sw = cap.sw;
    for (k = 0; k < m; k++) { snapP[sw] = (uint16_t)saturate_unsigned_16(tper[k]); snapH[sw] = (uint16_t)saturate_unsigned_16(thi[k]); sw = (sw + 1u) & (SNAPN - 1u); }
    cap.sw = sw; cap.sn += m; if (cap.sn > SNAPN) cap.sn = SNAPN;
}
void cap_stop(void)
{
    int i;
    if (!cap.on) return;
    TIM2->CCER = 0; delay_us(5);
    for (i = 0; i < 12; i++) cap_poll(0);                     /* everything that is left: at most half a ring, 512 per call */
    TIM2->DIER = 0; TIM2->CR1 = 0;
    DMA1_Channel1->CCR = 0; DMA1_Channel2->CCR = 0;
    cap.on = 0;
}
int cap_snap(uint32_t i, uint32_t *per, uint32_t *hi)
{
    uint32_t k;
    if (i >= cap.sn) return 0;
    k = (cap.sw + SNAPN - cap.sn + i) % SNAPN;
    *per = snapP[k]; *hi = snapH[k];
    return 1;
}
void cap_reply(void)
{
    const stat_t *h = &cap.hi;
    ok(); kvu("n", cap.per.n);
    kvu("per_min", ticks_ps(cap.per.min)); kvu("per_mean", stat_mean_ps(&cap.per)); kvu("per_max", ticks_ps(cap.per.max)); kvu("per_sd", stat_sd_ps(&cap.per));
    if (cap.two) { kvu("dly_min", ticks_ps(h->min)); kvu("dly_mean", stat_mean_ps(h)); kvu("dly_max", ticks_ps(h->max)); kvu("dly_sd", stat_sd_ps(h)); }
    else {
        kvu("hi_min", ticks_ps(h->min)); kvu("hi_mean", stat_mean_ps(h)); kvu("hi_max", ticks_ps(h->max)); kvu("hi_sd", stat_sd_ps(h));
        kvu("lo_min", ticks_ps(cap.lo.min)); kvu("lo_max", ticks_ps(cap.lo.max));
    }
    kvu("per_max_ns", ticks_ns(cap.per.max)); kvu("hi_max_ns", ticks_ns(h->max)); if (!cap.two) kvu("lo_max_ns", ticks_ns(cap.lo.max));   /* the ps values stop at 2.1 ms */
    kvu("miss", cap.miss); kvu("extra", cap.extra); kvu("ovf", cap.ovf); kvu("gaps", cap.gaps); kv("tpos", cap_tpos()); kvu("snap", cap.sn); kvu("fill", cap.fill); done();
}
int cap_tpos(void) { return cap.tstate ? (int)cap.sn - 1 - (int)cap.tafter : -1; }

/* ---------------------------------------------------------------- sampler */
static const uint16_t SMP2[8] = { 5, 13, 25, 49, 95, 185, 495, 1281 };   /* twice the sampling time in ADC clock cycles */
uint32_t scope_dt_ps(int smp) { return (uint32_t)udiv64((uint64_t)(SMP2[smp & 7] + 25u) * 200000u, 17u); }   /* (sampling + 12.5) cycles of 42.5 MHz */
uint32_t scope_run(ADC_TypeDef *a, int ch, uint32_t n, int smp)
{
    uint16_t *buf = (uint16_t *)bufA;                             /* the rings are free while the edge timer is off */
    uint32_t t0, limit, got;
    if (cap.on) return 0;
    if (n > SCOPE_MAX) n = SCOPE_MAX;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN; (void)RCC->AHB1ENR;
    if (ch < 10) a->SMPR1 = (uint32_t)smp << (3 * ch); else a->SMPR2 = (uint32_t)smp << (3 * (ch - 10));
    a->SQR1 = (uint32_t)ch << ADC_SQR1_SQ1_Pos;
    DMA1_Channel3->CCR = 0; DMA1->IFCR = DMA_IFCR_CGIF3;
    DMAMUX1_Channel2->CCR = a == ADC1 ? 5u : (a == ADC2 ? 36u : 37u);   /* requests ADC1, ADC2, ADC3 (v3: board A's SENSE) */
    DMA1_Channel3->CPAR = (uint32_t)&a->DR; DMA1_Channel3->CMAR = (uint32_t)buf; DMA1_Channel3->CNDTR = n;
    DMA1_Channel3->CCR = DMA_CCR_MINC | DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 | DMA_CCR_PL_1 | DMA_CCR_EN;
    a->ISR = ADC_ISR_OVR | ADC_ISR_EOC | ADC_ISR_EOS;
    a->CFGR = ADC_CFGR_CONT | ADC_CFGR_DMAEN;                     /* back to back; the requests stop when the count is reached */
    a->CR |= ADC_CR_ADSTART;
    t0 = DWT->CYCCNT; limit = n * 6000u + 170000u;       /* CPU cycles: twice the longest sampling time, and 1 ms */
    while (!(DMA1->ISR & DMA_ISR_TCIF3) && (uint32_t)(DWT->CYCCNT - t0) < limit) { }
    got = n - DMA1_Channel3->CNDTR;
    a->CR |= ADC_CR_ADSTP; while (a->CR & ADC_CR_ADSTP) { }
    a->CFGR = 0; DMA1_Channel3->CCR = 0; DMA1->IFCR = DMA_IFCR_CGIF3;
    (void)a->DR; a->ISR = ADC_ISR_OVR | ADC_ISR_EOC | ADC_ISR_EOS;
    scope_n = got;
    return got;
}
uint32_t scope_get(uint32_t i) { return i < scope_n ? ((uint16_t *)bufA)[i] : 0u; }
uint16_t *inst_buf16(void) { return (uint16_t *)bufB; }          /* version 3: LOG keeps its record here (SCOPE uses bufA) */
