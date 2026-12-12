/* Shared low-level code for the two WeAct STM32G474CEU6 boards of the V4.1 test rig.
   Register-level, CMSIS device header only: no HAL, no libc. Never run on hardware by its author.
 */
#ifndef BSP_H
#define BSP_H
#include <stdint.h>
#include <stddef.h>
#include "stm32g4xx.h"

#define HCLK_HZ 170000000u

/* ---- sys.c */
extern const char *clk_name; /* "HSE" or "HSI" */
extern const char *rst_name; /* "POR", "PIN", "IWDG", "SW" */
void sys_init(void);
uint32_t millis(void);
void delay_us(uint32_t us);
void delay_ms(uint32_t ms);
uint64_t udiv64(uint64_t n, uint32_t d);
void pin_mode(GPIO_TypeDef *p, int n, int mode,
              int af); /* mode: 0 input, 1 output, 2 alternate, 3 analog */
void pin_pull(GPIO_TypeDef *p, int n, int pull); /* 0 none, 1 up, 2 down */
void pin_od(GPIO_TypeDef *p, int n, int od);
int pin_read(GPIO_TypeDef *p, int n);
void pin_write(GPIO_TypeDef *p, int n, int v);
const char *pin_mode_name(GPIO_TypeDef *p, int n);

/* ---- uart.c: USART3, PC10 = TX, PC11 = RX, 115200 8N1 */
void uart_init(void);
int uart_baud(uint32_t baud); /* 1 when accepted */
extern const uint32_t uart_boot_baud;
int uart_line(char *buf, int max); /* 1 when a complete line is in buf */
void put(const char *s);
void put_int(int32_t v);
void kv(const char *k, int32_t v);   /* " k=v" */
void kvu(const char *k, uint32_t v); /* the same for a value that may pass 2^31: it is cut there */
void kvu32(const char *k, uint32_t v); /* full unsigned decimal value, without clipping */
void put_hex(uint32_t v);
int hex_arg(const char *s, uint32_t *out);
void tx_flush(void);
void uart_idle(void); /* called while a character waits to be sent; a program may provide its own */
int common_cmd(char **a, int n); /* RD, BAUD */
void kvs(const char *k, const char *v);
void ok(void);              /* "OK" */
void done(void);            /* end of line */
void err(const char *code); /* "ERR code\n" */
int tokens(char *line, char **tok, int max);
int to_int(const char *s, int32_t *out);
int eq(const char *a, const char *b);

/* ---- adc.c */
typedef struct
{
    int32_t min, mean, max, mid_ppm, p1, p99;
} adc_stat_t;       /* p1, p99: 1st and 99th percentile, 3.2 mV bins */
int adc_init(void); /* 1 when all ADCs and VREF are ready */
uint32_t adc_vdda_mv(void);
uint32_t adc_vdda_last(void); /* the last value adc_vdda_mv() found, without a new reading */
int adc_healthy(void);        /* sticky failure until reset */
uint32_t adc_conv(ADC_TypeDef *adc, int ch, int smp); /* 12-bit code, UINT32_MAX on error */
int adc_conv_checked(ADC_TypeDef *adc, int ch, int smp,
                     uint32_t *code); /* 1 on EOC; 0 on timeout/error */
int adc_stats(ADC_TypeDef *adc, int ch, int n,
              adc_stat_t *out); /* millivolts at the pin, 0 on ADC error */
int adc_stats_smp(ADC_TypeDef *adc, int ch, int n, int smp,
                  adc_stat_t *out); /* smp 0..7 = 2.5..640.5 ADC cycles; < 0: by n */

/* ---- comp.c */
void comp_set(
    int n,
    int sel); /* n = 1..7, sel = 0..3 for 1/4, 1/2, 3/4, 1 x VREFINT; sel < 0 switches it off */
int comp_out(int n);
void comp_thr(int n, int32_t sel); /* COMP1 and COMP2 only: sel 0..3 as above, or 100..3200 = a
                                      threshold in millivolts (DAC3) */
int sel_ok(int32_t sel);

/* ---- meter.c: frequency and duty of the signal on comparator n (1..5), averaged over ms */
typedef struct
{
    uint32_t f_mhz, f_hz, duty_ppm, edges;
} meter_t; /* f_mhz stops at 2147 kHz, f_hz does not */
void meter_run(int comp, int32_t sel, uint32_t ms, meter_t *m); /* sel as for comp_thr */
void meter_open(int comp, int32_t sel); /* the two counters run until meter_close */
void meter_read(uint32_t *cycles, uint32_t *high,
                uint32_t *edges); /* all three at the same moment */
void meter_close(void);

/* ---- hrpwm.c: HRTIM timer A. Output 1 = PA8 (the PWM). Output 2 = PA9, active low (board A only)
   Version 3 adds to the end: cycles of a modulation and how many are done, the compare value now in
   the register, the slew limit (counts a millisecond, 0 = none). */
typedef struct
{
    uint32_t per, cmp, lim_lo, lim_hi;
    int out, level, mod;
    int32_t ma, mb, mms;
    uint32_t mt0, acc;
    uint32_t mcyc, mdone;
    int32_t now;
    uint32_t slew;
} hrpwm_t;
extern hrpwm_t pwm;
extern int hrpwm_dll;             /* 1 when the delay line locked at start */
int hrpwm_init(int with_out2);    /* 0 when the delay line did not lock */
void hrpwm_tick(uint32_t now_ms); /* called every millisecond */
int hrpwm_cmd(char **a, int n);   /* PER, DUTY, OUT, LEVEL, MOD, MOD?, TAB, SLEW, PWM?; replies
                                     itself; 0 when not one of these */
void hrpwm_out2(int active);
void hrpwm_reenable(void);
int hrpwm_in_limits(int32_t v);

/* ---- shape.c (version 3): one cycle of a modulation, 0..65535 against the phase 0..65535. The
   same curves as evidence/waveforms.py reference(): sine, triangle, sawtooth, reverse sawtooth,
   square (high half first), trapezoid (a quarter up, half high, a quarter down), DC (the middle);
   plus STEP, the version 2 square (low half first). */
enum
{
    SH_NONE,
    SH_STEP,
    SH_RAMP,
    SH_TRI,
    SH_DITH,
    SH_SINE,
    SH_SAW,
    SH_RSAW,
    SH_SQR,
    SH_TRAP,
    SH_DC,
    SH_TAB,
    SH_COUNT
};
extern const char *const SHAPE_NAME[SH_COUNT];
int shape_of(const char *name);                          /* SH_... or SH_NONE */
uint32_t shape_y(int kind, uint32_t ph);                 /* ph and the result 0..65535 */
uint32_t shape_phase(uint32_t t_ms, uint32_t period_ms); /* (t mod period) / period as 0..65535 */
int32_t
shape_between(int32_t a, int32_t b,
              uint32_t y); /* a + (b - a) * y / 65535, rounded: exactly a at 0 and b at 65535 */

/* ---- log.c (version 3): a record of one quantity at fixed intervals, kept in RAM, read with
   LDUMP. ADC (the mean of m conversions of a channel), CMP (the compare value in the register,
   every millisecond tick) and DUTY (the duty in back-to-back windows, from the meter's counters).
   It runs in the background: the program keeps answering. */
typedef struct
{
    int (*adc_ch)(const char *, ADC_TypeDef **, int *);
    int (*comp_of)(const char *);
    void (*after)(void);
} log_hooks_t;
int log_cmd(char **a, int n,
            const log_hooks_t *h); /* LOG ..., LOG?, LOG STOP, LDUMP; 0 when not one of these */
void log_poll(void);               /* from the main loop */
void log_tick(uint32_t cmp_now);   /* from the millisecond tick */
int log_busy(void); /* 1 while an ADC or DUTY record holds the converters or the timers */

/* ---- health.c (version 3): identity, counters, temperature, the event log that survives a reset,
 * the self-test */
enum
{
    EV_BOOT = 1,
    EV_ARM,
    EV_DISARM,
    EV_TRIP,
    EV_FLTCLR,
    EV_MOD,
    EV_LIM,
    EV_TRIPCFG,
    EV_WDG,
    EV_HANG,
    EV_RESETCMD,
    EV_CRASH,
    EV_LOG,
    EV_MODEND,
    EV_FILT,
    EV_SLEW,
    EV_DACMOD
};
void health_boot(const char *fw, int ver, const char *feat);
void evt(int code, int arg);
int health_cmd(char **a, int n); /* INFO?, TEMP?, CNT?, CNT CLR, EVT?, EVT CLR, CRC?, SELFTEST */
void health_pass(uint32_t cycles, int had_cmd); /* one pass of the main loop took this long */
int temp_c10(void);                             /* chip temperature in tenths of a degree */
extern volatile uint32_t cnt_cmd, cnt_err, cnt_unknown, cnt_rxerr, tick_max_cyc;
int selftest_board(void); /* weak: a program's own checks, a bit mask of failures */
void fault_safe(void);    /* weak: what a program must do at once on a processor fault */

void *memset(void *d, int c, size_t n);

/* ---- inst.c: statistics */
typedef struct
{
    uint32_t n, min, max, ref;
    uint64_t sum, sq;
    int64_t sd;
} stat_t;
uint32_t ticks_ps(uint32_t ticks); /* 170 MHz timer counts to picoseconds, at most 2^31 - 1 */
uint32_t ticks_ns(uint32_t t);
uint32_t stat_mean_ps(const stat_t *s);
uint32_t stat_sd_ps(const stat_t *s);

/* Code of the edge timer's loops. The G474 has 32 KB of RAM on the processor's code bus (CCM SRAM,
   0x10000000): code there needs no flash wait states. Code in the ordinary RAM is slower than in
   flash (fetched over the data bus). */
#if defined(FAST_CCM)
#define RAMFUNC __attribute__((section(".ccm.text"), noinline))
#define RAMHELP __attribute__((section(".ccm.text")))
#elif defined(FAST_SRAM)
#define RAMFUNC __attribute__((section(".data.ramfunc"), noinline))
#define RAMHELP __attribute__((section(".data.ramfunc")))
#else
#define RAMFUNC
#define RAMHELP
#endif
/* ---- inst.c: edge timer. TIM2 runs free at 170 MHz (5.88 ns); two captures with DMA into two
   rings. One signal:  A = rising edges, B = falling edges.  per = A to A, hi = A to B, lo = per -
   hi. Two signals: A = edges of the reference, B = edges of the other.  per = A to A, hi = the
   delay A to B. */
#define SNAPN 2048u
typedef struct
{
    int on, two;
    uint32_t ia, ib, wa, wb, pa, pb, prevA;
    int haveA; /* read and write positions of the two rings, entries unread */
    stat_t per, hi, lo;
    uint32_t miss, extra, ovf, gaps,
        fill; /* fill: the most entries a ring ever held unread (it gives up above half) */
    uint32_t trig;
    int tstate;
    uint32_t ref_per, ref_hi, post, sw, sn, tafter;
} cap_t;
extern cap_t cap;
/* ti1: 0 = pin PA5, 1 = COMP1, 2 = COMP2.  ti2: 0 = second capture on the same signal, opposite
   edge; 1, 2 = COMPn. trig: 0, or the change of per or hi (counts) that freezes the record SNAPN/2
   periods later. */
void cap_start(int ti1, int ti2, int fallA, int fallB, uint32_t trig);
void cap_poll(uint32_t margin); /* call often while it runs */
void cap_stop(void);
/* Read-only access for the bounded Board A PWM trigger. The ring contains
   TIM2/DMA timestamps; callers must snapshot each DMA writer before reading. */
volatile const uint32_t *cap_dma_buffer(unsigned channel);
int cap_snap(uint32_t i, uint32_t *per,
             uint32_t *hi); /* record i, 0 = the oldest; 0 when past the end */
void cap_reply(void);       /* the answer line of CAP, DLY and WATCH? */
int cap_tpos(void);         /* index of the record that triggered, -1 if none */

/* ---- inst.c: sampler. n samples of one ADC channel back to back, with DMA */
uint32_t scope_run(ADC_TypeDef *adc, int ch, uint32_t n,
                   int smp); /* returns the samples taken; ADC1, ADC2 or ADC3 (v3) */
uint32_t scope_get(uint32_t i);
uint32_t scope_dt_ps(int smp);
#define SCOPE_MAX 8192u
uint16_t *inst_buf16(
    void); /* the second ring as 16384 entries of 16 bits, free while the edge timer is off */
#define LOG_MAX 16384u
#endif
