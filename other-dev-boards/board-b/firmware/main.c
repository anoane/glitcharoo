/* Firmware for the second WeAct board: stimulus and meter for board A. Stand-alone board, wired to
   board A by jumper wires (see the page). Commands arrive on USART3 (PC10/PC11) from the Pico; see
   PROTOCOL.md. PA8  out  GPU stand-in (HRTIM)            -> board A PWM IN            PA5  out DAC,
   same wire as PA8 (also read: TIM2) PA4  out  DAC or fast step               -> board A SENSE PA7
   in   LINE terminal (COMP2, ADC2)     PA1  in  OUT hole (COMP1, ADC1)   PA0  in  DUMMY_V (ADC1)
     PB0  in   control line (COMP4, ADC1)      PB11 in  1.8 V rail (ADC1)
   Version 2 sits behind the resident loader (tboot, first 8 KB) and is replaced over this serial
   link: command BOOT. Version 3: the GPU stand-in gets the shapes and the table of hrpwm.c /
   shape.c (a GPU that changes its VID), LOG records (log.c), a shaped voltage on SENSE (DAC S MOD:
   a rail that drifts), INFO?/CRC?/TEMP?/CNT?/EVT?/SELFTEST (health.c). */
#include "bsp.h"
#include "acq_bridge.h"
#include "acquisition.h"
#include "b_lease.h"
#include "b_output.h"
#include "b_target_sim.h"
#include "playback.h"

#define VER 3
#define TA (HRTIM1->sTimerxRegs[0])
#define STAY_WORD (*(volatile uint32_t *)0x20000000u) /* read by the loader after a reset */
#define STAY_MAGIC 0xB00710ADu
#define CRASH_WORD                                                                                 \
    (*(volatile uint32_t *)0x20000004u) /* written by the fault handler (startup.c) */
#define CRASH_MAGIC 0xFA17FA17u
extern void (*const vectors[])(void);

static int32_t dac_now[3] = {0, -1, -1}; /* millivolts on PA4 (1) and PA5 (2); -1 = off */
static int dll_ok, crashed, gpu_z = 1;
static volatile struct b_source_lease source_lease;
static volatile int blip_active;
static int log_active_hint;
__attribute__((section(".ccm"))) static struct playback_program dac_s_program;
static struct playback_state dac_s_play;
static uint16_t dac_s_code;
static struct b_target_sim_config target_sim_config;
static struct b_target_sim target_sim;
static volatile int target_sim_active;
static volatile int target_sim_stop_pending;
static uint32_t target_sim_read_periods;
static uint32_t target_sim_result;
static uint32_t target_sim_loss;
static int target_sim_configured;

static void dacmod_tick(uint32_t now);
static void source_lease_tick(uint32_t now);
static void source_off(void);
static int source_lease_allows(void);
static void dac_s_program_tick(uint32_t now);
static void target_sim_poll(void);
void tick_1ms(uint32_t now)
{
    b_acq_feed();
    source_lease_tick(now);
    dac_s_program_tick(now);
    if (!blip_active)
        hrpwm_tick(now);
    dacmod_tick(now);
}
void uart_idle(void)
{
    cap_poll(1024);
} /* a long answer must not hold the edge timer up */

/* ---------------------------------------------------------------- DAC on PA4 / PA5 */
static void dac_code(int chan, uint32_t code)
{
    uint32_t en;
    /* A preceding ADC supply read can cross the deadline. Check again before
       touching PA4/PA5, then after the DAC enable settling delay. */
    if (!source_lease_allows())
    {
        source_off();
        return;
    }
    RCC->AHB2ENR |= RCC_AHB2ENR_DAC1EN;
    (void)RCC->AHB2ENR;
    DAC1->MCR = (DAC1->MCR & ~DAC_MCR_HFSEL) | DAC_MCR_HFSEL_1; /* bus above 160 MHz */
    en = chan == 1 ? DAC_CR_EN1 : DAC_CR_EN2;
    if (code > 4095u)
        code = 4095u;
    pin_mode(GPIOA, chan == 1 ? 4 : 5, 3, 0);
    if (chan == 1)
        DAC1->DHR12R1 = code;
    else
        DAC1->DHR12R2 = code;
    if (!(DAC1->CR & en))
    {
        DAC1->CR |= en;
        delay_us(20);
    }
    /* A tick can expire the lease during the enable delay. */
    if (!source_lease_allows())
        source_off();
}
static void dac(int chan, int32_t mv) /* chan 1 = PA4, 2 = PA5; mv < 0 switches it off */
{
    dac_now[chan] = mv < 0 ? -1 : mv;
    if (mv < 0)
    {
        RCC->AHB2ENR |= RCC_AHB2ENR_DAC1EN;
        (void)RCC->AHB2ENR;
        DAC1->CR &= ~(chan == 1 ? DAC_CR_EN1 : DAC_CR_EN2);
        pin_mode(GPIOA, chan == 1 ? 4 : 5, 3, 0);
        return;
    }
    dac_code(chan, (uint32_t)mv * 4095u / adc_vdda_mv());
}

/* ---------------------------------------------------------------- version 3: DAC S MOD, a shape on
 * SENSE */
static struct
{
    volatile int on;
    int kind;
    int32_t lo, hi;
    uint32_t ms, cyc, t0, done, vdda;
} dm;
static void dacmod_set(int32_t mv)
{
    DAC1->DHR12R1 = (uint32_t)mv * 4095u / dm.vdda;
    dac_now[1] = mv;
}
static void dacmod_tick(uint32_t now) /* every millisecond, from the tick */
{
    uint32_t t;
    if (!dm.on)
        return;
    t = now - dm.t0;
    if (dm.cyc && t >= dm.cyc * dm.ms)
    { /* done: back to the value at the start of a cycle, and hold it */
        dm.on = 0;
        dm.done = dm.cyc;
        dacmod_set(shape_between(dm.lo, dm.hi, shape_y(dm.kind, 0)));
        evt(EV_DACMOD, 0);
        return;
    }
    dacmod_set(shape_between(dm.lo, dm.hi, shape_y(dm.kind, shape_phase(t, dm.ms))));
    dm.done = t / dm.ms;
}
static void dacmod_stop(void)
{
    dm.on = 0;
}

/* A configured source lease is finite. Legacy V3 source commands remain usable
   until an operator first enables this optional rule for a native Pico session. */
static void source_off(void)
{
    if (target_sim_active)
    {
        target_sim_active = 0;
        target_sim_stop_pending = 1;
    }
    playback_cancel(&dac_s_play);
    dm.on = 0;
    TIM3->CR1 = 0;
    pwm.out = 0;
    pwm.mod = 0;
    gpu_z = 1;
    blip_active = 0;
    RCC->AHB2ENR |= RCC_AHB2ENR_DAC1EN;
    (void)RCC->AHB2ENR;
    b_output_cut(&HRTIM1->sCommonRegs.ODISR, &DAC1->CR, &GPIOA->MODER, HRTIM_ODISR_TA1ODIS,
                 DAC_CR_EN1 | DAC_CR_EN2);
    dac_now[1] = -1;
    dac_now[2] = -1;
    dac_s_code = 0u;
}
void fault_safe(void)
{
    /* The fault handler resets next; cut every physical source first. */
    b_output_cut(&HRTIM1->sCommonRegs.ODISR, &DAC1->CR, &GPIOA->MODER, HRTIM_ODISR_TA1ODIS,
                 DAC_CR_EN1 | DAC_CR_EN2);
}
static void source_lease_tick(uint32_t now)
{
    if (b_lease_expire(&source_lease, now))
    {
        /* A playlist ending on this exact lease tick is complete, not
           cancelled. Mark completion without writing a DAC sample. */
        if (dac_s_play.running &&
            (uint32_t)(now - dac_s_play.start_ms) >= dac_s_program.duration_ms)
        {
            uint16_t unused_code;
            (void)playback_step(&dac_s_program, &dac_s_play, now, &unused_code);
        }
        source_off();
    }
}
static int source_lease_allows(void)
{
    return b_lease_live(&source_lease, millis());
}
static void dac_s_program_tick(uint32_t now)
{
    uint16_t code;
    if (!dac_s_play.running)
        return;
    if (!source_lease_allows() || !playback_step(&dac_s_program, &dac_s_play, now, &code))
    {
        (void)b_lease_configure(&source_lease, now, 0u);
        source_off();
        return;
    }
    DAC1->DHR12R1 = code;
    dac_s_code = code;
    dac_now[1] = (int32_t)((uint32_t)code * adc_vdda_last() / 4095u);
}
static struct b_source_state source_snapshot(void)
{
    struct b_source_state state;
    state.gpu_high_impedance = (uint8_t)(gpu_z && !pwm.out);
    state.gpu_pin_analog = (uint8_t)(((GPIOA->MODER >> 16u) & 3u) == 3u);
    state.dac_s_off = (uint8_t)(dac_now[1] < 0 && (DAC1->CR & DAC_CR_EN1) == 0u);
    state.dac_g_off = (uint8_t)(dac_now[2] < 0 && (DAC1->CR & DAC_CR_EN2) == 0u);
    state.dac_pins_analog =
        (uint8_t)(((GPIOA->MODER >> 8u) & 3u) == 3u && ((GPIOA->MODER >> 10u) & 3u) == 3u);
    state.dac_modulation_off = (uint8_t)!dm.on;
    state.edge_capture_off = (uint8_t)!cap.on;
    state.adc_log_off = (uint8_t)(!log_busy() && !log_active_hint);
    state.latency_timer_off = (uint8_t)((TIM3->CR1 & TIM_CR1_CEN) == 0u);
    return state;
}

static void put_u32_full(uint32_t value)
{
    char digits[10];
    unsigned length = 0u;
    do
    {
        digits[length++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (length != 0u)
    {
        char one[2];
        one[0] = digits[--length];
        one[1] = 0;
        put(one);
    }
}
static void kv_u32_full(const char *key, uint32_t value)
{
    put(" ");
    put(key);
    put("=");
    put_u32_full(value);
}
static void dac_s_program_report(uint32_t just_started_lease_ms)
{
    struct playback_state state;
    uint32_t ready, crc, duration, remaining;
    uint16_t code;
    int32_t millivolts;
    __disable_irq();
    state = dac_s_play;
    ready = dac_s_program.committed;
    crc = ready ? dac_s_program.checksum : 0u;
    duration = ready ? dac_s_program.duration_ms : 0u;
    code = dac_s_code;
    millivolts = dac_now[1];
    remaining =
        source_lease.active && source_lease_allows() ? source_lease.deadline_ms - millis() : 0u;
    __enable_irq();
    ok();
    kvu("ready", ready);
    kvs("profile", "connected_b_dac_s");
    kvs("output_unit", "dac_code_12bit");
    kv_u32_full("crc", crc);
    kvu("segments", dac_s_program.count);
    kvu("duration_ms", duration);
    kv("running", state.running);
    kv("complete", state.complete);
    kv("cancelled", state.cancelled);
    kvu("segment", state.segment);
    kvu("elapsed_ms", state.elapsed_ms);
    kvu("sample_index", state.sample_index);
    kvu("updates", state.updates);
    kvu("dac_code", code);
    kv("source_lease_active", source_lease.active);
    kvu("source_lease_left_ms", remaining);
    if (just_started_lease_ms != 0u)
        kvu("source_lease_ms", just_started_lease_ms);
    kv("dac_s_mv", millivolts);
    kv("out", state.running && millivolts >= 0);
    done();
}
static int dac_s_program_command(char **args, int count, const struct b_source_state *source)
{
    uint32_t value[9];
    unsigned index;
    struct playback_segment segment;
    if (eq(args[0], "DAC_S_PROGRAM?") && count == 1)
    {
        dac_s_program_report(0u);
        return 1;
    }
    if (eq(args[0], "DAC_S_STOP") && count == 1)
    {
        __disable_irq();
        (void)b_lease_configure(&source_lease, millis(), 0u);
        source_off();
        __enable_irq();
        ok();
        kvs("dac_s_program", "stopped");
        kv("running", 0);
        kv("out", 0);
        kv("dac_s_mv", -1);
        kv("source_lease_active", 0);
        done();
        return 1;
    }
    if (eq(args[0], "DAC_S_RUN_PROGRAM") && count == 2)
    {
        uint16_t initial_code;
        if (!acquisition_parse_u32(args[1], &value[0]) || value[0] < 100u || value[0] > 30000u ||
            !b_source_is_passive(source) || dac_s_play.running || !dac_s_program.committed ||
            dac_s_program.duration_ms > value[0])
        {
            err("dac_s_start_denied");
            return 1;
        }
        __disable_irq();
        if (!playback_start(&dac_s_program, &dac_s_play, millis(), value[0]))
        {
            __enable_irq();
            err("dac_s_start_denied");
            return 1;
        }
        (void)b_lease_configure(&source_lease, millis(), value[0]);
        if (!playback_step(&dac_s_program, &dac_s_play, millis(), &initial_code))
        {
            source_off();
            __enable_irq();
            err("dac_s_start_denied");
            return 1;
        }
        dac_code(1, initial_code);
        dac_s_code = initial_code;
        dac_now[1] = (int32_t)((uint32_t)initial_code * adc_vdda_last() / 4095u);
        __enable_irq();
        dac_s_program_report(value[0]);
        return 1;
    }
    if (!(eq(args[0], "DAC_S_WAVE_TABLE_BEGIN") || eq(args[0], "DAC_S_WAVE_TABLE_SET") ||
          eq(args[0], "DAC_S_WAVE_TABLE_COMMIT") || eq(args[0], "DAC_S_PROGRAM_BEGIN") ||
          eq(args[0], "DAC_S_PROGRAM_SEG") || eq(args[0], "DAC_S_PROGRAM_COMMIT")))
        return 0;
    if (!b_source_is_passive(source) || dac_s_play.running)
    {
        err("dac_s_config_busy");
        return 1;
    }
    if (eq(args[0], "DAC_S_WAVE_TABLE_BEGIN") && count == 3)
    {
        if (!acquisition_parse_u32(args[1], &value[0]) ||
            !acquisition_parse_u32(args[2], &value[1]) ||
            !playback_table_begin(&dac_s_program, value[0], value[1]))
        {
            err("dac_s_table_denied");
            return 1;
        }
        ok();
        kvs("dac_s_table", "begin");
        kvu("bank", value[0]);
        kvu("points", value[1]);
        done();
        return 1;
    }
    if (eq(args[0], "DAC_S_WAVE_TABLE_SET") && count == 4)
    {
        for (index = 0u; index < 3u; ++index)
            if (!acquisition_parse_u32(args[index + 1u], &value[index]))
            {
                err("syntax");
                return 1;
            }
        if (!playback_table_set(&dac_s_program, value[0], value[1], value[2]))
        {
            err("dac_s_table_denied");
            return 1;
        }
        ok();
        kvs("dac_s_table", "set");
        kvu("bank", value[0]);
        kvu("index", value[1]);
        kvu("code", value[2]);
        done();
        return 1;
    }
    if (eq(args[0], "DAC_S_WAVE_TABLE_COMMIT") && count == 3)
    {
        if (!acquisition_parse_u32(args[1], &value[0]) ||
            !acquisition_parse_u32(args[2], &value[1]) ||
            !playback_table_commit(&dac_s_program, value[0], value[1]))
        {
            err("dac_s_table_crc_or_state");
            return 1;
        }
        ok();
        kvs("dac_s_table", "committed");
        kvu("bank", value[0]);
        kv_u32_full("crc", value[1]);
        done();
        return 1;
    }
    if (eq(args[0], "DAC_S_PROGRAM_BEGIN") && count == 2)
    {
        if (!acquisition_parse_u32(args[1], &value[0]) ||
            !playback_program_begin(&dac_s_program, value[0]))
        {
            err("dac_s_program_denied");
            return 1;
        }
        ok();
        kvs("dac_s_program", "begin");
        kvu("count", value[0]);
        done();
        return 1;
    }
    if (eq(args[0], "DAC_S_PROGRAM_SEG") && count == 10)
    {
        for (index = 0u; index < 9u; ++index)
            if (!acquisition_parse_u32(args[index + 1u], &value[index]))
            {
                err("syntax");
                return 1;
            }
        memset(&segment, 0, sizeof(segment));
        segment.bank = value[1];
        segment.period_ms = value[2];
        segment.low = value[3];
        segment.high = value[4];
        segment.phase = value[5];
        segment.interpolation = value[6];
        segment.repetitions = value[7];
        segment.duration_ms = value[8];
        if (!playback_segment_set(&dac_s_program, value[0], &segment))
        {
            err("dac_s_segment_denied");
            return 1;
        }
        ok();
        kvs("dac_s_program", "segment");
        kvu("index", value[0]);
        done();
        return 1;
    }
    if (eq(args[0], "DAC_S_PROGRAM_COMMIT") && count == 1)
    {
        if (!playback_program_commit(&dac_s_program))
        {
            err("dac_s_program_crc_or_state");
            return 1;
        }
        dac_s_program_report(0u);
        return 1;
    }
    err("dac_s_syntax");
    return 1;
}

static int src_of(const char *s)
{
    return eq(s, "LINE") ? 2 : eq(s, "OUT") ? 1 : eq(s, "GPU") ? 0 : -1;
} /* comparator number; 0 = the pin PA5 */

static int adc_ch(const char *name, ADC_TypeDef **a, int *ch)
{
    unsigned i;
    static const struct
    {
        const char *n;
        int adc, ch;
    } T[] = {{"LINE", 2, 4}, {"OUT", 1, 2},   {"DUMMY", 1, 1}, {"CTRL", 1, 15},
             {"V18", 1, 14}, {"DACG", 2, 13}, {"DACS", 2, 17}, {"VREF", 1, 18}};
    for (i = 0; i < sizeof T / sizeof T[0]; i++)
        if (eq(name, T[i].n))
        {
            *a = T[i].adc == 1 ? ADC1 : ADC2;
            *ch = T[i].ch;
            return 1;
        }
    return 0;
}
static int duty_src(const char *s)
{
    int c = src_of(s);
    return c > 0 ? c : 0;
} /* LOG DUTY: LINE or OUT (comparators) */
static const log_hooks_t LOG_HOOKS = {adc_ch, duty_src, 0};
static int busy_word(const char *w) /* what an ADC or DUTY record (LOG) holds */
{
    return eq(w, "ADC") || eq(w, "MET") || eq(w, "CAP") || eq(w, "DLY") || eq(w, "WATCH") ||
           eq(w, "SCOPE") || eq(w, "SWEEP") || eq(w, "LAT");
}
static void
glitch_arm(void) /* TIM4 channel 1 captures a falling edge of the control line (COMP4) */
{
    comp_set(4, 2);
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM4EN;
    TIM4->CR1 = 0;
    TIM4->TISEL = 4;
    TIM4->CCMR1 = TIM_CCMR1_CC1S_0;
    TIM4->CCER = TIM_CCER_CC1P | TIM_CCER_CC1E;
    TIM4->ARR = 0xFFFF;
    TIM4->EGR = TIM_EGR_UG;
    TIM4->CR1 = TIM_CR1_CEN;
    delay_us(300);
    TIM4->SR = 0;
}
static void latency(int falling, int32_t sel, uint32_t timeout_us)
{
    uint32_t at, wraps, t0, got, cap1, seen_match, counts;
    /* TIM3 runs free at 170 MHz. Channel 2 (PA4) goes high at a compare match: the step on SENSE.
       Channel 1 captures the edge of LINE through COMP2. The difference is the delay, 5.88 ns per
       count. */
    dacmod_stop();
    dac(1, -1);
    comp_thr(2, sel);
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM3EN;
    TIM3->CR1 = 0;
    TIM3->PSC = 0;
    TIM3->ARR = 0xFFFF;
    TIM3->TISEL = 2;
    TIM3->CCMR1 = TIM_CCMR1_CC1S_0 | (4u << TIM_CCMR1_OC2M_Pos); /* channel 2 forced low for now */
    TIM3->CCER = TIM_CCER_CC2E | TIM_CCER_CC1E | (falling ? TIM_CCER_CC1P : 0);
    TIM3->EGR = TIM_EGR_UG;
    pin_mode(GPIOA, 4, 2, 2);
    TIM3->CR1 = TIM_CR1_CEN;
    delay_us(200);
    __disable_irq();
    at = (TIM3->CNT + 4000u) & 0xFFFFu;
    TIM3->CCR2 = at;
    TIM3->CCMR1 =
        TIM_CCMR1_CC1S_0 | (1u << TIM_CCMR1_OC2M_Pos); /* go high at the match and stay high */
    TIM3->SR = 0;
    __enable_irq();
    wraps = 0;
    t0 = DWT->CYCCNT;
    got = 0;
    cap1 = 0;
    seen_match = 0;
    while ((uint32_t)(DWT->CYCCNT - t0) < timeout_us * (HCLK_HZ / 1000000u))
    {
        uint32_t sr = TIM3->SR;
        if (sr & TIM_SR_CC2IF)
            seen_match = 1;
        if (sr & TIM_SR_UIF)
        {
            TIM3->SR = ~TIM_SR_UIF;
            if (seen_match)
                wraps++;
        }
        if (seen_match && (sr & TIM_SR_CC1IF))
        {
            cap1 = TIM3->CCR1;
            got = 1;
            break;
        }
        if (!seen_match && (sr & TIM_SR_CC1IF))
            TIM3->SR = ~TIM_SR_CC1IF; /* an edge before the step does not count */
    }
    dac_now[1] = 3300; /* PA4 now stands at 3.3 V until the next DAC S */
    if (!got)
    {
        err("timeout");
        return;
    }
    counts = ((cap1 - at) & 0xFFFFu);
    if (wraps && cap1 < at)
        wraps--; /* that overflow is already inside the wrapped difference */
    counts += wraps * 65536u;
    ok();
    kv("ns", (int32_t)udiv64((uint64_t)counts * 1000000000u, HCLK_HZ));
    kv("counts", (int32_t)counts);
    done();
}

/* ---------------------------------------------------------------- GPU stand-in: faults on purpose
 */
static void gpu_sources(int level) /* as LEVEL in hrpwm.c: both registers are preloaded */
{
    if (level == 1)
    {
        TA.RSTx1R = 0;
        TA.SETx1R = HRTIM_SET1R_PER;
    }
    else if (level == 0)
    {
        TA.SETx1R = 0;
        TA.RSTx1R = HRTIM_RST1R_CMP1 | HRTIM_RST1R_PER;
    }
    else
    {
        TA.SETx1R = HRTIM_SET1R_PER;
        TA.RSTx1R = HRTIM_RST1R_CMP1;
    }
}
static int next_period(void) /* waits for the next period boundary of the timer */
{
    uint32_t guard = 4000000u;
    TA.TIMxICR = HRTIM_TIMICR_RSTC;
    while (!(TA.TIMxISR & HRTIM_TIMISR_RST))
    {
        if (!--guard)
            return 0;
        if ((guard & 1023u) == 0u)
        {
            b_acq_feed();
            if (!source_lease_allows())
                return 0;
        }
    }
    return 1;
}
/* Exactly n periods are different, then the old signal again. kind 0: compare value v; 1: low; 2:
 * high. */
static int gpu_blip(int kind, uint32_t v, uint32_t n)
{
    int good = 1;
    uint32_t i;
    if (source_lease.enforced)
    {
        int previous_mod;
        /* Permit SysTick between periods, so lease expiry can gate PA8.
           The old all-IRQ-masked path remains for the V3 default mode. */
        __disable_irq();
        previous_mod = pwm.mod;
        pwm.mod = 0;
        blip_active = 1;
        __enable_irq();
        good = next_period() && source_lease_allows();
        if (good)
        {
            __disable_irq();
            if (kind == 0)
                TA.CMP1xR = v;
            else
                gpu_sources(kind == 2);
            __enable_irq();
        }
        for (i = 0u; i < n && good; ++i)
            good = next_period() && source_lease_allows();
        if (good)
        {
            __disable_irq();
            if (source_lease_allows())
            {
                if (kind == 0)
                    TA.CMP1xR = pwm.cmp;
                else
                    gpu_sources(pwm.level);
                pwm.mod = previous_mod;
                blip_active = 0;
            }
            else
                good = 0;
            __enable_irq();
        }
        if (!good || !source_lease_allows())
        {
            source_off();
            return 0;
        }
        return 1;
    }
    __disable_irq();
    good = good && next_period(); /* a fresh period: time to write before the next boundary */
    if (kind == 0)
        TA.CMP1xR = v;
    else
        gpu_sources(kind == 2);
    for (i = 0; i < n && good; i++)
        good = good && next_period(); /* the n-th of these periods has begun */
    if (kind == 0)
        TA.CMP1xR = pwm.cmp;
    else
        gpu_sources(pwm.level);
    __enable_irq();
    return good;
}

/* ---------------------------------------------------------------- answers */
static int watch_src; /* what the running edge timer looks at: 0 = PA5 */
static int cap_begin(int src, int ti2, int fall_a, int fall_b, int32_t sel, uint32_t trig)
{
    if (src == 0)
    {
        if (dac_now[2] >= 0)
            return 0;             /* PA5 is the DAC output right now */
        pin_mode(GPIOA, 5, 2, 1); /* TIM2 channel 1 reads the PWM IN wire */
    }
    else
        comp_thr(src, sel);
    if (ti2)
        comp_thr(ti2, sel);
    watch_src = src;
    cap_start(src, ti2, fall_a, fall_b, trig);
    return 1;
}
static void cap_end(void)
{
    cap_stop();
    if (watch_src == 0 && dac_now[2] < 0)
        pin_mode(GPIOA, 5, 3, 0);
}

enum
{
    TARGET_SIM_IDLE = 0,
    TARGET_SIM_RUNNING = 1,
    TARGET_SIM_SUCCESS = 2,
    TARGET_SIM_EXPIRED = 3,
    TARGET_SIM_CAPTURE_LOSS = 4,
    TARGET_SIM_CANCELLED = 5
};

static void target_sim_shutdown(uint32_t result, uint32_t loss)
{
    target_sim_result = result;
    target_sim_loss = loss;
    target_sim_active = 0;
    target_sim_stop_pending = 0;
    cap_end();
    (void)b_lease_configure(&source_lease, millis(), 0u);
    source_off();
}

static void target_sim_poll(void)
{
    uint32_t total;
    uint32_t added;
    uint32_t index;
    uint32_t period;
    uint32_t high;
    enum b_target_sim_result result;

    if (target_sim_stop_pending)
    {
        target_sim_stop_pending = 0;
        cap_end();
        if (target_sim_result == TARGET_SIM_RUNNING)
            target_sim_result = TARGET_SIM_EXPIRED;
        return;
    }
    if (!target_sim_active)
        return;
    if (!source_lease_allows())
    {
        target_sim_shutdown(TARGET_SIM_EXPIRED, 0u);
        return;
    }
    if (target_sim.success)
        return;
    if (!cap.on || cap.miss || cap.extra || cap.ovf || cap.gaps)
    {
        target_sim_shutdown(TARGET_SIM_CAPTURE_LOSS, cap.miss | cap.extra | cap.ovf | cap.gaps);
        return;
    }
    total = cap.per.n;
    added = total - target_sim_read_periods;
    if (added > cap.sn || added > SNAPN)
    {
        target_sim_shutdown(TARGET_SIM_CAPTURE_LOSS, 1u);
        return;
    }
    for (index = cap.sn - added; index < cap.sn; ++index)
    {
        if (!cap_snap(index, &period, &high))
        {
            target_sim_shutdown(TARGET_SIM_CAPTURE_LOSS, 2u);
            return;
        }
        result = b_target_sim_feed(&target_sim, period, high);
        if (result == B_TARGET_SIM_INVALID)
        {
            target_sim_shutdown(TARGET_SIM_CAPTURE_LOSS, 4u);
            return;
        }
        if (result == B_TARGET_SIM_SUCCESS)
        {
            target_sim_read_periods = total;
            cap_end();
            if (cap.miss || cap.extra || cap.ovf || cap.gaps)
            {
                target_sim_shutdown(TARGET_SIM_CAPTURE_LOSS,
                                    cap.miss | cap.extra | cap.ovf | cap.gaps);
                return;
            }
            dac(1, (int32_t)target_sim.config.response_mv);
            __disable_irq();
            if (!target_sim_active || !source_lease_allows() || dac_now[1] < 0)
            {
                __enable_irq();
                target_sim_shutdown(TARGET_SIM_EXPIRED, 0u);
                return;
            }
            target_sim_result = TARGET_SIM_SUCCESS;
            __enable_irq();
            return;
        }
    }
    target_sim_read_periods = total;
}

static void target_sim_report(void)
{
    ok();
    kvs("mode", "line_to_sense_target_emulator");
    kv("configured", target_sim_configured);
    kv("active", target_sim_active);
    kvu("result", target_sim_result);
    kvu("attempts", target_sim.attempts);
    kvu("periods", target_sim.periods);
    kv("matched", target_sim.success);
    kvu("loss", target_sim_loss);
    kv("dac_s_mv", dac_now[1]);
    kvu("lease_left_ms",
        source_lease.active && source_lease_allows() ? source_lease.deadline_ms - millis() : 0u);
    done();
}

static void target_sim_attempt_report(uint32_t index, const struct b_target_sim_attempt *record)
{
    ok();
    kvs("mode", "line_to_sense_target_emulator");
    kvu("index", index);
    kvu("count", record->count);
    kvu("per_min", record->period_min_ticks);
    kvu("per_max", record->period_max_ticks);
    kvu("per_sum", record->period_sum_ticks);
    kvu("hi_min", record->high_min_ticks);
    kvu("hi_max", record->high_max_ticks);
    kvu("hi_sum", record->high_sum_ticks);
    done();
}

static int target_sim_command(char **args, int count, const struct b_source_state *source)
{
    uint32_t value[9];
    uint32_t index;
    uint32_t vdda_mv;
    struct b_target_sim_config proposed;

    if (eq(args[0], "TARGET_SIM?") && count == 1)
    {
        target_sim_report();
        return 1;
    }
    if (eq(args[0], "TARGET_SIM_ATTEMPT?") && count == 2)
    {
        const struct b_target_sim_attempt *record;

        if (!acquisition_parse_u32(args[1], &value[0]))
        {
            err("target_sim_attempt_missing");
            return 1;
        }
        record = b_target_sim_get_attempt(&target_sim, value[0]);
        if (record == NULL)
        {
            err("target_sim_attempt_missing");
            return 1;
        }
        target_sim_attempt_report(value[0], record);
        return 1;
    }
    if (eq(args[0], "TARGET_SIM_STOP") && count == 1)
    {
        if (target_sim_active || target_sim_stop_pending)
            target_sim_shutdown(TARGET_SIM_CANCELLED, 0u);
        target_sim_report();
        return 1;
    }
    if (eq(args[0], "TARGET_SIM_CONFIG"))
    {
        if (count != 10 || target_sim_active || !b_source_is_passive(source) || b_acq_busy())
        {
            err("target_sim_config_denied");
            return 1;
        }
        for (index = 0u; index < 9u; ++index)
        {
            if (!acquisition_parse_u32(args[index + 1u], &value[index]))
            {
                err("target_sim_config_denied");
                return 1;
            }
        }
        proposed.period_min_ticks = value[0];
        proposed.period_max_ticks = value[1];
        proposed.high_min_ticks = value[2];
        proposed.high_max_ticks = value[3];
        proposed.match_periods = value[4];
        proposed.release_periods = value[5];
        proposed.success_attempt = value[6];
        proposed.baseline_mv = value[7];
        proposed.response_mv = value[8];
        if (!b_target_sim_config_valid(&proposed))
        {
            err("target_sim_config_denied");
            return 1;
        }
        target_sim_config = proposed;
        target_sim_configured = 1;
        /* A new plan must not expose the preceding run's measurements. */
        target_sim.attempts = 0u;
        target_sim_result = TARGET_SIM_IDLE;
        target_sim_loss = 0u;
        target_sim_report();
        return 1;
    }
    if (eq(args[0], "TARGET_SIM_RUN") && count == 2)
    {
        if (!target_sim_configured || target_sim_active || b_acq_busy() ||
            !b_source_is_passive(source) || !acquisition_parse_u32(args[1], &value[0]) ||
            value[0] < 100u || value[0] > 30000u)
        {
            err("target_sim_start_denied");
            return 1;
        }
        vdda_mv = adc_vdda_mv();
        if (vdda_mv < 1800u || vdda_mv > 3600u || target_sim_config.baseline_mv > vdda_mv ||
            target_sim_config.response_mv > vdda_mv ||
            !b_target_sim_init(&target_sim, &target_sim_config))
        {
            err("target_sim_start_denied");
            return 1;
        }
        __disable_irq();
        (void)b_lease_configure(&source_lease, millis(), value[0]);
        __enable_irq();
        dac(1, (int32_t)target_sim_config.baseline_mv);
        if (dac_now[1] < 0 || !source_lease_allows() || !cap_begin(2, 0, 0, 1, 600, 0u))
        {
            target_sim_shutdown(TARGET_SIM_CAPTURE_LOSS, 8u);
            err("target_sim_start_denied");
            return 1;
        }
        target_sim_read_periods = 0u;
        target_sim_loss = 0u;
        target_sim_stop_pending = 0;
        target_sim_result = TARGET_SIM_RUNNING;
        target_sim_active = 1;
        target_sim_report();
        return 1;
    }
    return 0;
}
static void
run_for(uint32_t ms) /* to the CPU cycle (the 1 ms tick would make it up to 1 ms short) */
{
    uint32_t t0 = DWT->CYCCNT,
             len = ms * (HCLK_HZ / 1000u); /* up to 5 s: the cycle counter wraps at 25 s */
    while ((uint32_t)(DWT->CYCCNT - t0) < len)
        cap_poll(1024);
}

static void command(char *line)
{
    char *a[12];
    int n = tokens(line, a, 12);
    int32_t x, y, z;
    uint32_t u, w;
    adc_stat_t st;
    meter_t m;
    struct b_source_state source;
    if (!n)
        return;
    source = source_snapshot();
    if (eq(a[0], "SOURCE_LEASE") && n == 2)
    {
        if (b_acq_busy())
        {
            err("acq_busy");
            return;
        }
        if (!to_int(a[1], &x) || x < 0 || x > 30000 || (x != 0 && x < 100))
        {
            err("range");
            return;
        }
        if (dac_s_play.running && x != 0)
        {
            err("dac_s_program_busy");
            return;
        }
        if (target_sim_active && x != 0)
        {
            err("target_sim_busy");
            return;
        }
        if (x == 0)
        {
            __disable_irq();
            (void)b_lease_configure(&source_lease, millis(), 0u);
            if (target_sim_active)
                target_sim_result = TARGET_SIM_CANCELLED;
            source_off();
            __enable_irq();
            ok();
            kv("source_lease_ms", 0);
            kv("source_lease_active", 0);
            done();
            return;
        }
        __disable_irq();
        (void)b_lease_configure(&source_lease, millis(), (uint32_t)x);
        __enable_irq();
        ok();
        kv("source_lease_ms", x);
        kv("source_lease_active", 1);
        done();
        return;
    }
    if (target_sim_command(a, n, &source))
        return;
    if (target_sim_active &&
        !(eq(a[0], "ID?") || eq(a[0], "ST?") || eq(a[0], "CAPS?") || eq(a[0], "HEALTH?")))
    {
        err("target_sim_busy");
        return;
    }
    if (b_acq_command(a, n, &source))
        return;
    if (b_acq_busy() && !(eq(a[0], "ID?") || eq(a[0], "ST?")))
    {
        err("acq_busy");
        return;
    }
    if (dac_s_program_command(a, n, &source))
        return;
    if (dac_s_play.running &&
        !(eq(a[0], "ID?") || eq(a[0], "ST?") || eq(a[0], "CAPS?") || eq(a[0], "HEALTH?")))
    {
        err("dac_s_program_busy");
        return;
    }
    /* A raw register write can bypass the lease gate; keep it only in the
       untouched V2-compatible default mode. */
    if (source_lease.enforced && eq(a[0], "WR"))
    {
        err("source_lease_enforced");
        return;
    }
    if (b_command_requires_source_lease((const char *const *)a, n) && !source_lease_allows())
    {
        err("source_lease_expired");
        return;
    }
    if (log_busy() && busy_word(a[0]))
    {
        err("busy");
        return;
    }
    if (cap.on && !(eq(a[0], "WATCH?") || eq(a[0], "WATCH") || eq(a[0], "GPU") || eq(a[0], "DAC") ||
                    eq(a[0], "ID?") || eq(a[0], "ST?") || eq(a[0], "RD")))
    {
        err("busy");
        return;
    }
    if (eq(a[0], "GPU") && n >= 2)
    {
        if ((eq(a[1], "BLIP") || eq(a[1], "GAP") || (eq(a[1], "OUT") && n > 2 && !eq(a[2], "Z"))) &&
            !source_lease_allows())
        {
            err("source_lease_expired");
            return;
        }
        if (eq(a[1], "BLIP") && n == 4 && to_int(a[3], &y) && y >= 1 && y <= 10000)
        {
            int kind = eq(a[2], "L") ? 1 : eq(a[2], "H") ? 2 : 0;
            x = 0;
            if (kind == 0 && (!to_int(a[2], &x) || x < 96 || x > (int32_t)pwm.per - 96))
            {
                err("range");
                return;
            }
            if (!gpu_blip(kind, (uint32_t)x, (uint32_t)y))
            {
                err("timeout");
                return;
            }
            ok();
            kvs("blip", a[2]);
            kv("n", y);
            done();
            return;
        }
        if (eq(a[1], "GAP") && n == 4 && to_int(a[2], &x) && x >= 1 && x <= 5000000)
        {
            uint32_t t0 = DWT->CYCCNT,
                     len = (uint32_t)x *
                           (HCLK_HZ / 1000000u); /* up to 5 s: the cycle counter wraps at 25 s */
            int lease_lost = 0;
            gpu_sources(eq(a[3], "1"));
            while ((uint32_t)(DWT->CYCCNT - t0) < len)
            {
                cap_poll(1024); /* a running edge timer is served meanwhile */
                if (!source_lease_allows())
                {
                    lease_lost = 1;
                    break;
                }
            }
            __disable_irq();
            if (!lease_lost && source_lease_allows())
                gpu_sources(pwm.level);
            else
                lease_lost = 1;
            __enable_irq();
            if (lease_lost || !source_lease_allows())
            {
                source_off();
                err("source_lease_expired");
                return;
            }
            ok();
            kv("gap", x);
            kvs("level", a[3]);
            done();
            return;
        }
        if (eq(a[1], "OUT") && n > 2)
        {
            if (!eq(a[2], "Z"))
                dac(2, -1);
            gpu_z = eq(a[2], "Z");
        } /* never the DAC and the timer on the same wire */
        if (!hrpwm_cmd(a + 1, n - 1))
            err("unknown");
        if (!source_lease_allows())
            source_off();
        return;
    }
    if (common_cmd(a, n))
        return;
    if (log_cmd(a, n, &LOG_HOOKS))
    {
        if (eq(a[0], "LOG") && n >= 2)
            log_active_hint = !eq(a[1], "STOP");
        return;
    }
    if (health_cmd(a, n))
        return;
    if (eq(a[0], "ID?"))
    {
        ok();
        kvs("fw", "tester");
        kv("ver", VER);
        kvs("clk", clk_name);
        kv("hclk", (int32_t)HCLK_HZ);
        kvs("rst", rst_name);
        kv("dll", dll_ok);
        kv("crash", crashed);
        kv("loader", (uint32_t)vectors != 0x08000000u);
        kvu("baud", uart_boot_baud);
        kvs("ext", "weact_stm32g474ceu6_target_sim_dev");
        kvs("profile", "dual_mode");
        kv("acq", 1);
        done();
    }
    else if (eq(a[0], "ST?"))
    {
        ok();
        kvs("out", gpu_z ? "Z" : pwm.out ? "1" : "0");
        kvs("level", pwm.level < 0 ? "P" : pwm.level ? "1" : "0");
        kvu("per", pwm.per);
        kvu("cmp", pwm.cmp);
        kv("mod", pwm.mod);
        kv("dacs", dac_now[1]);
        kv("dacg", dac_now[2]);
        kvu("vdda", b_acq_busy() ? adc_vdda_last() : adc_vdda_mv());
        kv("watch", cap.on);
        kvu("up", millis());
        kv("smod", dm.on);
        kv("target_sim", target_sim_active);
        kvu("target_sim_result", target_sim_result);
        kv("source_lease_enforced", source_lease.enforced);
        kv("source_lease_active", source_lease.active);
        kvu("source_lease_left_ms", source_lease.active && source_lease_allows()
                                        ? source_lease.deadline_ms - millis()
                                        : 0u);
        b_acq_status_suffix(&source);
        done();
    }
    else if (eq(a[0], "DAC") && n >= 4 && eq(a[1], "S") && eq(a[2], "MOD"))
    {
        int k;
        int32_t c = 0;
        /* DAC S MOD shape lo_mv hi_mv ms [cycles] | DAC S MOD OFF: the shape on SENSE, updated
         * every millisecond */
        if (n == 4 && eq(a[3], "OFF"))
        {
            dacmod_stop();
            ok();
            kvs("smod", "OFF");
            kv("mv", dac_now[1]);
            done();
            return;
        }
        if (!source_lease_allows())
        {
            err("source_lease_expired");
            return;
        }
        k = shape_of(a[3]);
        if (n < 7 || !to_int(a[4], &x) || !to_int(a[5], &y) || !to_int(a[6], &z) ||
            (n > 7 && !to_int(a[7], &c)))
        {
            err("syntax");
            return;
        }
        if (k == SH_NONE || k == SH_RAMP || k == SH_DITH || k == SH_TAB || x < 0 || x > 3300 ||
            y < 0 || y > 3300 || z < 1 || c < 0 ||
            (uint64_t)(uint32_t)c * (uint32_t)z > 0x7FFFFFFFu)
        {
            err("range");
            return;
        }
        TIM3->CR1 = 0;
        dacmod_stop();
        dac(1, x);
        __disable_irq();
        dm.kind = k;
        dm.lo = x;
        dm.hi = y;
        dm.ms = (uint32_t)z;
        dm.cyc = (uint32_t)c;
        dm.done = 0;
        dm.vdda = adc_vdda_last();
        dm.t0 = millis();
        dm.on = 1;
        __enable_irq();
        if (!source_lease_allows())
        {
            source_off();
            err("source_lease_expired");
            return;
        }
        evt(EV_DACMOD, k);
        ok();
        kvs("smod", a[3]);
        done();
    }
    else if (eq(a[0], "DAC") && n == 3 && (eq(a[1], "S") || eq(a[1], "G")))
    {
        int g = eq(a[1], "G");
        if (eq(a[2], "OFF"))
            x = -1;
        else if (!to_int(a[2], &x) || x < 0 || x > 3300)
        {
            err("range");
            return;
        }
        if (x >= 0 && !source_lease_allows())
        {
            err("source_lease_expired");
            return;
        }
        if (g && x >= 0)
        {
            pwm.out = 0;
            gpu_z = 1;
            pin_mode(GPIOA, 8, 3, 0);
        } /* timer pin Hi-Z before the DAC drives the same wire */
        if (!g)
        {
            TIM3->CR1 = 0;
            dacmod_stop();
        }
        dac(g ? 2 : 1, x);
        if (x >= 0 && !source_lease_allows())
        {
            source_off();
            err("source_lease_expired");
            return;
        }
        ok();
        kvs("dac", a[1]);
        kvs("mv", a[2]);
        done();
    }
    else if (eq(a[0], "SWEEP") && n == 6 && (eq(a[1], "S") || eq(a[1], "G")) && to_int(a[2], &x) &&
             to_int(a[3], &y) && to_int(a[4], &z))
    {
        /* the DAC walks from x to y millivolts, one code every z microseconds, until LINE (COMP2)
         * changes */
        int g = eq(a[1], "G"), chan = g ? 2 : 1;
        int32_t sel;
        uint32_t vdda;
        int32_t c, c1, step;
        int was, hit;
        if (!source_lease_allows())
        {
            err("source_lease_expired");
            return;
        }
        if (!to_int(a[5], &sel) || !sel_ok(sel) || x < 0 || x > 3300 || y < 0 || y > 3300 ||
            z < 20 || z > 100000)
        {
            err("range");
            return;
        }
        if (g)
        {
            pwm.out = 0;
            gpu_z = 1;
            pin_mode(GPIOA, 8, 3, 0);
        }
        else
        {
            TIM3->CR1 = 0;
            dacmod_stop();
        }
        vdda = adc_vdda_mv();
        c = x * 4095 / (int32_t)vdda;
        c1 = y * 4095 / (int32_t)vdda;
        step = c1 >= c ? 1 : -1;
        comp_thr(2, sel);
        dac_code(chan, (uint32_t)c);
        delay_ms(3);
        was = comp_out(2);
        hit = 0;
        for (;;)
        {
            b_acq_feed();
            delay_us((uint32_t)z);
            if (!source_lease_allows())
            {
                source_off();
                err("source_lease_expired");
                return;
            }
            if (comp_out(2) != was)
            {
                hit = 1;
                break;
            }
            if (c == c1)
                break;
            c += step;
            dac_code(chan, (uint32_t)c);
            if (!source_lease_allows())
            {
                source_off();
                err("source_lease_expired");
                return;
            }
        }
        dac_now[chan] = c * (int32_t)vdda / 4095;
        if (!source_lease_allows())
        {
            source_off();
            err("source_lease_expired");
            return;
        }
        ok();
        kv("hit", hit);
        kv("mv", dac_now[chan]);
        kv("code", c);
        kv("from", was);
        done();
    }
    else if (eq(a[0], "ADC") && (n == 3 || n == 4) && to_int(a[2], &x))
    { /* ADC ch n [smp]: smp 0..7, sampling time */
        ADC_TypeDef *adc;
        int ch;
        y = -1;
        if (!adc_ch(a[1], &adc, &ch) || (n == 4 && (!to_int(a[3], &y) || y < 0 || y > 7)))
        {
            err("syntax");
            return;
        }
        if (x > 200000)
            x = 200000;
        adc_vdda_mv();
        adc_stats_smp(adc, ch, x, y, &st);
        ok();
        kv("min", st.min);
        kv("mean", st.mean);
        kv("max", st.max);
        kv("mid", st.mid_ppm);
        kv("p1", st.p1);
        kv("p99", st.p99);
        done();
    }
    else if (eq(a[0], "SCOPE") && n >= 3 && to_int(a[2], &x) && x >= 1 && x <= (int32_t)SCOPE_MAX)
    {
        ADC_TypeDef *adc;
        int ch;
        uint32_t vdda, got;
        y = 0;
        if (!adc_ch(a[1], &adc, &ch) || (n > 3 && (!to_int(a[3], &y) || y < 0 || y > 7)))
        {
            err("syntax");
            return;
        }
        vdda = adc_vdda_mv();
        got = scope_run(adc, ch, (uint32_t)x, y);
        ok();
        kvu("n", got);
        kvu("dt_ps", scope_dt_ps(y));
        kvu("vdda", vdda);
        done();
    }
    else if (eq(a[0], "SDUMP") && n == 3 && to_int(a[1], &x) && to_int(a[2], &y) && x >= 0 &&
             y >= 1 && y <= 32)
    {
        char b[4];
        int32_t i;
        int k;
        uint32_t v;
        b[3] = 0; /* three hex digits per sample, 12 bits */
        ok();
        put(" d=");
        for (i = 0; i < y; i++)
        {
            v = scope_get((uint32_t)(x + i));
            for (k = 0; k < 3; k++)
                b[k] = "0123456789ABCDEF"[(v >> (8u - 4u * (unsigned)k)) & 15u];
            put(b);
        }
        done();
    }
    else if (eq(a[0], "MET") && n == 4 && to_int(a[2], &x) && to_int(a[3], &y) && sel_ok(x) &&
             y > 0 && y <= 5000)
    {
        int c = src_of(a[1]);
        if (c < 1)
        {
            err("syntax");
            return;
        }
        meter_run(c, x, (uint32_t)y, &m);
        ok();
        kv("f_mHz", (int32_t)m.f_mhz);
        kv("duty_ppm", (int32_t)m.duty_ppm);
        kvu("edges", m.edges);
        kvu("f_Hz", m.f_hz);
        done();
    }
    else if (eq(a[0], "CAP") && n == 4 && to_int(a[2], &x) && to_int(a[3], &y) && sel_ok(x) &&
             y > 0 && y <= 5000)
    {
        int c = src_of(a[1]);
        if (c < 0)
        {
            err("syntax");
            return;
        }
        if (!cap_begin(c, 0, 0, 1, x, 0))
        {
            err("state");
            return;
        }
        run_for((uint32_t)y);
        cap_end();
        cap_reply();
    }
    else if (eq(a[0], "DLY") && n == 6 && to_int(a[4], &x) && to_int(a[5], &y) && sel_ok(x) &&
             y > 0 && y <= 5000)
    {
        int r = src_of(a[1]), s = src_of(a[2]), fall = eq(a[3], "F");
        if (r < 0 || s < 1 || r == s)
        {
            err("syntax");
            return;
        }
        if (!cap_begin(r, s, fall, fall, x, 0))
        {
            err("state");
            return;
        }
        run_for((uint32_t)y);
        cap_end();
        cap_reply();
    }
    else if (eq(a[0], "WATCH") && n == 2 && eq(a[1], "STOP"))
    {
        cap_end();
        ok();
        kv("watch", 0);
        done();
    }
    else if (eq(a[0], "WATCH") && n >= 3 && to_int(a[2], &x) && sel_ok(x))
    {
        int c = src_of(a[1]);
        y = 0;
        if (c < 0 || (n > 3 && (!to_int(a[3], &y) || y < 0 || y > 100000)))
        {
            err("syntax");
            return;
        }
        cap_end();
        if (c == 0 && dac_now[2] >= 0)
        {
            err("state");
            return;
        }
        ok();
        kv("watch", 1);
        done();
        tx_flush(); /* the answer first: nothing may hold the edge timer up once it runs */
        cap_begin(c, 0, 0, 1, x,
                  (uint32_t)udiv64((uint64_t)(uint32_t)y * 17u + 50u, 100u)); /* ns to counts */
    }
    else if (eq(a[0], "WATCH?"))
    {
        cap_end();
        cap_reply();
    }
    else if (eq(a[0], "DUMP") && n == 3 && to_int(a[1], &x) && to_int(a[2], &y) && x >= 0 &&
             y >= 1 && y <= 16)
    {
        int32_t i;
        ok();
        put(" d=");
        for (i = 0; i < y; i++)
        {
            if (!cap_snap((uint32_t)(x + i), &u, &w))
                break;
            if (i)
                put(",");
            put_int((int32_t)u);
            put(":");
            put_int((int32_t)w);
        }
        done();
    }
    else if (eq(a[0], "GL"))
    {
        glitch_arm();
        ok();
        kvs("gl", "armed");
        done();
    }
    else if (eq(a[0], "GL?"))
    {
        ok();
        kv("low", (TIM4->SR & TIM_SR_CC1IF) ? 1 : 0);
        done();
    }
    else if (eq(a[0], "LAT") && n == 4 && to_int(a[2], &x) && to_int(a[3], &y) && sel_ok(x) &&
             y > 0 && y <= 20000)
    {
        if (!source_lease_allows())
        {
            err("source_lease_expired");
            return;
        }
        latency(eq(a[1], "F"), x, (uint32_t)y);
        if (!source_lease_allows())
            source_off();
    }
    else if (eq(a[0], "WR") && n == 3 && hex_arg(a[1], &u) && hex_arg(a[2], &w))
    {
        *(volatile uint32_t *)(u & ~3u) = w;
        ok();
        done();
    }
    else if (eq(a[0], "BOOT"))
    {
        source_off();
        ok();
        kv("boot", 1);
        done();
        tx_flush();
        STAY_WORD = STAY_MAGIC;
        NVIC_SystemReset();
    }
    else if (eq(a[0], "RESET"))
    {
        source_off();
        ok();
        done();
        tx_flush();
        NVIC_SystemReset();
    }
    else
        err("unknown");
}
int main(void)
{
    static char line[128];
    SCB->VTOR = (uint32_t)vectors; /* this program does not start at the bottom of flash */
    crashed = CRASH_WORD == CRASH_MAGIC;
    CRASH_WORD = 0;
    sys_init();
    playback_init(&dac_s_program);
    health_boot("tester", VER,
                "shapes,tab,slew,log,dacmod,evt,temp,crc,selftest,acq,source_lease,dac_s_program,"
                "target_sim");
    uart_init();
    adc_init();
    b_acq_init();
    pin_mode(GPIOA, 8, 3, 0);
    dll_ok = hrpwm_init(0);
    source_off(); /* GPU, DAC S/G and all three pins start disabled. */
    for (;;)
    {
        uint32_t c0 = DWT->CYCCNT;
        int had = 0;
        if (uart_line(line, sizeof line))
        {
            cnt_cmd++;
            had = 1;
            command(line);
        }
        cap_poll(1024);
        target_sim_poll();
        /* TIM2 capture and passive acquisition cannot run together. Keep the
           legacy capture loop free of acquisition register reads at its
           1.8 MHz throughput limit. */
        if (!cap.on)
        {
            struct b_source_state source = source_snapshot();
            b_acq_poll(&source);
        }
        log_poll();
        health_pass(DWT->CYCCNT - c0, had);
    }
}
