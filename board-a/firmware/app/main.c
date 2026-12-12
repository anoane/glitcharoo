/* Connected V4.3 Board A candidate, based on the V3 instrument firmware.
   USART3 uses PB10/PB11 at 921600 baud on the existing Pico2 bus wires.
   PA8 remains the HRTIM carrier and PA9 the active-low arm gate. The added
   12-bit playlist codes represent duty, never DAC voltage. */
#include "bsp.h"
#include "compile_compat.h"
#include "duty.h"
#include "fi_analog.h"
#include "fi_campaign.h"
#include "fi_clone_sweep.h"
#include "fi_clone_train.h"
#include "fi_config.h"
#include "fi_diag.h"
#include "fi_journal.h"
#include "fi_plan.h"
#include "fi_pwm_pulse.h"
#include "fi_pwm_sequence.h"
#include "fi_ram_record_store.h"
#include "fi_replay.h"
#include "fi_follow.h"
#include "fi_response_rules.h"
#include "fi_sense_condition.h"
#include "fi_stm32_dac.h"
#include "fi_stm32_flash.h"
#include "fi_stm32_pwm_high.h"
#if defined(BOARD_A_FI_PERIOD_DMA)
#include "fi_hrtim_period_dma.h"
#include "fi_hrtim_period_sequence.h"
#include "fi_stm32_hrtim_period_dma.h"
#endif
#if defined(BOARD_A_FI_PMBUS)
#include "fi_pmbus_us.h"
#include "fi_pmbus_board_a_port.h"
#endif
#if defined(BOARD_A_FI_US_DEV)
#include "fi_stm32_us_executor.h"
#include "fi_us_campaign.h"
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
#if !defined(BOARD_A_FI_US_DEV)
#error Shape campaigns require the microsecond TIM3 executor
#endif
#include "fi_shape_campaign.h"
#include "fi_shape_sweep.h"
#endif
#include "fi_store.h"
#include "fi_train_log.h"
#include "fi_trigger_rules.h"
#include "playback.h"
#include "profile.h"
#include "protocol.h"
#include "session.h"

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
BOARD_A_STATIC_ASSERT(FI_LOG_BYTES == 32u, "journal record encoding must remain 32 bytes")
BOARD_A_STATIC_ASSERT(sizeof(struct fi_log_record) == 28u, "journal fields changed")
#endif

#define TA (HRTIM1->sTimerxRegs[0])
enum
{
    C_NONE,
    C_CMD,
    C_LEASE,
    C_STATE,
    C_SENSE,
    C_DUMMY,
    C_GPU,
    C_SYS,
    C_FOLLOW
};
static volatile int armed, cause, hb_on = 1, prot_state = 1, prot_gpu, dll_ok;
static uint32_t flt, lease_ms, deadline, gpu_last_cnt, gpu_last_ms;
static volatile uint32_t now_ms;
static struct playback_program program;
static struct playback_state program_state;
static struct connected_profile preset;
static volatile int program_active, program_owns_output, managed_unwired = 0;
static uint32_t program_per, program_lim_lo, program_lim_hi;
static uint32_t clone_period, clone_compare, clone_samples, clone_miss, clone_extra, clone_overrun;
static uint32_t clone_input_period, clone_input_compare, clone_line_period, clone_line_compare;
static uint32_t clone_input_samples, clone_line_samples;
static int clone_ready;
static int clone_sync_active;
static uint32_t clone_sync_saved_period, clone_sync_saved_compare;
static struct fi_clone_train clone_train;
static uint32_t clone_train_compare;
static struct fi_follow_envelope clone_follow_envelope;
static struct fi_follow_profile clone_follow_profile;
static struct fi_follow_watch clone_follow_watch;
static struct fi_diag fi_diag_record;
static uint32_t clone_follow_capture_ms, clone_follow_loss, clone_follow_extend_counts;
static int clone_follow_configured;
static volatile int clone_train_log_open, clone_train_log_pending;
static uint32_t clone_train_log_attempt, clone_train_log_start_ms;
static struct fi_log_record clone_train_log_terminal;
static uint32_t clone_train_log_terminal_seq, clone_train_log_error;
struct connected_clone_sweep_state
{
    struct fi_clone_sweep plan;
    struct fi_clone_sweep_axis axes[FI_CLONE_SWEEP_MAX_AXES];
    uint32_t duration_ms;
    struct fi_sense_condition predicate;
    uint32_t cooldown_ms;
    uint32_t first_sequence;
    uint32_t next_due_ms;
    uint32_t attempted;
    uint32_t last_sense_mv;
    uint32_t last_attempt;
    uint32_t last_terminal_sequence;
    uint32_t error;
    uint32_t axis_count;
    uint32_t terminal_sequence;
    uint32_t result;
    int configured;
    int predicate_set;
    int committed;
    int active;
    int awaiting_terminal;
    int cancelled;
    int found;
};
static struct connected_clone_sweep_state clone_sweep;
static struct fi_analog_state fi_dac_sense;
static uint32_t fi_dac_start_ms, fi_dac_lease_ms, fi_dac_next_ms, fi_dac_sample_ms;
static volatile uint32_t fi_dac_requested_mv, fi_dac_source_mv, fi_dac_samples, fi_dac_overruns,
    fi_dac_error;
static volatile int fi_dac_on, fi_dac_mode, fi_dac_unwired;
static struct fi_cursor fi_dac_pulse_cursor;
static struct fi_event fi_dac_pulse_next;
static volatile uint32_t fi_dac_pulse_events;
static int fi_dac_pulse_ready;
#define FI_RAM_LOG_SLOTS FI_RAM_RECORD_MAX_CAPACITY
/* CPU-only campaign records; startup initializes CCM before main. */
static uint8_t fi_ram_log[FI_RAM_LOG_SLOTS][FI_LOG_BYTES]
    __attribute__((section(".ccm.data"))) = {{0}};
static struct fi_ram_record_store fi_ram_storage;
static struct fi_store fi_flash_store;
static uint32_t fi_flash_status;
static struct fi_plan fi_camp_base;
static struct fi_sweep_axis fi_camp_axes[FI_SWEEP_MAX_AXES];
static struct fi_predicate fi_camp_predicate;
static struct fi_campaign_options fi_camp_options;
static struct fi_sweep fi_camp_sweep;
static struct fi_campaign fi_camp;
static struct fi_pwm_pulse fi_pwm_pulse;
#if defined(BOARD_A_FI_PERIOD_DMA)
/* DMA1 cannot read CCM. Keep this transfer buffer in ordinary SRAM. */
static struct fi_hrtim_period_dma fi_period_dma;
static struct fi_stm32_hrtim_period_dma fi_period_dev;
static struct fi_hrtim_period_plan fi_period_plan;
static struct fi_hrtim_period_sequence fi_period_sequence;
static uint32_t fi_period_step_mask;
static uint32_t fi_period_prepare_cycles;
static uint32_t fi_period_started_cycles;
static volatile int fi_period_active;
static volatile int fi_period_restore_pending;
static int fi_period_ready;
#endif
#if defined(BOARD_A_FI_PMBUS)
/* A no-target preview is never a physical regulator profile. */
static struct fi_pmbus_us_plan fi_pmbus_preview __attribute__((section(".ccm.data"))) = {0};
#endif
#if defined(BOARD_A_FI_US_DEV)
#if defined(BOARD_A_V2_TIM3_DIAGNOSTICS)
#error The experimental microsecond executor owns TIM3 exclusively
#endif
struct fi_us_dev_context
{
    uint32_t baseline_compare;
    uint32_t point_compare[FI_MAX_POINTS];
    uint32_t point_count;
};
static struct fi_stm32_us_executor fi_us_dev __attribute__((section(".ccm.data"))) = {0};
static struct fi_us_schedule fi_camp_us_validation __attribute__((section(".ccm.data"))) = {0};
static struct fi_plan fi_us_plan __attribute__((section(".ccm.data"))) = {0};
static struct fi_us_dev_context fi_us_context __attribute__((section(".ccm.data"))) = {0};
static volatile int fi_us_started;
static volatile int fi_us_gate_off = 1;
static uint32_t fi_us_systick_priority;
static uint32_t fi_us_uart_priority;
static int fi_camp_us_mode;
static int fi_camp_us_match_valid;
static uint32_t fi_camp_us_match_attempt;
static uint32_t fi_camp_us_match_cycle;
static struct fi_trigger_rule_sample fi_camp_us_match_sample;
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
struct fi_shape_duty_context
{
    uint32_t period;
    uint32_t low;
    uint32_t high;
};
static struct fi_shape_spec fi_camp_shape_spec;
static uint32_t fi_camp_shape_event_count;
static int fi_camp_shape_staged;
static int fi_camp_shape_mode;
#define FI_CAMP_SHAPE_GRID_FINGERPRINTS FI_RAM_LOG_SLOTS
static struct fi_shape_sweep_axis fi_camp_shape_grid_axes[FI_SHAPE_SWEEP_MAX_AXES]
    __attribute__((section(".ccm.data"))) = {0};
static struct fi_shape_sweep fi_camp_shape_grid __attribute__((section(".ccm.data"))) = {0};
static struct fi_shape_sweep_candidate fi_camp_shape_grid_candidate
    __attribute__((section(".ccm.data"))) = {0};
static struct fi_shape_spec fi_camp_shape_grid_active_spec
    __attribute__((section(".ccm.data"))) = {0};
static struct fi_plan fi_camp_shape_grid_active_plan __attribute__((section(".ccm.data"))) = {0};
static uint32_t fi_camp_shape_grid_active_attempt;
static int fi_camp_shape_grid_active_valid;
static uint64_t fi_camp_shape_grid_plan_hashes[FI_CAMP_SHAPE_GRID_FINGERPRINTS]
    __attribute__((section(".ccm.data"))) = {0};
static uint64_t fi_camp_shape_grid_spec_hashes[FI_CAMP_SHAPE_GRID_FINGERPRINTS]
    __attribute__((section(".ccm.data"))) = {0};
static uint32_t fi_camp_shape_grid_axis_count;
static uint32_t fi_camp_shape_grid_anchor_mask;
static uint32_t fi_camp_shape_grid_committed_anchor_mask;
static uint32_t fi_camp_shape_grid_config_records;
static int fi_camp_shape_grid_mode;
static int fi_camp_shape_grid_admitting;
#endif
static uint32_t fi_camp_axis_count;
static uint32_t fi_camp_pwm_per, fi_camp_pwm_low, fi_camp_pwm_high;
static int fi_camp_base_set, fi_camp_predicate_set, fi_camp_ready, fi_camp_unwired;
static int fi_camp_ram_only;
static int fi_ram_log_volatile;
static uint32_t fi_camp_trigger_min_mv, fi_camp_trigger_max_mv, fi_camp_trigger_timeout_ms;
static uint32_t fi_camp_trigger_since_ms, fi_camp_trigger_sample_ms, fi_camp_trigger_last_mv;
static int fi_camp_trigger_enabled, fi_camp_trigger_wait, fi_camp_trigger_outside;
static uint32_t fi_camp_trigger_inside_count;
static uint32_t fi_camp_trigger_armed_attempt;
static int fi_camp_trigger_cooldown;
static uint32_t fi_camp_trigger_min_hi, fi_camp_trigger_max_hi;
static uint32_t fi_camp_trigger_last_hi, fi_camp_trigger_last_per;
static uint32_t fi_camp_trigger_pwm_read_n, fi_camp_trigger_capture_loss;
static int fi_camp_trigger_capture;
static struct fi_stm32_pwm_high fi_camp_pwm_capture;
static struct fi_pwm_sequence_spec fi_camp_pwm_pattern;
static uint32_t fi_camp_pwm_pattern_steps;
static struct fi_trigger_rule_state fi_camp_rule_state;
static uint32_t fi_camp_rule_node_mask, fi_camp_rule_stage_mask;
static uint32_t fi_camp_rule_sample_id, fi_camp_rule_last_processed;
static uint32_t fi_camp_rule_event_last_tim4_cnt;
static int fi_camp_rule_needs_pwm, fi_camp_rule_needs_sense, fi_camp_rule_needs_events;
static int fi_camp_rule_event_needs_comp, fi_camp_rule_event_needs_tim4;
/* CPU-only state: startup copies the zero image into CCM before main. */
static struct fi_response_state fi_camp_response_state __attribute__((section(".ccm.data"))) = {0};
static struct fi_response_baseline fi_camp_response_baseline;
static uint32_t fi_camp_response_node_mask, fi_camp_response_sample_id;
static uint32_t fi_camp_response_last_sample_ms;
static volatile uint32_t fi_camp_response_output_off_ms;
static volatile int fi_camp_response_output_off_seen;
static volatile int fi_camp_response_enabled;
static int fi_camp_response_armed;

#define FI_CAMP_RESPONSE_MAX_FIRST_SAMPLE_LATENCY_MS 5u

#define FI_CAMP_RULE_EVENT_PA10_HIGH 0x01u
#define FI_CAMP_RULE_EVENT_COMP2_HIGH 0x02u
#define FI_CAMP_RULE_EVENT_TIM4_CHANGED 0x04u
#define FI_CAMP_RULE_EVENT_SUPPORTED_MASK 0x07u

#define FI_CAMP_TRIGGER_CONFIG_FLAG 0xfffeu
#define FI_CAMP_PWM_TRIGGER_CONFIG_FLAG 0xfffdu
#define FI_CAMP_PWM_PATTERN_CONFIG_FLAG 0xfffcu
#define FI_CAMP_PWM_PATTERN_STEP_FLAG_BASE 0xffe0u
#define FI_CAMP_PWM_PATTERN_PERIOD_STEP_FLAG_BASE 0xffd0u
#if FI_PWM_SEQUENCE_MAX_STEPS > 16u
#error PWM pattern journal flag ranges support at most 16 steps
#endif
#define FI_CAMP_RULE_NODE_FLAG_BASE 0xff00u
#define FI_CAMP_RULE_STAGE_FLAG_BASE 0xff60u
#define FI_CAMP_RULE_CONFIG_FLAG 0xff70u
#define FI_CAMP_RULE_HASH_FLAG 0xff71u
#define FI_CAMP_RESPONSE_NODE_FLAG_BASE 0xfe00u
#define FI_CAMP_RESPONSE_CONFIG_FLAG 0xfe70u
#define FI_CAMP_RESPONSE_HASH_FLAG 0xfe71u
#define FI_CAMP_US_CONFIG_FLAG 0xfd00u
#if defined(BOARD_A_FI_SHAPE_DEV)
#define FI_CAMP_SHAPE_CONFIG_FLAG 0xfc00u
#define FI_CAMP_SHAPE_ANCHOR_FLAG_BASE 0xfc10u
#define FI_CAMP_SHAPE_GRID_META_FLAG_BASE 0xfa80u
#define FI_CAMP_SHAPE_GRID_ANCHOR_FLAG_BASE 0xfa90u
#define FI_CAMP_SHAPE_GRID_AXIS_FLAG_BASE 0xfaa0u
#endif
#define FI_CAMP_TRIGGER_TIMEOUT_ERROR 7u
#define FI_CAMP_TRIGGER_SENSOR_ERROR 8u
#define FI_CAMP_TRIGGER_CAPTURE_ERROR 9u
#define FI_CAMP_TRIGGER_RULE_ERROR 10u

void tick_1ms(uint32_t now);
static void disarm(int why);
static void connected_clone_follow_tick(uint32_t now);
static void fi_dac_stop(void);
static void fi_dac_process(void);
static int fi_pwm_pulse_start_plan(const struct fi_plan *plan, int unwired);
static void fi_camp_trigger_stop_capture(void);
#if defined(BOARD_A_FI_US_DEV)
static void fi_us_capability(struct fi_capability *capability);
static int fi_camp_us_action_start(const struct fi_plan *plan, uint32_t attempt);
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
static int fi_camp_shape_compare(void *context, uint32_t code, uint32_t *compare)
{
    const struct fi_shape_duty_context *limits = (const struct fi_shape_duty_context *)context;

    return limits != NULL &&
           connected_duty_compare(code, limits->period, limits->low, limits->high, compare);
}
#endif

static void connected_clone_train_select(uint32_t compare, int shifted)
{
    TA.CMP1xR = compare;
    TA.RSTx1R = (shifted ? HRTIM_RST1R_CMP1 : HRTIM_RST1R_EXTVNT6) | HRTIM_RST1R_PER;
    pwm.cmp = compare;
    pwm.now = (int32_t)compare;
}

static void fi_dac_stop(void)
{
    int was_on = fi_dac_on;

    fi_dac_on = 0;
    if (was_on)
        fi_stm32_dac_disable();
    fi_dac_mode = 0;
    fi_dac_unwired = 0;
    fi_dac_pulse_ready = 0;
}

void tick_1ms(uint32_t now)
{
    uint16_t code = 0u;
    uint32_t compare = 0u;
    int32_t pulse_code = 0;

    now_ms = now;
#if defined(BOARD_A_FI_US_DEV)
    /* Unwired development shots require PA10 high throughout the shot. */
    if (fi_us_started && !pin_read(GPIOA, 10))
        disarm(C_STATE);
#endif
#if defined(BOARD_A_FI_PERIOD_DMA)
    if (fi_period_active && !pin_read(GPIOA, 10))
        disarm(C_STATE);
#endif
    if (program_active)
    {
        if (!armed || !playback_step(&program, &program_state, now, &code) ||
            !connected_duty_compare(code, pwm.per, pwm.lim_lo, pwm.lim_hi, &compare))
        {
            disarm(program_state.complete ? C_LEASE : C_SYS);
        }
        else
        {
            pwm.cmp = compare;
        }
    }
    else if (program_owns_output && lease_ms && connected_managed_lease_expired(now, deadline))
    {
        disarm(C_LEASE);
    }
    connected_clone_follow_tick(now);
    if (fi_pwm_pulse.active)
    {
        enum fi_pwm_pulse_step pulse_step;

        pulse_step = fi_pwm_pulse_tick(&fi_pwm_pulse, now, &pulse_code);
        if (pulse_step == FI_PWM_PULSE_FAULT || !armed || !program_owns_output ||
            pwm.per != fi_camp_pwm_per || pwm.lim_lo != fi_camp_pwm_low ||
            pwm.lim_hi != fi_camp_pwm_high)
        {
            if (pulse_step != FI_PWM_PULSE_FAULT)
                fi_pwm_pulse.error = 3u;
            disarm(C_SYS);
        }
        else if (pulse_step == FI_PWM_PULSE_APPLY || pulse_step == FI_PWM_PULSE_DONE)
        {
            if (!connected_duty_compare((uint32_t)pulse_code, pwm.per, pwm.lim_lo, pwm.lim_hi,
                                        &compare))
            {
                fi_pwm_pulse.error = 4u;
                disarm(C_SYS);
            }
            else if (pulse_step == FI_PWM_PULSE_DONE)
            {
                disarm(C_CMD);
                if (fi_camp_response_enabled)
                {
                    fi_camp_response_output_off_ms = now;
                    fi_camp_response_output_off_seen = 1;
                }
            }
            else
            {
                pwm.cmp = compare;
            }
        }
    }
    if (clone_train.active)
    {
        enum fi_clone_train_event train_event = fi_clone_train_tick(&clone_train, now);

        if (train_event == FI_CLONE_TRAIN_ERROR || !armed || !program_owns_output ||
            !clone_sync_active || !managed_unwired)
            disarm(C_SYS);
        else if (train_event == FI_CLONE_TRAIN_APPLY)
            connected_clone_train_select(clone_train_compare, 1);
        else if (train_event == FI_CLONE_TRAIN_RESTORE)
            connected_clone_train_select(clone_compare, 0);
        else if (train_event == FI_CLONE_TRAIN_DONE)
            disarm(C_CMD);
    }
#if defined(BOARD_A_FI_US_DEV) && defined(BOARD_A_FI_PERIOD_DMA)
    /* A higher-priority TIM3 IRQ may update CMP1xR between hrpwm_tick's
       cached compare read and write. The admitted shot has no modulation or
       slew, so leave HRTIM compare ownership with TIM3 until disarm. */
    if (!fi_us_started && !fi_period_active)
#elif defined(BOARD_A_FI_US_DEV)
    if (!fi_us_started)
#elif defined(BOARD_A_FI_PERIOD_DMA)
    if (!fi_period_active)
#endif
        hrpwm_tick(now);
    fi_dac_process();
}

static void disarm(int why)
{
    struct fi_train_log_result train_result;
    int train_log_open;
#if defined(BOARD_A_FI_US_DEV) || defined(BOARD_A_FI_PERIOD_DMA)
    uint32_t previous_irq_mask;
#endif

#if defined(BOARD_A_FI_PERIOD_DMA)
    if (fi_period_active)
    {
        previous_irq_mask = __get_PRIMASK();
        __disable_irq();
        fi_stm32_hrtim_period_dma_cancel(&fi_period_dev);
        fi_period_active = 0;
        if (previous_irq_mask == 0u)
            __enable_irq();
    }
#endif

    /* Gate the target first, even when called from the millisecond interrupt. */
#if defined(BOARD_A_FI_US_DEV)
    if (fi_us_started)
    {
        /* TIM3 must not preempt cancellation and write a new compare after
           safe_off. Preserve the caller's interrupt mask (SysTick may call). */
        previous_irq_mask = __get_PRIMASK();
        __disable_irq();
        NVIC_DisableIRQ(TIM3_IRQn);
        NVIC_ClearPendingIRQ(TIM3_IRQn);
        fi_stm32_us_executor_cancel(&fi_us_dev);
        NVIC_SetPriority(SysTick_IRQn, fi_us_systick_priority);
        NVIC_SetPriority(USART3_IRQn, fi_us_uart_priority);
        fi_us_started = 0;
        __DSB();
        __ISB();
        if (previous_irq_mask == 0u)
            __enable_irq();
    }
#endif
    hrpwm_out2(0);
    fi_follow_watch_stop(&clone_follow_watch);
    train_log_open = clone_train_log_open;
    clone_train_log_open = 0;
    train_result.first_sequence = clone_train_log_attempt;
    train_result.uptime_ms = now_ms;
    train_result.elapsed_ms = now_ms - clone_train_log_start_ms;
    train_result.completed = clone_train.completed;
    train_result.planned_count = clone_train.plan.count;
    train_result.phase = clone_train.phase;
    train_result.cause = (uint32_t)why;
    fi_pwm_pulse_cancel(&fi_pwm_pulse);
    fi_clone_train_cancel(&clone_train);
    fi_dac_stop();
    if (program_owns_output)
    {
        HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS;
        program_active = 0;
        program_owns_output = 0;
        playback_cancel(&program_state);
        pwm.out = 0;
    }
#if defined(BOARD_A_FI_PERIOD_DMA)
    if (fi_period_restore_pending)
    {
        fi_period_restore_pending = 0;
        pwm.cmp = fi_period_dma.post_compare;
        pwm.now = (int32_t)fi_period_dma.post_compare;
        hrpwm_reenable();
        __DSB();
        if (!pin_read(GPIOA, 9))
        {
            HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS | HRTIM_ODISR_TA2ODIS;
            flt |= 4u;
            why = C_SYS;
        }
    }
#endif
    if (clone_sync_active)
    {
        /* Output is disabled above before returning to the free-running
           carrier sources. A software reset clears the output latch. */
        TA.RSTx1R = HRTIM_RST1R_SRT;
        TA.SETx1R = HRTIM_SET1R_PER;
        TA.RSTx1R = HRTIM_RST1R_CMP1;
        TA.RSTxR = 0u;
        pwm.per = clone_sync_saved_period;
        pwm.cmp = clone_sync_saved_compare;
        pwm.now = (int32_t)clone_sync_saved_compare;
        TA.PERxR = clone_sync_saved_period;
        TA.CMP1xR = clone_sync_saved_compare;
        clone_sync_active = 0;
    }
    managed_unwired = 0;
    if (armed)
    {
        armed = 0;
        cause = why;
        evt(EV_DISARM, why);
    }
    if (train_log_open)
    {
        if (fi_train_log_terminal(&train_result, &clone_train_log_terminal))
            clone_train_log_pending = 1;
        else
        {
            clone_train_log_error = (uint32_t)FI_STORE_INVALID;
            fi_flash_status = (uint32_t)FI_STORE_INVALID;
        }
    }
}
void fault_safe(void) /* a processor fault: the arm output off before anything else */
{
    TA.RSTx2R = HRTIM_RST2R_SRT;
    HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA2ODIS | HRTIM_ODISR_TA1ODIS;
#if defined(BOARD_A_FI_PERIOD_DMA)
    DMA1_Channel4->CCR = 0u;
    TA.TIMxDIER &= ~HRTIM_TIMDIER_CMP2DE;
#endif
#if defined(BOARD_A_FI_US_DEV)
    TIM3->DIER = 0u;
    TIM3->CR1 = 0u;
#endif
    fi_stm32_dac_disable();
    managed_unwired = 0;
}
#ifndef TRIP_FILT
#define TRIP_FILT                                                                                  \
    0 /* digital filter of both trips after reset, 0..15; 0 = none. Build parameter: TRIP_FILT=5   \
         sh build_zig.sh */
#endif
static int trip_sel[2] = {-1, -1}, trip_filt = TRIP_FILT; /* [0] DUMMY, [1] SENSE */
static void trip_cfg(int sense, int sel)
{
    /* SENSE: PB13, COMP5, HRTIM fault 6.  DUMMY: PA0, COMP3, HRTIM fault 5.  Source 01 = the
     * comparator. */
    uint32_t e = sense ? HRTIM_FLTINR2_FLT6E : HRTIM_FLTINR2_FLT5E,
             p = sense ? HRTIM_FLTINR2_FLT6P : HRTIM_FLTINR2_FLT5P;
    uint32_t s0 = sense ? HRTIM_FLTINR2_FLT6SRC_0 : HRTIM_FLTINR2_FLT5SRC_0,
             s1 = sense ? HRTIM_FLTINR2_FLT6SRC_1 : HRTIM_FLTINR2_FLT5SRC_1;
    uint32_t en = sense ? HRTIM_FLTR_FLT6EN : HRTIM_FLTR_FLT5EN;
    uint32_t fpos = sense ? HRTIM_FLTINR2_FLT6F_Pos : HRTIM_FLTINR2_FLT5F_Pos;
    TA.FLTxR &= ~en;
    HRTIM1->sCommonRegs.FLTINR2 &=
        ~(e | s1 | (15u << fpos)); /* the filter field is written only while the input is off */
    comp_set(sense ? 5 : 3, sel);
    trip_sel[sense] = sel;
    if (sel < 0)
        return;
    /* comparator output, active high. Filter 0 (the default): no filter, the trip acts without the
       clock, on any spike above the threshold. Filter 1..15 (TRIP FILT, for tests): the level must
       hold for N samples of 170 MHz / 1..32, 12 ns to 1.5 us. */
    HRTIM1->sCommonRegs.FLTINR2 |= s0 | p | ((uint32_t)trip_filt << fpos);
    HRTIM1->sCommonRegs.FLTINR2 |= e;
    TA.FLTxR |= en;
}
static void poll_faults(void)
{
    uint32_t isr = HRTIM1->sCommonRegs.ISR, f = 0;
    if (isr & HRTIM_ISR_FLT6)
        f |= 1u;
    if (isr & HRTIM_ISR_FLT5)
        f |= 2u;
    if (isr & HRTIM_ISR_SYSFLT)
        f |= 4u;
    if (f && !flt)
    {
        flt = f;
        evt(EV_TRIP, (int)f);
        disarm(f & 1u ? C_SENSE : (f & 2u ? C_DUMMY : C_SYS));
        armed = 0;
    }
    else
        flt |= f;
}
static void gpu_watch_init(void) /* TIM4 counts the edges of the GPU signal (COMP2) */
{
    comp_set(2, 2);
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM4EN;
    TIM4->TISEL = 2;
    TIM4->CCMR1 = TIM_CCMR1_CC1S_0;
    TIM4->SMCR = TIM_SMCR_TS_2 | TIM_SMCR_TS_0 | TIM_SMCR_SMS_2 | TIM_SMCR_SMS_1 | TIM_SMCR_SMS_0;
    TIM4->ARR = 0xFFFF;
    TIM4->EGR = TIM_EGR_UG;
    TIM4->CR1 = TIM_CR1_CEN;
}
static int adc_ch(const char *name, ADC_TypeDef **a, int *ch)
{
    static const struct
    {
        const char *n;
        int adc, ch;
    } T[] = {{"DUMMY", 1, 1}, {"LINE", 1, 2}, {"GPU", 2, 4},  {"SENSE", 3, 5},
             {"V18", 1, 11},  {"SCL", 1, 15}, {"SDA", 1, 14}, {"VREF", 1, 18}};
    unsigned index;
    for (index = 0; index < sizeof T / sizeof T[0]; index++)
        if (eq(name, T[index].n))
        {
            *a = T[index].adc == 1 ? ADC1 : (T[index].adc == 2 ? ADC2 : ADC3);
            *ch = T[index].ch;
            return 1;
        }
    return 0;
}
#ifndef UART_ON_BUS
static void sniff(uint32_t ms) /* listen on the bus probes: SCL = COMP4, SDA = COMP6 */
{
    char out[80];
    int n = 0, ev = 0, bits = 0, in_frame = 0;
    uint32_t byte = 0;
    static const char hex[] = "0123456789abcdef";
    int scl = comp_out(4), sda = comp_out(6);
    uint32_t t0 = now_ms;
    while (now_ms - t0 < ms && n < 70)
    {
        int c = comp_out(4), d = comp_out(6);
        if (c && scl && d != sda)
        { /* data moves while the clock is high: start or stop */
            if (n)
                out[n++] = '.';
            out[n++] = d ? 'P' : 'S';
            ev++;
            in_frame = !d;
            bits = 0;
            byte = 0;
        }
        else if (c && !scl && in_frame)
        { /* rising clock: one bit */
            if (bits < 8)
            {
                byte = (byte << 1) | (uint32_t)d;
                bits++;
            }
            else
            {
                out[n++] = '.';
                out[n++] = hex[(byte >> 4) & 15];
                out[n++] = hex[byte & 15];
                out[n++] = d ? 'n' : 'a';
                ev++;
                bits = 0;
                byte = 0;
            }
        }
        scl = c;
        sda = d;
    }
    out[n] = 0;
    ok();
    kv("n", ev);
    kvs("data", n ? out : "-");
    done();
}
#endif
static int src_of(const char *s)
{
    return eq(s, "GPU") ? 2 : eq(s, "LINE") ? 1 : 0;
} /* comparator number: GPU signal on PA7, terminal on PA1 */
static void comps_back(void)
{
    comp_set(1, 2);
    gpu_watch_init();
} /* the thresholds the rest of the program counts on */
static const log_hooks_t LOG_HOOKS = {adc_ch, src_of, comps_back};
int selftest_board(void) /* 1: PA9 low while disarmed; 2: armed but the arm output is off */
{
    uint32_t f = 0u;
    if (!armed && !pin_read(GPIOA, 9))
        f |= 1u;
    if (armed && !(HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN))
        f |= 2u;
    return (int)f;
}
static int
busy_word(const char *w) /* what an ADC or DUTY record (LOG) holds: the converters, TIM2/TIM5 */
{
    return eq(w, "ADC") || eq(w, "MET") || eq(w, "CAP") || eq(w, "DLY") || eq(w, "SCOPE") ||
           eq(w, "CMP?") || eq(w, "SNIFF");
}
static void run_for(uint32_t ms)
{
    uint32_t t0 = DWT->CYCCNT, len = ms * (HCLK_HZ / 1000u);
    while ((uint32_t)(DWT->CYCCNT - t0) < len)
        cap_poll(1024);
} /* to the cycle */

static void connected_put_u32(uint32_t value)
{
    char digits[11];
    (void)connected_format_u32(value, digits);
    put(digits);
}

static void fi_kvu_full(const char *name, uint32_t value)
{
    put(" ");
    put(name);
    put("=");
    connected_put_u32(value);
}

static void connected_program_report(void)
{
    struct playback_state state;
    uint32_t count;
    uint32_t duration;
    uint32_t checksum;
    int ready;
    int armed_snapshot;
    int out_snapshot;
    int unwired_snapshot;

    __disable_irq();
    state = program_state;
    count = program.count;
    duration = program.duration_ms;
    checksum = program.checksum;
    armed_snapshot = armed;
    out_snapshot = pwm.out;
    unwired_snapshot = managed_unwired;
    ready = program.committed && program_per == pwm.per && program_lim_lo == pwm.lim_lo &&
            program_lim_hi == pwm.lim_hi &&
            connected_program_limits(&program, pwm.per, pwm.lim_lo, pwm.lim_hi);
    __enable_irq();

    ok();
    kvs("profile", "connected_hrtim");
    kvs("output_unit", "duty_code_12bit");
    kv("ready", ready);
    kvu("segments", count);
    kvu("duration_ms", duration);
    put(" crc=");
    connected_put_u32(checksum);
    kv("running", state.running);
    kv("complete", state.complete);
    kv("cancelled", state.cancelled);
    kvu("elapsed_ms", state.elapsed_ms);
    kvu("segment", state.segment);
    kvu("sample_index", state.sample_index);
    kvu("updates", state.updates);
    kv("armed", armed_snapshot);
    kv("out", out_snapshot);
    kv("unwired", unwired_snapshot);
    done();
}

static int connected_program_ready(void)
{
    return program.committed && program_per == pwm.per && program_lim_lo == pwm.lim_lo &&
           program_lim_hi == pwm.lim_hi &&
           connected_program_limits(&program, pwm.per, pwm.lim_lo, pwm.lim_hi);
}

static void connected_profile_report(void)
{
    struct connected_profile selected;
    struct playback_state playback_snapshot;
    uint32_t program_crc;
    uint32_t program_duration;
    uint32_t current_period;
    uint32_t current_low;
    uint32_t current_high;
    uint32_t active_lease;
    uint32_t compare = 0u;
    int program_is_ready;
    int armed_snapshot;
    int out_snapshot;
    int unwired_snapshot;
    int ready;

    __disable_irq();
    selected = preset;
    playback_snapshot = program_state;
    program_crc = program.checksum;
    program_duration = program.duration_ms;
    current_period = pwm.per;
    current_low = pwm.lim_lo;
    current_high = pwm.lim_hi;
    active_lease = lease_ms;
    program_is_ready = connected_program_ready();
    armed_snapshot = armed;
    out_snapshot = pwm.out;
    unwired_snapshot = managed_unwired;
    __enable_irq();

    ready = connected_profile_ready(&selected, current_period, current_low, current_high,
                                    program_is_ready != 0, program_crc, program_duration);
    ok();
    kvs("profile", "connected_hrtim");
    kvs("output_unit", "duty_code_12bit");
    kvs("mode", selected.mode == CONNECTED_PROFILE_HRPWM
                    ? "HRPWM"
                    : (selected.mode == CONNECTED_PROFILE_PROGRAM ? "PROGRAM" : "NONE"));
    kv("ready", ready);
    kvu("per", selected.period);
    kvu("lo", selected.limit_low);
    kvu("hi", selected.limit_high);
    if (selected.mode == CONNECTED_PROFILE_HRPWM)
    {
        kvu("code", selected.duty_code);
        if (ready && connected_duty_compare(selected.duty_code, current_period, current_low,
                                            current_high, &compare))
            kvu("cmp", compare);
    }
    if (selected.mode == CONNECTED_PROFILE_PROGRAM)
    {
        put(" crc=");
        connected_put_u32(selected.program_crc);
        kvu("duration_ms", selected.program_duration_ms);
    }
    kv("armed", armed_snapshot);
    kv("out", out_snapshot);
    kv("unwired", unwired_snapshot);
    kvu("lease_ms", armed_snapshot ? active_lease : 0u);
    if (selected.mode == CONNECTED_PROFILE_PROGRAM)
    {
        kv("running", playback_snapshot.running);
        kv("complete", playback_snapshot.complete);
        kv("cancelled", playback_snapshot.cancelled);
    }
    done();
}

static int connected_read_only(const char *name)
{
    return eq(name, "ID?") || eq(name, "ST?") || eq(name, "STATUS") || eq(name, "CAPS?") ||
#if defined(BOARD_A_FI_PERIOD_DMA)
           eq(name, "FI_PERIOD?") ||
#endif
#if defined(BOARD_A_FI_PMBUS)
           eq(name, "FI_PMBUS?") ||
#endif
           eq(name, "HEALTH?") || eq(name, "PROGRAM?") || eq(name, "PROFILE?") ||
           eq(name, "FI_CLONE?") || eq(name, "FI_CLONE_FOLLOW?") || eq(name, "FI_DAC?") ||
           eq(name, "FI_CAMP?") || eq(name, "FI_CAMP_US_PLAN?") || eq(name, "FI_CAMP_US_AXIS?") ||
#if defined(BOARD_A_FI_SHAPE_DEV)
           eq(name, "FI_CAMP_SHAPE?") || eq(name, "FI_CAMP_SHAPE_ANCHOR?") ||
           eq(name, "FI_CAMP_SHAPE_DORMANT_ANCHOR?") || eq(name, "FI_CAMP_SHAPE_AXIS?") ||
           eq(name, "FI_CAMP_SHAPE_GRID?") ||
#endif
           eq(name, "FI_CAMP_TRIG_PWM_STEP?") || eq(name, "FI_CLONE_TRAIN?") ||
           eq(name, "FI_CAMP_RULE?") || eq(name, "FI_CAMP_RULE_NODE?") ||
           eq(name, "FI_CAMP_RULE_STAGE?") || eq(name, "FI_CAMP_PRED?") ||
           eq(name, "FI_CAMP_RESPONSE?") || eq(name, "FI_CAMP_RESPONSE_NODE?") ||
           eq(name, "FI_LOG?") || eq(name, "FI_FLASH?") || eq(name, "FI_CLONE_SWEEP?") ||
           eq(name, "FI_FLASH_LOG?") || eq(name, "FI_FLASH_DIAG?") || eq(name, "INFO?") ||
           eq(name, "CRC?") || eq(name, "TEMP?") || eq(name, "CNT?") || eq(name, "EVT?") ||
           eq(name, "SELFTEST") || eq(name, "PWM?") || eq(name, "MOD?") || eq(name, "TAB?") ||
           eq(name, "PINS?");
}

static int fi_camp_query_allowed(const char *name)
{
    return eq(name, "ID?") || eq(name, "ST?") || eq(name, "FI_DAC?") || eq(name, "FI_CAMP?") ||
           eq(name, "FI_CAMP_US_PLAN?") || eq(name, "FI_CAMP_US_AXIS?") || eq(name, "FI_LOG?") ||
#if defined(BOARD_A_FI_SHAPE_DEV)
           eq(name, "FI_CAMP_SHAPE?") || eq(name, "FI_CAMP_SHAPE_ANCHOR?") ||
           eq(name, "FI_CAMP_SHAPE_DORMANT_ANCHOR?") || eq(name, "FI_CAMP_SHAPE_AXIS?") ||
           eq(name, "FI_CAMP_SHAPE_GRID?") ||
#endif
           eq(name, "FI_FLASH?") || eq(name, "FI_FLASH_LOG?") || eq(name, "FI_FLASH_DIAG?");
}

static int fi_dac_start_allowed(int unwired)
{
    if (armed || program_owns_output || pwm.out || fi_dac_on || flt || log_busy() || cap.on ||
        !prot_state || !adc_healthy())
        return 0;
    return pin_read(GPIOA, 10) == (unwired ? 1 : 0);
}

static void fi_dac_report(void)
{
    uint32_t vdda = adc_vdda_last();
    uint32_t code = 0u;
    uint32_t adc_code = 0u;
    uint32_t adc_mv = 0u;
    uint32_t left = 0u;
    uint32_t requested_mv;
    uint32_t source_mv;
    uint32_t samples;
    uint32_t overruns;
    uint32_t error;
    uint32_t events;
    uint32_t start_ms;
    uint32_t lease;
    uint32_t now;
    uint32_t primask;
    int on;
    int mode;
    int unwired;

    primask = __get_PRIMASK();
    __disable_irq();
    on = fi_dac_on;
    mode = fi_dac_mode;
    unwired = fi_dac_unwired;
    requested_mv = fi_dac_requested_mv;
    source_mv = fi_dac_source_mv;
    samples = fi_dac_samples;
    overruns = fi_dac_overruns;
    error = fi_dac_error;
    events = fi_dac_pulse_events;
    start_ms = fi_dac_start_ms;
    lease = fi_dac_lease_ms;
    now = now_ms;
    if (on)
        code = fi_stm32_dac_code();
    __set_PRIMASK(primask);

    if (on)
    {
        if (!adc_conv_checked(ADC2, 17, 3, &adc_code) || !adc_conv_checked(ADC2, 17, 3, &adc_code))
        {
            fi_dac_error = 5u;
            fi_dac_stop();
            on = 0;
            error = fi_dac_error;
        }
        else
        {
            adc_mv = adc_code * vdda / 4095u;
            left = (uint32_t)(now - start_ms) < lease ? lease - (now - start_ms) : 0u;
        }
    }
    ok();
    kvs("mode", mode == 1 ? "direct" : (mode == 2 ? "sense_raw" : (mode == 3 ? "pulse" : "off")));
    kv("on", on);
    kv("unwired", unwired);
    kvu("mv", requested_mv);
    kvu("source_mv", source_mv);
    kvu("adc_mv", adc_mv);
    kvu("dac_code", code);
    kvu("lease_left_ms", left);
    kvu("samples", samples);
    kvu("overrun", overruns);
    kvu("error", error);
    kvu("events", events);
    done();
}

static int fi_dac_begin(uint32_t baseline_mv, uint32_t sample_ms, uint32_t lease, int mode,
                        int unwired)
{
    uint32_t vdda = adc_vdda_last();
    uint32_t code;

    if (!fi_dac_start_allowed(unwired) || vdda < 1800u || vdda > 3600u || baseline_mv < 200u ||
        baseline_mv > vdda - 200u || lease < 100u || lease > 30000u)
        return 0;
    code = (baseline_mv * 4095u + vdda / 2u) / vdda;
    if (!fi_stm32_dac_enable(code))
        return 0;
    delay_us(50);
    if (fi_stm32_dac_code() != code)
    {
        fi_stm32_dac_disable();
        return 0;
    }
    fi_dac_start_ms = now_ms;
    fi_dac_lease_ms = lease;
    fi_dac_sample_ms = sample_ms;
    fi_dac_next_ms = now_ms + sample_ms;
    fi_dac_requested_mv = baseline_mv;
    fi_dac_source_mv = 0u;
    fi_dac_samples = 0u;
    fi_dac_overruns = 0u;
    fi_dac_error = 0u;
    fi_dac_pulse_events = 0u;
    fi_dac_mode = mode;
    fi_dac_unwired = unwired;
    fi_dac_on = 1;
    return 1;
}

static void fi_dac_process(void)
{
    struct fi_analog_output output;
    enum fi_analog_status result;
    uint32_t adc_code;

    if (!fi_dac_on)
        return;
    if ((uint32_t)(now_ms - fi_dac_start_ms) >= fi_dac_lease_ms)
    {
        fi_dac_stop();
        return;
    }
    if (flt || armed || pwm.out || (prot_state && pin_read(GPIOA, 10) != (fi_dac_unwired ? 1 : 0)))
    {
        fi_dac_error = 3u;
        fi_dac_stop();
        return;
    }
    if (fi_dac_mode == 3)
    {
        uint32_t code;
        uint32_t supply_mv;
        uint32_t elapsed_ms;
        uint32_t event_ms;

        elapsed_ms = (uint32_t)(now_ms - fi_dac_start_ms);
        event_ms = fi_dac_pulse_next.at_ns / 1000000u;
        if (!fi_dac_pulse_ready || elapsed_ms < event_ms)
            return;
        if (elapsed_ms - event_ms > 1u)
        {
            fi_dac_overruns++;
            fi_dac_error = 4u;
            fi_dac_stop();
            return;
        }
        supply_mv = adc_vdda_last();
        if (supply_mv == 0u)
        {
            fi_dac_error = 5u;
            fi_dac_stop();
            return;
        }
        code = ((uint32_t)fi_dac_pulse_next.value * 4095u + supply_mv / 2u) / supply_mv;
        if (!fi_stm32_dac_write(code))
        {
            fi_dac_error = 2u;
            fi_dac_stop();
            return;
        }
        fi_dac_requested_mv = (uint32_t)fi_dac_pulse_next.value;
        fi_dac_pulse_events++;
        fi_dac_pulse_ready = fi_cursor_next(&fi_dac_pulse_cursor, &fi_dac_pulse_next) == 1;
        if (!fi_dac_pulse_ready)
        {
            fi_dac_stop();
            if (fi_camp_response_enabled)
            {
                fi_camp_response_output_off_ms = now_ms;
                fi_camp_response_output_off_seen = 1;
            }
        }
        return;
    }
    if (fi_dac_mode != 2 || (int32_t)(now_ms - fi_dac_next_ms) < 0)
        return;
    if ((uint32_t)(now_ms - fi_dac_next_ms) >= fi_dac_sample_ms)
        fi_dac_overruns++;
    fi_dac_next_ms += fi_dac_sample_ms;
    if (!adc_conv_checked(ADC3, 5, 3, &adc_code) || !adc_conv_checked(ADC3, 5, 3, &adc_code))
    {
        fi_dac_error = 5u;
        fi_dac_stop();
        return;
    }
    result = fi_analog_push(&fi_dac_sense, adc_code, &output);
    if (result != FI_ANALOG_OK || !fi_stm32_dac_write(output.dac_code))
    {
        fi_dac_error = result != FI_ANALOG_OK ? (uint32_t)result + 10u : 2u;
        fi_dac_stop();
        return;
    }
    fi_dac_requested_mv = output.commanded_mv;
    fi_dac_source_mv = output.source_mv;
    fi_dac_samples++;
}

static void fi_dac_pulse_capability(struct fi_capability *capability, uint32_t vdda)
{
    memset(capability, 0, sizeof *capability);
    capability->mode = FI_MODE_DAC_CONTROL;
    capability->quantum_ns = 1000000u;
    capability->min_dwell_ns = 1000000u;
    capability->max_delay_ns = 4000000000u;
    capability->max_period_ns = 4000000000u;
    capability->max_count = 64u;
    capability->max_total_ns = 4000000000u;
    capability->value_min = 200;
    capability->value_max = (int32_t)vdda - 200;
}

static int fi_dac_pulse_plan(const int32_t *values, struct fi_plan *plan)
{
    if (values[0] < 200 || values[1] < -3000 || values[1] > 3000 || values[2] < 0 ||
        values[2] > 4000 || values[3] < 1 || values[3] > 4000 || values[4] < 0 ||
        values[4] > 4000 || values[5] < 1 || values[5] > 64 || values[6] < 100 || values[6] > 4000)
        return 0;
    memset(plan, 0, sizeof *plan);
    plan->version = FI_PLAN_VERSION;
    plan->mode = FI_MODE_DAC_CONTROL;
    plan->trigger = FI_TRIGGER_TIMER;
    plan->baseline = values[0];
    plan->delay_ns = (uint32_t)values[2] * 1000000u;
    plan->period_ns = (uint32_t)values[3] * 1000000u;
    plan->interval_ns = (uint32_t)values[4] * 1000000u;
    plan->count = (uint32_t)values[5];
    plan->lease_ns = (uint32_t)values[6] * 1000000u;
    plan->point_count = 1u;
    plan->points[0].at_ns = 0u;
    plan->points[0].delta = values[1];
    return 1;
}

static int fi_dac_pulse_start_plan(const struct fi_plan *plan, int unwired)
{
    struct fi_capability capability;
    uint32_t vdda = adc_vdda_last();

    if (vdda < 1800u || vdda > 3600u || plan->lease_ns % 1000000u != 0u)
        return 0;
    fi_dac_pulse_capability(&capability, vdda);
    if (fi_cursor_init(&fi_dac_pulse_cursor, plan, &capability) != FI_OK ||
        fi_dac_pulse_cursor.end_ns + 1000000u > plan->lease_ns ||
        fi_cursor_next(&fi_dac_pulse_cursor, &fi_dac_pulse_next) != 1)
        return 0;
    fi_dac_pulse_ready = 1;
    if (!fi_dac_begin((uint32_t)plan->baseline, 0u, plan->lease_ns / 1000000u, 3, unwired))
    {
        fi_dac_pulse_ready = 0;
        return 0;
    }
    return 1;
}

static int fi_dac_pulse_begin(const int32_t *values, int unwired)
{
    struct fi_plan plan;

    return fi_dac_pulse_plan(values, &plan) && fi_dac_pulse_start_plan(&plan, unwired);
}

static int fi_camp_running(void)
{
    return fi_camp.state == FI_CAMPAIGN_WAIT || fi_camp.state == FI_CAMPAIGN_ACTIVE;
}

static int fi_diag_idle_safe(void)
{
    return !armed && !program_active && !program_owns_output && !pwm.out && !fi_dac_on &&
#if defined(BOARD_A_FI_PERIOD_DMA)
           !fi_period_active &&
#endif
           !fi_stm32_dac_enabled() && !fi_camp_running() && !clone_sweep.active &&
           !clone_train.active && !clone_train_log_open && !clone_train_log_pending &&
           !fi_pwm_pulse.active && !fi_camp_trigger_capture && !fi_camp_response_armed &&
           !log_busy() && !cap.on && !flt && adc_healthy() && pin_read(GPIOA, 9) &&
           (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) == 0u &&
           (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) != 0u;
}

static void fi_diag_report_status(void)
{
    ok();
    kvs("diag", "status");
    kv("configured", fi_diag_record.state != FI_DIAG_EMPTY);
    fi_kvu_full("id", fi_diag_record.id);
    kvs("state", fi_diag_state_name(fi_diag_record.state));
    kvu("count", fi_diag_record.count);
    kvu("expected", fi_diag_record.config.expected);
    kvu("interval_ms", fi_diag_record.config.interval_ms);
    kvu("low_code", fi_diag_record.config.low_code);
    kvu("high_code", fi_diag_record.config.high_code);
    kvu("below", fi_diag_record.below);
    kvu("above", fi_diag_record.above);
    fi_kvu_full("crc", fi_diag_record.crc);
    kv("armed", armed);
    kv("out", pwm.out);
    done();
}

static int fi_diag_command(char **args, int count)
{
    int32_t values[4];
    int32_t page;
    struct fi_diag_config config;
    uint32_t first;
    uint32_t n;
    uint32_t index;

    if (eq(args[0], "FI_DIAG?"))
    {
        if (count != 1)
            err("FI_DIAG_ARGUMENT");
        else
            fi_diag_report_status();
        return 1;
    }
    if (eq(args[0], "FI_DIAG_CFG"))
    {
        if (count != 6 || !eq(args[1], "SENSE") || !to_int(args[2], &values[0]) ||
            !to_int(args[3], &values[1]) || !to_int(args[4], &values[2]) ||
            !to_int(args[5], &values[3]) || values[0] < 0 || values[1] < 0 || values[2] < 0 ||
            values[3] < 0)
        {
            err("FI_DIAG_ARGUMENT");
            return 1;
        }
        config.interval_ms = (uint32_t)values[0];
        config.expected = (uint32_t)values[1];
        config.low_code = (uint32_t)values[2];
        config.high_code = (uint32_t)values[3];
        if (!fi_diag_idle_safe() || !fi_diag_configure(&fi_diag_record, &config))
        {
            err("FI_DIAG_DENIED");
            return 1;
        }
        ok();
        kvs("diag", "cfg");
        kvs("channel", "SENSE");
        kvu("interval_ms", config.interval_ms);
        kvu("expected", config.expected);
        kvu("low_code", config.low_code);
        kvu("high_code", config.high_code);
        done();
        return 1;
    }
    if (eq(args[0], "FI_DIAG_START"))
    {
        if (count != 1 || !fi_diag_idle_safe() || !fi_diag_start(&fi_diag_record, now_ms))
        {
            err("FI_DIAG_DENIED");
            return 1;
        }
        ok();
        kvs("diag", "start");
        fi_kvu_full("id", fi_diag_record.id);
        kvs("state", "running");
        kvu("count", 0u);
        kvu("expected", fi_diag_record.config.expected);
        kvu("interval_ms", fi_diag_record.config.interval_ms);
        kvu("low_code", fi_diag_record.config.low_code);
        kvu("high_code", fi_diag_record.config.high_code);
        fi_kvu_full("crc", 0u);
        done();
        return 1;
    }
    if (eq(args[0], "FI_DIAG_CANCEL"))
    {
        if (count != 1 || !fi_diag_cancel(&fi_diag_record))
        {
            err("FI_DIAG_NOT_RUNNING");
            return 1;
        }
        ok();
        kvs("diag", "cancel");
        fi_kvu_full("id", fi_diag_record.id);
        kvs("state", "cancelled");
        kvu("count", fi_diag_record.count);
        fi_kvu_full("crc", fi_diag_record.crc);
        done();
        return 1;
    }
    if (eq(args[0], "FI_DIAG_PAGE"))
    {
        if (count != 2 || !to_int(args[1], &page) || page < 0 ||
            !fi_diag_page(&fi_diag_record, (uint32_t)page, &first, &n))
        {
            err("FI_DIAG_EMPTY");
            return 1;
        }
        ok();
        kvs("diag", "page");
        fi_kvu_full("id", fi_diag_record.id);
        kvs("state", fi_diag_state_name(fi_diag_record.state));
        kvu("page", (uint32_t)page);
        kvu("first", first);
        kvu("n", n);
        kvu("total", fi_diag_record.count);
        fi_kvu_full("crc", fi_diag_record.crc);
        put(" d=");
        for (index = first; index < first + n; ++index)
        {
            if (index != first)
                put(",");
            connected_put_u32(fi_diag_record.samples[index].code);
            put(":");
            connected_put_u32(fi_diag_record.samples[index].tick_ms);
        }
        done();
        return 1;
    }
    return 0;
}

static int fi_diag_command_allowed(const char *name)
{
    return eq(name, "FI_DIAG?") || eq(name, "FI_DIAG_PAGE") || eq(name, "FI_DIAG_CANCEL") ||
           eq(name, "ST?") || eq(name, "STATUS") || eq(name, "ID?") || eq(name, "STOP") ||
           eq(name, "RESET");
}

static void fi_diag_poll(void)
{
    uint32_t raw;
    struct fi_diag_observation observation;

    if (fi_diag_record.state != FI_DIAG_RUNNING)
        return;
    if (!fi_diag_idle_safe())
    {
        (void)fi_diag_unavailable(&fi_diag_record);
        return;
    }
    if (fi_diag_due(&fi_diag_record, now_ms) != FI_DIAG_SAMPLE_DUE)
        return;
    if (!adc_conv_checked(ADC3, 5, 3, &raw) || !adc_conv_checked(ADC3, 5, 3, &raw))
    {
        (void)fi_diag_unavailable(&fi_diag_record);
        return;
    }
    observation.tick_ms = now_ms;
    observation.code = raw;
    observation.valid = 1;
    (void)fi_diag_submit(&fi_diag_record, &observation);
}

static void fi_camp_safe(void *context)
{
    (void)context;
    if (program_owns_output || pwm.out || armed)
        disarm(C_CMD);
    fi_dac_stop();
    fi_stm32_dac_disable();
}

static int fi_camp_safe_confirm(void *context)
{
    (void)context;
#if defined(BOARD_A_FI_US_DEV)
    if (fi_camp_us_mode &&
        (fi_us_started || (TIM3->CR1 & TIM_CR1_CEN) != 0u ||
         (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) != 0u ||
         (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u || !pin_read(GPIOA, 9)))
        return 0;
#endif
    return fi_dac_on == 0 && fi_stm32_dac_enabled() == 0 && pwm.out == 0 && armed == 0;
}

static int connected_clone_train_log_start(const struct fi_clone_train *prepared)
{
    struct fi_train_log_context context;
    struct fi_log_record records[FI_TRAIN_LOG_START_RECORDS];
    enum fi_store_status status;
    uint32_t index;

    if (prepared == NULL || clone_train_log_open || clone_train_log_pending ||
        fi_flash_status != (uint32_t)FI_STORE_OK ||
        fi_store_free_slots(&fi_flash_store) < FI_TRAIN_LOG_RESERVED_RECORDS || fi_camp_running() ||
        !fi_camp_safe_confirm(NULL))
        return 0;
    context.first_sequence = fi_flash_store.next_sequence;
    context.uptime_ms = now_ms;
    context.source_period = clone_period;
    context.source_compare = clone_compare;
    context.source_samples = clone_samples;
    context.input_samples = clone_input_samples;
    context.line_samples = clone_line_samples;
    if (!fi_train_log_start(prepared, &context, records))
        return 0;
    for (index = 0u; index < FI_TRAIN_LOG_START_RECORDS; ++index)
    {
        status = fi_store_append(&fi_flash_store, &records[index]);
        if (status != FI_STORE_OK)
        {
            fi_flash_status = (uint32_t)status;
            clone_train_log_error = (uint32_t)status;
            return 0;
        }
    }
    clone_train_log_attempt = context.first_sequence;
    clone_train_log_start_ms = now_ms;
    clone_train_log_error = (uint32_t)FI_STORE_OK;
    clone_train_log_open = 1;
    return 1;
}

static void connected_clone_train_log_poll(void)
{
    enum fi_store_status status;

    if (!clone_train_log_pending || !fi_camp_safe_confirm(NULL))
        return;
    status = fi_store_append(&fi_flash_store, &clone_train_log_terminal);
    if (status == FI_STORE_UNSAFE)
        return;
    clone_train_log_pending = 0;
    clone_train_log_error = (uint32_t)status;
    if (status == FI_STORE_OK)
        clone_train_log_terminal_seq = clone_train_log_terminal.sequence;
    else
        fi_flash_status = (uint32_t)status;
}

static void fi_flash_open(void)
{
    struct fi_store_io io;

    io.safe_confirm = fi_camp_safe_confirm;
    io.program64 = fi_stm32_program64;
    fi_flash_status =
        (uint32_t)fi_store_open(&fi_flash_store, (const uint8_t *)(uintptr_t)FI_STM32_LOG_BASE,
                                FI_STM32_LOG_BASE, FI_STM32_LOG_BYTES, &io, NULL);
}

static int fi_camp_append(void *context, const struct fi_log_record *record)
{
    enum fi_store_status status;

    (void)context;
    if (fi_flash_status != (uint32_t)FI_STORE_OK || fi_ram_storage.used >= FI_RAM_LOG_SLOTS)
        return 0;
    if (fi_camp_ram_only)
        return record->sequence == fi_ram_storage.next_sequence &&
               fi_ram_record_store_append(&fi_ram_storage, record);
    status = fi_store_append(&fi_flash_store, record);
    if (status != FI_STORE_OK)
    {
        fi_flash_status = (uint32_t)status;
        return 0;
    }
    return fi_ram_record_store_append(&fi_ram_storage, record);
}

static int fi_camp_start(void *context, const struct fi_plan *plan, uint32_t attempt)
{
    struct fi_plan output_plan;
    uint32_t vdda;
    uint32_t sample;

    (void)context;
    if ((plan->trigger != FI_TRIGGER_TIMER && plan->trigger != FI_TRIGGER_SENSE_THRESHOLD &&
         plan->trigger != FI_TRIGGER_PWM_EDGE && plan->trigger != FI_TRIGGER_PATTERN &&
         plan->trigger != FI_TRIGGER_RULE) ||
        plan->point_count == 0u || plan->point_count > FI_MAX_POINTS ||
        plan->points[0].at_ns != 0u ||
        (plan->offset_ns < 0
#if defined(BOARD_A_FI_US_DEV)
         && !fi_camp_us_mode
#endif
         ))
        return 0;
    if (fi_camp_response_enabled)
    {
        fi_camp_response_output_off_seen = 0;
        fi_camp_response_output_off_ms = 0u;
        vdda = adc_vdda_last();
        if (flt || !adc_healthy() || vdda < 1800u || vdda > 3600u ||
            !adc_conv_checked(ADC3, 5, 3, &sample) || !adc_conv_checked(ADC3, 5, 3, &sample))
        {
#if defined(BOARD_A_FI_US_DEV)
            if (fi_camp_us_mode)
                (void)fi_campaign_set_backend_detail(&fi_camp,
                                                     (uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
#endif
            return 0;
        }
        fi_camp_response_baseline.sense_mv = (sample * vdda * 2u + 2047u) / 4095u;
        fi_camp_response_baseline.valid = 1u;
        fi_camp_response_armed = 0;
        fi_camp_response_sample_id = 0u;
    }
#if defined(BOARD_A_FI_US_DEV)
    if (fi_camp_us_mode)
        return fi_camp_us_action_start(plan, attempt);
#endif
    (void)attempt;
    if (plan->mode == FI_MODE_DAC_CONTROL)
        return fi_dac_pulse_start_plan(plan, fi_camp_unwired);
    if (plan->mode == FI_MODE_PWM_DUTY)
    {
        output_plan = *plan;
        output_plan.trigger = FI_TRIGGER_TIMER;
        return fi_pwm_pulse_start_plan(&output_plan, fi_camp_unwired);
    }
    return 0;
}

static int fi_camp_observe(void *context, struct fi_observation *observation)
{
    uint32_t sample;
    uint32_t source_mv;
    uint32_t vdda;
    uint32_t packed;
    uint32_t response_tick;
    struct fi_response_sample response_sample;
    enum fi_response_result response_result;

    (void)context;
#if defined(BOARD_A_FI_US_DEV)
    if (fi_camp_us_mode)
    {
        uint32_t expected_events;

        if (fi_us_dev.active != 0u)
        {
            if (!fi_us_started || !armed || !program_owns_output || !managed_unwired || !pwm.out ||
                flt || pwm.per != fi_camp_pwm_per || pwm.lim_lo != fi_camp_pwm_low ||
                pwm.lim_hi != fi_camp_pwm_high || !pin_read(GPIOA, 10) || pin_read(GPIOA, 9) ||
                (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) == 0u ||
                (TIM3->CR1 & TIM_CR1_CEN) == 0u)
            {
                (void)fi_campaign_set_backend_detail(&fi_camp,
                                                     (uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
                disarm(C_SYS);
                return -1;
            }
            return 0;
        }
        expected_events = (fi_camp.active_plan.point_count + 1u) * fi_camp.active_plan.count;
        if (fi_us_dev.terminal != (uint32_t)FI_STM32_US_DONE ||
            fi_us_dev.applied != expected_events)
        {
            (void)fi_campaign_set_backend_detail(&fi_camp, (uint32_t)FI_BACKEND_DETAIL_TIMER_FAULT);
            if (fi_us_started)
                disarm(C_SYS);
            return -1;
        }
        if (fi_us_started)
            disarm(C_CMD);
        if (!fi_camp_safe_confirm(NULL) || (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) != 0u ||
            (TIM3->CR1 & TIM_CR1_CEN) != 0u)
        {
            (void)fi_campaign_set_backend_detail(&fi_camp,
                                                 (uint32_t)FI_BACKEND_DETAIL_OUTPUT_STILL_ON);
            return -1;
        }
        if (fi_camp_response_enabled && !fi_camp_response_output_off_seen)
        {
            fi_camp_response_output_off_ms = now_ms;
            fi_camp_response_output_off_seen = 1;
        }
    }
    else
#endif
        if (fi_camp.active_plan.mode == FI_MODE_DAC_CONTROL)
    {
        if (fi_dac_on)
            return 0;
        if (fi_dac_error != 0u || fi_dac_overruns != 0u ||
            fi_dac_pulse_events !=
                (fi_camp.active_plan.point_count + 1u) * fi_camp.active_plan.count)
            return -1;
    }
    else if (fi_camp.active_plan.mode == FI_MODE_PWM_DUTY)
    {
        if (fi_pwm_pulse.active && armed && pwm.out)
            return 0;
        if (fi_pwm_pulse.error != 0u || armed || pwm.out ||
            fi_pwm_pulse.events !=
                (fi_camp.active_plan.point_count + 1u) * fi_camp.active_plan.count)
            return -1;
    }
    else
        return -1;
    if (fi_camp_response_enabled)
    {
        if (!fi_camp_safe_confirm(NULL))
            return -1;
        if (!fi_camp_response_output_off_seen)
            return -1;
        response_tick = now_ms;
        if (!fi_camp_response_armed)
        {
            if (!fi_response_rules_arm(&fi_camp_response_state, &fi_camp_response_state.spec,
                                       &fi_camp_response_baseline, fi_camp_response_output_off_ms))
                return -1;
            fi_camp_response_armed = 1;
            fi_camp_response_last_sample_ms = response_tick - 1u;
        }
        if (response_tick == fi_camp_response_last_sample_ms)
            return 0;
        vdda = adc_vdda_last();
        if (flt || !adc_healthy() || vdda < 1800u || vdda > 3600u ||
            !adc_conv_checked(ADC3, 5, 3, &sample) || !adc_conv_checked(ADC3, 5, 3, &sample))
            return -1;
        /* SysTick may advance during conversion; timestamp and guard use
           this same completed-conversion snapshot. */
        response_tick = now_ms;
        if (fi_camp_response_sample_id == 0u && response_tick - fi_camp_response_output_off_ms >
                                                    FI_CAMP_RESPONSE_MAX_FIRST_SAMPLE_LATENCY_MS)
            return -1;
        fi_camp_response_last_sample_ms = response_tick;
        source_mv = (sample * vdda * 2u + 2047u) / 4095u;
        memset(&response_sample, 0, sizeof response_sample);
        fi_camp_response_sample_id++;
        response_sample.sample_id = fi_camp_response_sample_id;
        response_sample.now_ms = response_tick;
        response_sample.valid_mask = FI_RESPONSE_SENSE_VALID | FI_RESPONSE_PA10_VALID;
        response_sample.sense_mv = source_mv;
        response_sample.pa10_high = pin_read(GPIOA, 10) ? 1u : 0u;
        response_result = fi_response_rules_feed(&fi_camp_response_state, &response_sample);
        if (response_result == FI_RESPONSE_WAIT)
            return 0;
        if (response_result == FI_RESPONSE_FAULT)
            return -1;
        packed = fi_camp_response_baseline.sense_mv | (source_mv << 13u);
        if (response_result == FI_RESPONSE_MATCH)
            packed |= FI_RESPONSE_RESULT_MATCH_BIT;
        observation->kind = FI_OBS_RESPONSE_RULE;
        observation->valid = 1u;
        observation->value = (int32_t)packed;
        return 1;
    }
    if (!adc_conv_checked(ADC3, 5, 3, &sample) || !adc_conv_checked(ADC3, 5, 3, &sample))
        return -1;
    source_mv = (sample * adc_vdda_last() * 2u + 2047u) / 4095u;
    observation->kind = FI_OBS_ANALOG_RANGE;
    observation->valid = 1u;
    observation->value = (int32_t)source_mv;
    return 1;
}

static void fi_camp_response_reset(void)
{
    memset(&fi_camp_response_state, 0, sizeof fi_camp_response_state);
    memset(&fi_camp_response_baseline, 0, sizeof fi_camp_response_baseline);
    fi_camp_response_node_mask = 0u;
    fi_camp_response_sample_id = 0u;
    fi_camp_response_last_sample_ms = 0u;
    fi_camp_response_output_off_ms = 0u;
    fi_camp_response_output_off_seen = 0;
    fi_camp_response_enabled = 0;
    fi_camp_response_armed = 0;
}

static void fi_camp_clear(void)
{
    fi_camp_trigger_stop_capture();
    (void)fi_ram_record_store_init(&fi_ram_storage, fi_ram_log, FI_RAM_LOG_SLOTS);
    memset(&fi_camp, 0, sizeof fi_camp);
    memset(&fi_camp_sweep, 0, sizeof fi_camp_sweep);
    fi_camp_axis_count = 0u;
    fi_camp_base_set = 0;
    fi_camp_predicate_set = 0;
    fi_camp_ready = 0;
    fi_camp_unwired = 0;
    fi_camp_ram_only = 0;
    fi_ram_log_volatile = 0;
    fi_camp_trigger_enabled = 0;
    fi_camp_trigger_wait = 0;
    fi_camp_trigger_outside = 0;
    fi_camp_trigger_inside_count = 0u;
    fi_camp_trigger_min_mv = 0u;
    fi_camp_trigger_max_mv = 0u;
    fi_camp_trigger_timeout_ms = 0u;
    fi_camp_trigger_last_mv = 0u;
    fi_camp_trigger_armed_attempt = 0u;
    fi_camp_trigger_cooldown = 0;
    fi_camp_trigger_min_hi = 0u;
    fi_camp_trigger_max_hi = 0u;
    fi_camp_trigger_last_hi = 0u;
    fi_camp_trigger_last_per = 0u;
    fi_camp_trigger_pwm_read_n = 0u;
    fi_camp_trigger_capture_loss = 0u;
    fi_camp_trigger_capture = 0;
    memset(&fi_camp_pwm_pattern, 0, sizeof fi_camp_pwm_pattern);
    fi_camp_pwm_pattern_steps = 0u;
    memset(&fi_camp_rule_state, 0, sizeof fi_camp_rule_state);
    fi_camp_rule_node_mask = 0u;
    fi_camp_rule_stage_mask = 0u;
    fi_camp_rule_sample_id = 0u;
    fi_camp_rule_last_processed = 0u;
    fi_camp_rule_event_last_tim4_cnt = 0u;
    fi_camp_rule_needs_pwm = 0;
    fi_camp_rule_needs_sense = 0;
    fi_camp_rule_needs_events = 0;
    fi_camp_rule_event_needs_comp = 0;
    fi_camp_rule_event_needs_tim4 = 0;
#if defined(BOARD_A_FI_US_DEV)
    fi_camp_us_mode = 0;
    fi_camp_us_match_valid = 0;
    fi_camp_us_match_attempt = 0u;
    fi_camp_us_match_cycle = 0u;
    memset(&fi_camp_us_match_sample, 0, sizeof fi_camp_us_match_sample);
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
    memset(&fi_camp_shape_spec, 0, sizeof fi_camp_shape_spec);
    fi_camp_shape_event_count = 0u;
    fi_camp_shape_staged = 0;
    fi_camp_shape_mode = 0;
    fi_camp_shape_grid_axis_count = 0u;
    fi_camp_shape_grid_anchor_mask = 0u;
    fi_camp_shape_grid_committed_anchor_mask = 0u;
    fi_camp_shape_grid_config_records = 0u;
    fi_camp_shape_grid_mode = 0;
    fi_camp_shape_grid_active_valid = 0;
#endif
    fi_camp_response_reset();
    fi_dac_pulse_events = 0u;
    memset(&fi_pwm_pulse, 0, sizeof fi_pwm_pulse);
}

static void fi_pwm_pulse_capability(struct fi_capability *capability)
{
    memset(capability, 0, sizeof *capability);
    capability->mode = FI_MODE_PWM_DUTY;
    capability->quantum_ns = 1000000u;
    capability->min_dwell_ns = 1000000u;
    capability->max_delay_ns = 4000000000u;
    capability->max_period_ns = 4000000000u;
    capability->max_count = 64u;
    capability->max_total_ns = 4000000000u;
    capability->value_min = 1;
    capability->value_max = 4094;
}

static int fi_pwm_pulse_plan(const int32_t *values, struct fi_plan *plan)
{
    if (values[0] < 1 || values[0] > 4094 || values[1] < -4093 || values[1] > 4093 ||
        values[2] < 0 || values[2] > 4000 || values[3] < 1 || values[3] > 4000 || values[4] < 0 ||
        values[4] > 4000 || values[5] < 1 || values[5] > 64 || values[6] < 100 || values[6] > 4000)
        return 0;
    memset(plan, 0, sizeof *plan);
    plan->version = FI_PLAN_VERSION;
    plan->mode = FI_MODE_PWM_DUTY;
    plan->trigger = FI_TRIGGER_TIMER;
    plan->baseline = values[0];
    plan->delay_ns = (uint32_t)values[2] * 1000000u;
    plan->period_ns = (uint32_t)values[3] * 1000000u;
    plan->interval_ns = (uint32_t)values[4] * 1000000u;
    plan->count = (uint32_t)values[5];
    plan->lease_ns = (uint32_t)values[6] * 1000000u;
    plan->point_count = 1u;
    plan->points[0].delta = values[1];
    return 1;
}

static uint32_t fi_camp_period_step_count(void)
{
    uint32_t index;
    uint32_t count = 0u;

    for (index = 0u; index < fi_camp_pwm_pattern.count && index < FI_PWM_SEQUENCE_MAX_STEPS;
         ++index)
    {
        if (fi_camp_pwm_pattern.steps[index].minimum_period_ticks != 0u)
            count++;
    }
    return count;
}

static uint32_t fi_camp_rule_hash_word(uint32_t hash, uint32_t value)
{
    return (hash ^ value) * 16777619u;
}

#if defined(BOARD_A_FI_SHAPE_DEV)
static uint64_t fi_camp_shape_grid_hash_word(uint64_t hash, uint32_t value)
{
    const uint64_t prime = (((uint64_t)0x100u) << 32u) | (uint64_t)0x1b3u;
    uint32_t index;

    for (index = 0u; index < 4u; ++index)
    {
        hash ^= (uint64_t)(value & 0xffu);
        hash *= prime;
        value >>= 8u;
    }
    return hash;
}

static uint64_t fi_camp_shape_grid_spec_hash(const struct fi_shape_spec *spec)
{
    uint64_t hash = (((uint64_t)0xcbf29ce4u) << 32u) | (uint64_t)0x84222325u;
    uint32_t index;

    hash = fi_camp_shape_grid_hash_word(hash, spec->kind);
    hash = fi_camp_shape_grid_hash_word(hash, spec->trigger);
    hash = fi_camp_shape_grid_hash_word(hash, (uint32_t)spec->baseline_code);
    hash = fi_camp_shape_grid_hash_word(hash, (uint32_t)spec->delta_code);
    hash = fi_camp_shape_grid_hash_word(hash, spec->delay_us);
    hash = fi_camp_shape_grid_hash_word(hash, (uint32_t)spec->offset_us);
    hash = fi_camp_shape_grid_hash_word(hash, spec->width_us);
    hash = fi_camp_shape_grid_hash_word(hash, spec->gap_us);
    hash = fi_camp_shape_grid_hash_word(hash, spec->pulse_count);
    hash = fi_camp_shape_grid_hash_word(hash, spec->interval_us);
    hash = fi_camp_shape_grid_hash_word(hash, spec->burst_count);
    hash = fi_camp_shape_grid_hash_word(hash, spec->lease_ms);
    hash = fi_camp_shape_grid_hash_word(hash, spec->max_lateness_us);
    hash = fi_camp_shape_grid_hash_word(hash, spec->steps);
    hash = fi_camp_shape_grid_hash_word(hash, spec->anchor_count);
    for (index = 0u; index < FI_SHAPE_MAX_ANCHORS; ++index)
    {
        hash = fi_camp_shape_grid_hash_word(hash, spec->anchors[index].at_us);
        hash = fi_camp_shape_grid_hash_word(hash, (uint32_t)spec->anchors[index].delta_code);
    }
    return hash;
}

static void fi_camp_shape_grid_watchdog(void *context)
{
    (void)context;
    IWDG->KR = 0xAAAAu;
}

static int fi_camp_shape_grid_get(void *context, uint32_t index, struct fi_plan *plan)
{
    const struct fi_shape_sweep *sweep = (const struct fi_shape_sweep *)context;

    if (sweep == NULL || plan == NULL)
        return 0;
    if (fi_camp_shape_grid_admitting)
        fi_camp_shape_grid_watchdog(NULL);
    if (fi_camp_shape_grid_active_valid && sweep == &fi_camp_shape_grid &&
        index == fi_camp_shape_grid_active_attempt)
    {
        *plan = fi_camp_shape_grid_active_plan;
        return 1;
    }
    if (fi_shape_sweep_get(sweep, index, &fi_camp_shape_grid_candidate) != FI_SHAPE_SWEEP_OK)
        return 0;
    *plan = fi_camp_shape_grid_candidate.plan;
    return 1;
}

static int fi_camp_shape_grid_plan_equal(const struct fi_plan *left, const struct fi_plan *right)
{
    uint32_t index;

    if (left == NULL || right == NULL || left->version != right->version ||
        left->mode != right->mode || left->trigger != right->trigger ||
        left->baseline != right->baseline || left->offset_ns != right->offset_ns ||
        left->delay_ns != right->delay_ns || left->period_ns != right->period_ns ||
        left->interval_ns != right->interval_ns || left->count != right->count ||
        left->lease_ns != right->lease_ns || left->point_count != right->point_count ||
        left->point_count > FI_MAX_POINTS)
        return 0;
    for (index = 0u; index < left->point_count; ++index)
    {
        if (left->points[index].at_ns != right->points[index].at_ns ||
            left->points[index].delta != right->points[index].delta)
            return 0;
    }
    return 1;
}

static int fi_camp_shape_grid_prime(uint32_t attempt)
{
    fi_camp_shape_grid_active_valid = 0;
    if (!fi_camp_shape_grid_mode || attempt >= fi_camp_shape_grid.total ||
        attempt >= FI_CAMP_SHAPE_GRID_FINGERPRINTS ||
        fi_shape_sweep_get(&fi_camp_shape_grid, attempt, &fi_camp_shape_grid_candidate) !=
            FI_SHAPE_SWEEP_OK ||
        fi_camp_shape_grid_spec_hash(&fi_camp_shape_grid_candidate.spec) !=
            fi_camp_shape_grid_spec_hashes[attempt])
        return 0;
    fi_camp_shape_grid_active_spec = fi_camp_shape_grid_candidate.spec;
    fi_camp_shape_grid_active_plan = fi_camp_shape_grid_candidate.plan;
    fi_camp_shape_grid_active_attempt = attempt;
    fi_camp_shape_grid_active_valid = 1;
    return 1;
}
#endif

static uint32_t fi_camp_rule_hash(void)
{
    uint32_t hash = 2166136261u;
    uint32_t index;
    const struct fi_trigger_rule_node *node;
    const struct fi_trigger_rule_stage *stage;

    hash = fi_camp_rule_hash_word(hash, fi_camp_rule_state.spec.node_count);
    hash = fi_camp_rule_hash_word(hash, fi_camp_rule_state.spec.stage_count);
    hash = fi_camp_rule_hash_word(hash, fi_camp_trigger_timeout_ms);
    for (index = 0u; index < fi_camp_rule_state.spec.node_count; ++index)
    {
        node = &fi_camp_rule_state.spec.nodes[index];
        hash = fi_camp_rule_hash_word(hash, node->kind);
        hash = fi_camp_rule_hash_word(hash, node->lower);
        hash = fi_camp_rule_hash_word(hash, node->upper);
        hash = fi_camp_rule_hash_word(hash, node->auxiliary_lower);
        hash = fi_camp_rule_hash_word(hash, node->auxiliary_upper);
        hash = fi_camp_rule_hash_word(hash, node->max_age_ticks);
    }
    for (index = 0u; index < fi_camp_rule_state.spec.stage_count; ++index)
    {
        stage = &fi_camp_rule_state.spec.stages[index];
        hash = fi_camp_rule_hash_word(hash, stage->first_node);
        hash = fi_camp_rule_hash_word(hash, stage->node_count);
        hash = fi_camp_rule_hash_word(hash, stage->minimum_delay_ticks);
        hash = fi_camp_rule_hash_word(hash, stage->maximum_delay_ticks);
    }
    return hash;
}

static int fi_camp_rule_complete(void)
{
    uint32_t nodes;
    uint32_t stages;

    nodes = fi_camp_rule_state.spec.node_count;
    stages = fi_camp_rule_state.spec.stage_count;
    if (nodes == 0u || nodes > FI_TRIGGER_RULE_MAX_NODES || stages == 0u ||
        stages > FI_TRIGGER_RULE_MAX_STAGES)
        return 0;
    if (fi_camp_rule_node_mask != (nodes == 32u ? UINT32_MAX : (1u << nodes) - 1u) ||
        fi_camp_rule_stage_mask != (1u << stages) - 1u)
        return 0;
    return fi_trigger_rules_valid_sampled(&fi_camp_rule_state.spec, 1u, fi_camp_trigger_timeout_ms);
}

static uint32_t fi_camp_rule_config_records(void)
{
    return 2u + 3u * fi_camp_rule_state.spec.node_count + 2u * fi_camp_rule_state.spec.stage_count;
}

static uint32_t fi_camp_response_hash(void)
{
    uint32_t hash = 2166136261u;
    uint32_t index;
    const struct fi_response_spec *spec = &fi_camp_response_state.spec;
    const struct fi_response_node *node;

    hash = fi_camp_rule_hash_word(hash, spec->node_count);
    hash = fi_camp_rule_hash_word(hash, spec->window_start_ms);
    hash = fi_camp_rule_hash_word(hash, spec->window_end_ms);
    hash = fi_camp_rule_hash_word(hash, spec->timeout_ms);
    for (index = 0u; index < spec->node_count && index < FI_RESPONSE_MAX_NODES; ++index)
    {
        node = &spec->nodes[index];
        hash = fi_camp_rule_hash_word(hash, node->kind);
        hash = fi_camp_rule_hash_word(hash, (uint32_t)node->lower);
        hash = fi_camp_rule_hash_word(hash, (uint32_t)node->upper);
        hash = fi_camp_rule_hash_word(hash, node->run_length);
        hash = fi_camp_rule_hash_word(hash, node->maximum_gap_ms);
    }
    return hash;
}

static int fi_camp_response_complete(void)
{
    uint32_t count = fi_camp_response_state.spec.node_count;
    uint32_t expected_mask;

    if (!fi_camp_response_enabled || count == 0u || count > FI_RESPONSE_MAX_NODES ||
        fi_camp_options.trigger_timeout_ms == 0u ||
        fi_camp_response_state.spec.timeout_ms > fi_camp_options.trigger_timeout_ms ||
        fi_camp_predicate.kind != FI_OBS_RESPONSE_RULE ||
        fi_camp_predicate.mask != FI_RESPONSE_RESULT_MATCH_BIT ||
        fi_camp_predicate.expected != (int32_t)FI_RESPONSE_RESULT_MATCH_BIT)
        return 0;
    expected_mask = count == 32u ? UINT32_MAX : (1u << count) - 1u;
    if (fi_camp_response_node_mask != expected_mask ||
        !fi_response_rules_valid_sampled(&fi_camp_response_state.spec, 1u) ||
        !fi_response_rules_external_sense_guarded(&fi_camp_response_state.spec))
        return 0;
    return 1;
}

static uint32_t fi_camp_response_config_records(void)
{
    return 2u + 3u * fi_camp_response_state.spec.node_count;
}

#if defined(BOARD_A_FI_SHAPE_DEV)
static uint32_t fi_camp_shape_grid_record_count(void)
{
    uint32_t index;
    uint32_t anchor_records = 0u;

    for (index = 0u; index < FI_SHAPE_MAX_ANCHORS; ++index)
    {
        if ((fi_camp_shape_grid_anchor_mask & (1u << index)) != 0u)
            anchor_records++;
    }
    /* Eleven self-describing grid/base records, two per axis, one TIM3 mode
       record, then the existing full RULE and response programs. */
    return 12u + anchor_records + 2u * fi_camp_shape_grid_axis_count +
           fi_camp_rule_config_records() + fi_camp_response_config_records();
}

static int fi_camp_shape_grid_prepare(const struct fi_capability *capability,
                                      const struct fi_shape_duty_context *shape_duty,
                                      uint32_t exact_records)
{
    struct fi_shape_sweep_ram_budget budget;
    struct fi_shape_campaign_compares compares;
    uint32_t index;
    uint32_t total;
    uint32_t maximum_points;
    uint32_t maximum_anchors;
    uint32_t minimum_records;

    fi_camp_shape_grid_active_valid = 0;
    fi_camp_shape_grid_active_attempt = 0u;
    if (capability == NULL || shape_duty == NULL || fi_camp_shape_grid_axis_count == 0u ||
        fi_camp_shape_grid_axis_count > FI_SHAPE_SWEEP_MAX_AXES || fi_camp_axis_count != 0u ||
        exact_records > FI_RAM_LOG_SLOTS - 2u)
        return 0;
    total = 1u;
    for (index = 0u; index < fi_camp_shape_grid_axis_count; ++index)
    {
        if (fi_camp_shape_grid_axes[index].choices == 0u ||
            total > FI_SHAPE_SWEEP_MAX_CANDIDATES / fi_camp_shape_grid_axes[index].choices)
            return 0;
        total *= fi_camp_shape_grid_axes[index].choices;
    }
    if (total > FI_CAMP_SHAPE_GRID_FINGERPRINTS ||
        !fi_ram_record_store_admit(&fi_ram_storage, exact_records, total))
        return 0;
    memset(&fi_camp_shape_grid, 0, sizeof fi_camp_shape_grid);
    fi_camp_shape_grid.base = fi_camp_shape_spec;
    fi_camp_shape_grid.capability = *capability;
    fi_camp_shape_grid.axis_count = fi_camp_shape_grid_axis_count;
    fi_camp_shape_grid.total = total;
    for (index = 0u; index < fi_camp_shape_grid_axis_count; ++index)
        fi_camp_shape_grid.axes[index] = fi_camp_shape_grid_axes[index];
    maximum_points = fi_camp_base.point_count;
    maximum_anchors = fi_camp_shape_spec.anchor_count;
    for (index = 0u; index < total; ++index)
    {
        uint32_t anchor;

        fi_camp_shape_grid_watchdog(NULL);
        if (fi_shape_sweep_get(&fi_camp_shape_grid, index, &fi_camp_shape_grid_candidate) !=
                FI_SHAPE_SWEEP_OK ||
            fi_shape_campaign_matches_spec(&fi_camp_shape_grid_candidate.spec, capability,
                                           &fi_camp_shape_grid_candidate.plan) != FI_OK ||
            fi_shape_campaign_candidate_check(
                &fi_camp_us_validation, &fi_camp_shape_grid_candidate.plan, capability,
                fi_camp_shape_grid_candidate.spec.max_lateness_us * FI_US_SCHEDULE_QUANTUM_NS,
                fi_camp_shape_compare, (void *)shape_duty, &compares) != FI_OK)
            return 0;
        for (anchor = 0u; anchor < fi_camp_shape_grid_candidate.spec.anchor_count; ++anchor)
        {
            if ((fi_camp_shape_grid_anchor_mask & (1u << anchor)) == 0u)
                return 0;
        }
        if (fi_camp_shape_grid_candidate.plan.point_count > maximum_points)
            maximum_points = fi_camp_shape_grid_candidate.plan.point_count;
        if (fi_camp_shape_grid_candidate.spec.anchor_count > maximum_anchors)
            maximum_anchors = fi_camp_shape_grid_candidate.spec.anchor_count;
        fi_camp_shape_grid_spec_hashes[index] =
            fi_camp_shape_grid_spec_hash(&fi_camp_shape_grid_candidate.spec);
    }
    minimum_records =
        fi_camp_shape_grid_axis_count > 2u ? FI_CONFIG_EXTENDED_RECORDS : FI_CONFIG_RECORDS;
    minimum_records += maximum_points - 1u + 4u + maximum_anchors + 1u;
    budget.capacity = FI_RAM_LOG_SLOTS;
    budget.used = 0u;
    budget.config_records = exact_records > minimum_records ? exact_records : minimum_records;
    if (fi_shape_sweep_init_progress(&fi_camp_shape_grid, &fi_camp_shape_spec, capability,
                                     fi_camp_shape_grid_axes, fi_camp_shape_grid_axis_count,
                                     &budget, fi_camp_shape_grid_watchdog,
                                     NULL) != FI_SHAPE_SWEEP_OK)
        return 0;
    fi_camp_shape_grid_committed_anchor_mask = fi_camp_shape_grid_anchor_mask;
    fi_camp_shape_grid_config_records = exact_records;
    return 1;
}
#endif

static int fi_camp_start_allowed(int unwired);

static int fi_camp_commit(int ram_only)
{
    struct fi_capability capability;
    struct fi_campaign_io io;
    struct fi_plan candidate;
#if defined(BOARD_A_FI_SHAPE_DEV)
    struct fi_shape_campaign_compares shape_compares;
    struct fi_shape_duty_context shape_duty;
    struct fi_campaign_plan_provider shape_provider;
    enum fi_campaign_error shape_admission;
#endif
    uint32_t index;
    uint32_t vdda = adc_vdda_last();
    uint32_t flash_free = fi_store_free_slots(&fi_flash_store);
    uint32_t config_records =
        fi_camp_base.point_count >= 1u && fi_camp_base.point_count <= FI_MAX_POINTS
            ? (fi_camp_axis_count > 2u ? FI_CONFIG_EXTENDED_RECORDS : FI_CONFIG_RECORDS) +
                  fi_camp_base.point_count - 1u
            : 0u;

    if (config_records != 0u && fi_camp_base.trigger == FI_TRIGGER_RULE)
        config_records += fi_camp_rule_config_records();
    else if (config_records != 0u && fi_camp_trigger_enabled)
        config_records++;
    if (fi_camp_pwm_pattern.count > FI_PWM_SEQUENCE_MAX_STEPS)
        return 0;
    if (config_records != 0u && fi_camp_base.trigger == FI_TRIGGER_PATTERN)
        config_records += fi_camp_pwm_pattern.count + fi_camp_period_step_count();
    if (config_records != 0u && fi_camp_response_enabled)
        config_records += fi_camp_response_config_records();
#if defined(BOARD_A_FI_US_DEV)
    if (config_records != 0u && fi_camp_us_mode)
        config_records++;
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (config_records != 0u && fi_camp_shape_mode)
        config_records += 4u + fi_camp_shape_spec.anchor_count;
    if (fi_camp_shape_mode && fi_camp_shape_grid_axis_count != 0u)
        config_records = fi_camp_shape_grid_record_count();
#endif

    fi_camp_ready = 0;
    if (!fi_camp_base_set || !fi_camp_predicate_set || fi_camp_running() || vdda < 1800u ||
        vdda > 3600u || fi_flash_status != (uint32_t)FI_STORE_OK || config_records == 0u ||
        (!ram_only && fi_ram_log_volatile) ||
        (!ram_only && (flash_free <= config_records ||
                       fi_flash_store.next_sequence > UINT32_MAX - config_records)) ||
        (ram_only && (!fi_camp_start_allowed(1) || clone_train.active || clone_train_log_open ||
                      clone_train_log_pending || clone_sweep.active)))
        return 0;
#if defined(BOARD_A_FI_SHAPE_DEV)
    fi_camp_shape_grid_mode = 0;
#endif
#if defined(BOARD_A_FI_US_DEV)
    if (fi_camp_us_mode &&
        (!ram_only ||
         !fi_us_campaign_response_allowed(fi_camp_response_enabled, &fi_camp_predicate,
                                          &fi_camp_response_state.spec) ||
         !fi_camp_response_complete() || fi_camp_base.trigger != FI_TRIGGER_RULE ||
         fi_camp_base.mode != FI_MODE_PWM_DUTY ||
         (fi_camp_base.point_count != 1u
#if defined(BOARD_A_FI_SHAPE_DEV)
          && !fi_camp_shape_mode
#endif
          ) ||
         fi_us_started || (TIM3->CR1 & TIM_CR1_CEN) != 0u ||
         (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) != 0u ||
         (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u || !pin_read(GPIOA, 9)))
        return 0;
#endif
    if ((fi_camp_trigger_enabled &&
         (fi_camp_trigger_timeout_ms == 0u || fi_camp_trigger_timeout_ms > 5000u ||
          (fi_camp_base.trigger == FI_TRIGGER_SENSE_THRESHOLD
               ? fi_camp_trigger_min_mv > fi_camp_trigger_max_mv || fi_camp_trigger_max_mv > 7200u
           : fi_camp_base.trigger == FI_TRIGGER_PWM_EDGE
               ? fi_camp_trigger_min_hi == 0u || fi_camp_trigger_min_hi > fi_camp_trigger_max_hi ||
                     fi_camp_trigger_max_hi > 2046u
           : fi_camp_base.trigger == FI_TRIGGER_PATTERN
               ? fi_pwm_sequence_valid(&fi_camp_pwm_pattern) == 0 ||
                     fi_camp_pwm_pattern_steps != ((1u << fi_camp_pwm_pattern.count) - 1u)
           : fi_camp_base.trigger == FI_TRIGGER_RULE ? !fi_camp_rule_complete()
                                                     : 1))) ||
        (!fi_camp_trigger_enabled && fi_camp_base.trigger != FI_TRIGGER_TIMER))
        return 0;
    if (fi_camp_response_enabled && !fi_camp_response_complete())
        return 0;
    if (fi_camp_base.mode == FI_MODE_PWM_DUTY)
    {
        if (pwm.mod != SH_NONE || pwm.slew != 0u || pwm.level != -1 || pwm.out || armed ||
            program_owns_output || fi_dac_on || flt || !dll_ok)
            return 0;
#if defined(BOARD_A_FI_US_DEV)
        if (fi_camp_us_mode)
            fi_us_capability(&capability);
        else
#endif
            fi_pwm_pulse_capability(&capability);
    }
    else if (fi_camp_base.mode == FI_MODE_DAC_CONTROL)
        fi_dac_pulse_capability(&capability, vdda);
    else
        return 0;
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_mode)
    {
        if (!fi_camp_shape_staged || fi_camp_shape_spec.trigger != (uint32_t)FI_TRIGGER_RULE)
            return 0;
        for (index = 0u; index < fi_camp_axis_count; ++index)
        {
            if (!fi_shape_campaign_axis_supported(&fi_camp_shape_spec, &fi_camp_axes[index]))
                return 0;
        }
        shape_duty.period = pwm.per;
        shape_duty.low = pwm.lim_lo;
        shape_duty.high = pwm.lim_hi;
    }
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_mode && fi_camp_shape_grid_axis_count != 0u)
    {
        if (!ram_only || !fi_camp_shape_grid_prepare(&capability, &shape_duty, config_records))
            return 0;
        fi_camp_shape_grid_mode = 1;
    }
    else
#endif
    {
        if (fi_sweep_init(&fi_camp_sweep, &fi_camp_base, &capability, fi_camp_axes,
                          fi_camp_axis_count) != FI_SWEEP_OK)
            return 0;
        if (ram_only &&
            !fi_ram_record_store_admit(&fi_ram_storage, config_records, fi_camp_sweep.total))
            return 0;
#if defined(BOARD_A_FI_SHAPE_DEV)
        if (fi_camp_shape_mode &&
            !fi_shape_campaign_ram_admit(FI_RAM_LOG_SLOTS, fi_ram_storage.used, config_records,
                                         fi_camp_sweep.total))
            return 0;
#endif
        for (index = 0u; index < fi_camp_sweep.total; ++index)
        {
            uint32_t start_ns;
            uint32_t end_ns;

            if (fi_sweep_get(&fi_camp_sweep, index, &candidate) != FI_SWEEP_OK ||
                fi_plan_validate(&candidate, &capability, &start_ns, &end_ns) != FI_OK ||
                (candidate.trigger != FI_TRIGGER_TIMER &&
                 candidate.trigger != FI_TRIGGER_SENSE_THRESHOLD &&
                 candidate.trigger != FI_TRIGGER_PWM_EDGE &&
                 candidate.trigger != FI_TRIGGER_PATTERN && candidate.trigger != FI_TRIGGER_RULE) ||
                candidate.point_count == 0u || candidate.point_count > FI_MAX_POINTS ||
                candidate.points[0].at_ns != 0u ||
                (candidate.offset_ns < 0
#if defined(BOARD_A_FI_US_DEV)
                 && !fi_camp_us_mode
#endif
                 ) ||
                candidate.lease_ns % 1000000u != 0u || end_ns + 1000000u > candidate.lease_ns)
                return 0;
#if defined(BOARD_A_FI_US_DEV)
#if defined(BOARD_A_FI_SHAPE_DEV)
            if (fi_camp_shape_mode)
            {
                if (fi_shape_campaign_matches_spec(&fi_camp_shape_spec, &capability, &candidate) !=
                        FI_OK ||
                    fi_shape_campaign_candidate_check(
                        &fi_camp_us_validation, &candidate, &capability,
                        fi_camp_shape_spec.max_lateness_us * FI_US_SCHEDULE_QUANTUM_NS,
                        fi_camp_shape_compare, &shape_duty, &shape_compares) != FI_OK)
                    return 0;
            }
            else
#endif
                if (fi_camp_us_mode &&
                    fi_us_campaign_candidate_check(&fi_camp_us_validation, &candidate,
                                                   &capability) != FI_OK)
                return 0;
#endif
            if (candidate.mode == FI_MODE_PWM_DUTY)
            {
                uint32_t compare;
                uint32_t point;

                if (!connected_duty_compare((uint32_t)candidate.baseline, pwm.per, pwm.lim_lo,
                                            pwm.lim_hi, &compare))
                    return 0;
                for (point = 0u; point < candidate.point_count; ++point)
                {
                    if (!connected_duty_compare(
                            (uint32_t)(candidate.baseline + candidate.points[point].delta), pwm.per,
                            pwm.lim_lo, pwm.lim_hi, &compare))
                        return 0;
                }
            }
        }
    }
    memset(&io, 0, sizeof io);
    io.safe = fi_camp_safe;
    io.safe_confirm = fi_camp_safe_confirm;
    io.append = fi_camp_append;
    io.start = fi_camp_start;
    io.poll = fi_camp_observe;
    if (ram_only)
    {
        fi_camp_options.journal_free_slots = FI_RAM_LOG_SLOTS - config_records;
        fi_camp_options.initial_sequence = config_records;
    }
    else
    {
        fi_camp_options.journal_free_slots = flash_free - config_records;
        if (fi_camp_options.journal_free_slots > FI_RAM_LOG_SLOTS - fi_ram_storage.used)
            fi_camp_options.journal_free_slots = FI_RAM_LOG_SLOTS - fi_ram_storage.used;
        fi_camp_options.initial_sequence = fi_flash_store.next_sequence + config_records;
    }
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_grid_mode)
    {
        memset(&shape_provider, 0, sizeof shape_provider);
        shape_provider.source_context = &fi_camp_shape_grid;
        shape_provider.get = fi_camp_shape_grid_get;
        shape_provider.capability = capability;
        shape_provider.total = fi_camp_shape_grid.total;
        shape_provider.fingerprints = fi_camp_shape_grid_plan_hashes;
        shape_provider.fingerprint_capacity = FI_CAMP_SHAPE_GRID_FINGERPRINTS;
        fi_camp_shape_grid_admitting = 1;
        shape_admission = fi_campaign_init_provider(&fi_camp, &shape_provider, &fi_camp_predicate,
                                                    &fi_camp_options, &io, NULL);
        fi_camp_shape_grid_admitting = 0;
        if (shape_admission != FI_CAMPAIGN_OK)
            return 0;
    }
    else
#endif
        if (fi_campaign_init(&fi_camp, &fi_camp_sweep, &fi_camp_predicate, &fi_camp_options, &io,
                             NULL) != FI_CAMPAIGN_OK)
        return 0;
    if (fi_camp_base.mode == FI_MODE_PWM_DUTY)
    {
        fi_camp_pwm_per = pwm.per;
        fi_camp_pwm_low = pwm.lim_lo;
        fi_camp_pwm_high = pwm.lim_hi;
    }
    fi_camp_rule_needs_pwm = 0;
    fi_camp_rule_needs_sense = 0;
    fi_camp_rule_needs_events = 0;
    fi_camp_rule_event_needs_comp = 0;
    fi_camp_rule_event_needs_tim4 = 0;
    if (fi_camp_base.trigger == FI_TRIGGER_RULE)
    {
        for (index = 0u; index < fi_camp_rule_state.spec.node_count; ++index)
        {
            if (fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_RANGE ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_DUTY_RANGE ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_DUTY_RUN ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_HIGH_RUN ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_HIGH_RISE ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_HIGH_FALL ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_PERIOD_RISE ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_PWM_PERIOD_FALL)
                fi_camp_rule_needs_pwm = 1;
            if (fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_SENSE_RANGE ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_SENSE_RISE ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_SENSE_FALL ||
                fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_SENSE_RUN)
                fi_camp_rule_needs_sense = 1;
            if (fi_camp_rule_state.spec.nodes[index].kind == FI_TRIGGER_RULE_EVENT_MASK)
            {
                fi_camp_rule_needs_events = 1;
                if ((fi_camp_rule_state.spec.nodes[index].lower &
                     (FI_CAMP_RULE_EVENT_COMP2_HIGH | FI_CAMP_RULE_EVENT_TIM4_CHANGED)) != 0u)
                    fi_camp_rule_event_needs_comp = 1;
                if ((fi_camp_rule_state.spec.nodes[index].lower &
                     FI_CAMP_RULE_EVENT_TIM4_CHANGED) != 0u)
                    fi_camp_rule_event_needs_tim4 = 1;
            }
        }
    }
    fi_camp_ram_only = ram_only;
    fi_camp_ready = 1;
    return 1;
}

static uint32_t fi_camp_next_record_sequence(void)
{
    return fi_camp_ram_only ? fi_ram_storage.next_sequence : fi_flash_store.next_sequence;
}

static int fi_camp_config_append_record(const struct fi_log_record *record)
{
    enum fi_store_status status;

    if (fi_camp_ram_only)
        return fi_camp_safe_confirm(NULL) && record->sequence == fi_ram_storage.next_sequence &&
               fi_ram_record_store_append(&fi_ram_storage, record);
    status = fi_store_append(&fi_flash_store, record);
    if (status != FI_STORE_OK)
        fi_flash_status = (uint32_t)status;
    return status == FI_STORE_OK;
}

static int fi_camp_rule_log_record(uint32_t flags, uint32_t data0, uint32_t data1)
{
    struct fi_log_record record;

    memset(&record, 0, sizeof record);
    record.event = FI_LOG_CONFIG;
    record.flags = flags;
    record.sequence = fi_camp_next_record_sequence();
    record.uptime_ms = now_ms;
    record.data0 = data0;
    record.data1 = data1;
    return fi_camp_config_append_record(&record);
}

#if defined(BOARD_A_FI_SHAPE_DEV)
static int fi_camp_shape_grid_log(int unwired)
{
    const struct fi_shape_spec *spec = &fi_camp_shape_grid.base;
    const struct fi_shape_sweep_axis *axis;
    uint32_t index;

    if (!fi_camp_shape_grid_mode || fi_camp_shape_grid.total == 0u ||
        fi_camp_shape_grid.axis_count == 0u ||
        fi_camp_shape_grid.axis_count > FI_SHAPE_SWEEP_MAX_AXES ||
        fi_camp_shape_grid_config_records != fi_camp_shape_grid_record_count() ||
        fi_camp_shape_grid_committed_anchor_mask != fi_camp_shape_grid_anchor_mask)
        return 0;
    if (!fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE, 0x53475244u,
                                 fi_camp_shape_grid.total |
                                     (fi_camp_shape_grid.axis_count << 16u)) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 1u, 20261212u,
                                 adc_vdda_last()) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 2u, (uint32_t)unwired,
                                 fi_camp_options.cooldown_ms) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 3u, fi_camp_trigger_timeout_ms,
                                 fi_camp_pwm_per) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 4u, fi_camp_pwm_low,
                                 fi_camp_pwm_high) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 5u,
                                 spec->kind | (spec->steps << 16u),
                                 spec->pulse_count | (spec->burst_count << 16u)) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 6u,
                                 spec->width_us | (spec->gap_us << 16u),
                                 spec->interval_us | (spec->lease_ms << 16u)) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 7u, spec->delay_us,
                                 (uint32_t)spec->offset_us) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 8u, (uint32_t)spec->delta_code,
                                 spec->anchor_count | (spec->max_lateness_us << 16u)) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 9u,
                                 (uint32_t)spec->baseline_code,
                                 fi_camp_shape_grid_committed_anchor_mask) ||
        !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_META_FLAG_BASE + 10u,
                                 fi_camp_options.trigger_timeout_ms, 0u))
        return 0;
    for (index = 0u; index < FI_SHAPE_MAX_ANCHORS; ++index)
    {
        if ((fi_camp_shape_grid_committed_anchor_mask & (1u << index)) != 0u &&
            !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_ANCHOR_FLAG_BASE + index,
                                     spec->anchors[index].at_us,
                                     (uint32_t)spec->anchors[index].delta_code))
            return 0;
    }
    for (index = 0u; index < fi_camp_shape_grid.axis_count; ++index)
    {
        axis = &fi_camp_shape_grid.axes[index];
        if (axis->first < INT32_MIN || axis->first > INT32_MAX || axis->step < INT32_MIN ||
            axis->step > INT32_MAX ||
            !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_AXIS_FLAG_BASE + 2u * index,
                                     axis->field | (axis->anchor_index << 16u) |
                                         (axis->choices << 24u),
                                     (uint32_t)(int32_t)axis->first) ||
            !fi_camp_rule_log_record(FI_CAMP_SHAPE_GRID_AXIS_FLAG_BASE + 2u * index + 1u,
                                     (uint32_t)(int32_t)axis->step, index))
            return 0;
    }
    return 1;
}
#endif

static int fi_camp_log_config(int unwired)
{
    struct fi_config_meta meta;
    struct fi_log_record record;
    uint32_t index;
    uint32_t config_records;

#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_grid_mode)
    {
        if (!fi_camp_shape_grid_log(unwired))
            return 0;
        config_records = 0u;
    }
    else
#endif
        config_records = fi_config_record_count(&fi_camp_sweep);

    meta.vdda_mv = adc_vdda_last();
    meta.unwired = (uint32_t)unwired;
    meta.firmware_id = 20261212u;
    meta.uptime_ms = now_ms;
    for (index = 0u; index < config_records; ++index)
    {
        meta.index = index;
        meta.sequence = fi_camp_next_record_sequence();
        if (!fi_config_record(&fi_camp_sweep, &fi_camp_predicate, &fi_camp_options, &meta, &record))
            return 0;
        if (!fi_camp_config_append_record(&record))
            return 0;
    }
#if defined(BOARD_A_FI_US_DEV)
    if (fi_camp_us_mode &&
        !fi_camp_rule_log_record(FI_CAMP_US_CONFIG_FLAG, FI_US_SCHEDULE_QUANTUM_NS,
#if defined(BOARD_A_FI_SHAPE_DEV)
                                 fi_camp_shape_mode ? 2u :
#endif
                                                    1u))
        return 0;
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_mode && !fi_camp_shape_grid_mode)
    {
        if (!fi_camp_rule_log_record(FI_CAMP_SHAPE_CONFIG_FLAG,
                                     fi_camp_shape_spec.kind | (fi_camp_shape_spec.steps << 16u),
                                     fi_camp_shape_spec.pulse_count |
                                         (fi_camp_shape_spec.burst_count << 16u)) ||
            !fi_camp_rule_log_record(
                FI_CAMP_SHAPE_CONFIG_FLAG + 1u,
                fi_camp_shape_spec.width_us | (fi_camp_shape_spec.gap_us << 16u),
                fi_camp_shape_spec.interval_us | (fi_camp_shape_spec.lease_ms << 16u)) ||
            !fi_camp_rule_log_record(FI_CAMP_SHAPE_CONFIG_FLAG + 2u, fi_camp_shape_spec.delay_us,
                                     (uint32_t)fi_camp_shape_spec.offset_us) ||
            !fi_camp_rule_log_record(
                FI_CAMP_SHAPE_CONFIG_FLAG + 3u, (uint32_t)fi_camp_shape_spec.delta_code,
                fi_camp_shape_spec.anchor_count | (fi_camp_shape_spec.max_lateness_us << 16u)))
            return 0;
        for (index = 0u; index < fi_camp_shape_spec.anchor_count; ++index)
        {
            if (!fi_camp_rule_log_record(FI_CAMP_SHAPE_ANCHOR_FLAG_BASE + index,
                                         fi_camp_shape_spec.anchors[index].at_us,
                                         (uint32_t)fi_camp_shape_spec.anchors[index].delta_code))
                return 0;
        }
    }
#endif
    if (fi_camp_response_enabled)
    {
        const struct fi_response_node *node;

        if (!fi_camp_response_complete() ||
            !fi_camp_rule_log_record(FI_CAMP_RESPONSE_CONFIG_FLAG,
                                     fi_camp_response_state.spec.node_count |
                                         (fi_camp_response_state.spec.window_start_ms << 16u),
                                     fi_camp_response_state.spec.window_end_ms |
                                         (fi_camp_response_state.spec.timeout_ms << 16u)) ||
            !fi_camp_rule_log_record(FI_CAMP_RESPONSE_HASH_FLAG, fi_camp_response_hash(), 1u))
            return 0;
        for (index = 0u; index < fi_camp_response_state.spec.node_count; ++index)
        {
            node = &fi_camp_response_state.spec.nodes[index];
            if (!fi_camp_rule_log_record(FI_CAMP_RESPONSE_NODE_FLAG_BASE + 3u * index, node->kind,
                                         (uint32_t)node->lower) ||
                !fi_camp_rule_log_record(FI_CAMP_RESPONSE_NODE_FLAG_BASE + 3u * index + 1u,
                                         (uint32_t)node->upper, node->run_length) ||
                !fi_camp_rule_log_record(FI_CAMP_RESPONSE_NODE_FLAG_BASE + 3u * index + 2u,
                                         node->maximum_gap_ms, index))
                return 0;
        }
    }
    if (fi_camp_base.trigger == FI_TRIGGER_RULE)
    {
        const struct fi_trigger_rule_node *node;
        const struct fi_trigger_rule_stage *stage;

        if (!fi_camp_rule_complete() ||
            !fi_camp_rule_log_record(FI_CAMP_RULE_CONFIG_FLAG,
                                     fi_camp_rule_state.spec.node_count |
                                         (fi_camp_rule_state.spec.stage_count << 16u),
                                     fi_camp_trigger_timeout_ms) ||
            !fi_camp_rule_log_record(FI_CAMP_RULE_HASH_FLAG, fi_camp_rule_hash(), 1u))
            return 0;
        for (index = 0u; index < fi_camp_rule_state.spec.node_count; ++index)
        {
            node = &fi_camp_rule_state.spec.nodes[index];
            if (!fi_camp_rule_log_record(FI_CAMP_RULE_NODE_FLAG_BASE + 3u * index, node->kind,
                                         node->lower) ||
                !fi_camp_rule_log_record(FI_CAMP_RULE_NODE_FLAG_BASE + 3u * index + 1u, node->upper,
                                         node->auxiliary_lower) ||
                !fi_camp_rule_log_record(FI_CAMP_RULE_NODE_FLAG_BASE + 3u * index + 2u,
                                         node->auxiliary_upper, node->max_age_ticks))
                return 0;
        }
        for (index = 0u; index < fi_camp_rule_state.spec.stage_count; ++index)
        {
            stage = &fi_camp_rule_state.spec.stages[index];
            if (!fi_camp_rule_log_record(FI_CAMP_RULE_STAGE_FLAG_BASE + 2u * index,
                                         stage->first_node, stage->node_count) ||
                !fi_camp_rule_log_record(FI_CAMP_RULE_STAGE_FLAG_BASE + 2u * index + 1u,
                                         stage->minimum_delay_ticks, stage->maximum_delay_ticks))
                return 0;
        }
        return 1;
    }
    if (fi_camp_trigger_enabled)
    {
        record.event = FI_LOG_CONFIG;
        record.flags = fi_camp_base.trigger == FI_TRIGGER_PATTERN ? FI_CAMP_PWM_PATTERN_CONFIG_FLAG
                       : fi_camp_base.trigger == FI_TRIGGER_PWM_EDGE
                           ? FI_CAMP_PWM_TRIGGER_CONFIG_FLAG
                           : FI_CAMP_TRIGGER_CONFIG_FLAG;
        record.sequence = fi_camp_next_record_sequence();
        record.attempt = 0u;
        record.uptime_ms = now_ms;
        record.data0 = fi_camp_base.trigger == FI_TRIGGER_PATTERN ? fi_camp_pwm_pattern.count
                       : fi_camp_base.trigger == FI_TRIGGER_PWM_EDGE
                           ? fi_camp_trigger_min_hi | (fi_camp_trigger_max_hi << 16u)
                           : fi_camp_trigger_min_mv | (fi_camp_trigger_max_mv << 16u);
        record.data1 = fi_camp_trigger_timeout_ms;
        if (!fi_camp_config_append_record(&record))
            return 0;
        if (fi_camp_base.trigger == FI_TRIGGER_PATTERN)
        {
            for (index = 0u; index < fi_camp_pwm_pattern.count; ++index)
            {
                record.flags = FI_CAMP_PWM_PATTERN_STEP_FLAG_BASE + index;
                record.sequence = fi_camp_next_record_sequence();
                record.data0 = fi_camp_pwm_pattern.steps[index].minimum_ticks |
                               (fi_camp_pwm_pattern.steps[index].maximum_ticks << 16u);
                record.data1 = index;
                if (!fi_camp_config_append_record(&record))
                    return 0;
            }
            for (index = 0u; index < fi_camp_pwm_pattern.count; ++index)
            {
                if (fi_camp_pwm_pattern.steps[index].minimum_period_ticks != 0u)
                {
                    record.flags = FI_CAMP_PWM_PATTERN_PERIOD_STEP_FLAG_BASE + index;
                    record.sequence = fi_camp_next_record_sequence();
                    record.data0 = fi_camp_pwm_pattern.steps[index].minimum_period_ticks |
                                   (fi_camp_pwm_pattern.steps[index].maximum_period_ticks << 16u);
                    record.data1 = index;
                    if (!fi_camp_config_append_record(&record))
                        return 0;
                }
            }
        }
    }
    return 1;
}

static void fi_camp_report(void)
{
    ok();
    kvu("state", fi_camp.state);
    kvu("error", fi_camp.error);
    kv("ready", fi_camp_ready);
    kvu("attempt", fi_camp.attempt);
    kvu("total",
#if defined(BOARD_A_FI_SHAPE_DEV)
        fi_camp_shape_grid_mode ? fi_camp_shape_grid.total :
#endif
                                fi_camp_sweep.total);
    kvu("log_used", fi_ram_storage.used);
    kvu("log_free", FI_RAM_LOG_SLOTS - fi_ram_storage.used);
    kvu("flash_status", fi_flash_status);
    kvu("flash_used", fi_flash_store.next_slot);
    kvu("flash_free", fi_store_free_slots(&fi_flash_store));
    kv("dac_on", fi_dac_on);
    kvu("mode", fi_camp_base_set ? fi_camp_base.mode : 0u);
    kvu("offset_ms", fi_camp_base_set
#if defined(BOARD_A_FI_US_DEV)
                             && !fi_camp_us_mode
#endif
                         ? (uint32_t)fi_camp_base.offset_ns / 1000000u
                         : 0u);
#if defined(BOARD_A_FI_US_DEV)
    if (fi_camp_us_mode)
    {
        kv("us_mode", 1);
        kv("offset_us", fi_camp_base.offset_ns / 1000);
        kvu("us_terminal", fi_us_dev.terminal);
        kvu("us_fault", fi_us_dev.fault_reason);
        kvu("us_detail", fi_camp.backend_detail);
    }
#endif
    kvu("points", fi_camp_base_set ? fi_camp_base.point_count : 0u);
    kvu("axes",
#if defined(BOARD_A_FI_SHAPE_DEV)
        fi_camp_shape_grid_mode ? fi_camp_shape_grid_axis_count :
#endif
                                fi_camp_axis_count);
    kvu("trig", fi_camp_base_set ? fi_camp_base.trigger : 0u);
    kv("trig_wait", fi_camp_trigger_wait);
    kvu("trig_attempt", fi_camp_trigger_armed_attempt);
    kv("trig_cooldown", fi_camp_trigger_cooldown);
    kvu("trig_mv", fi_camp_trigger_last_mv);
    kvu("trig_hi", fi_camp_trigger_last_hi);
    kvu("trig_per", fi_camp_trigger_last_per);
    kvu("trig_n", fi_camp_trigger_pwm_read_n);
    kvu("trig_steps", fi_camp_base.trigger == FI_TRIGGER_PATTERN ? fi_camp_pwm_pattern.count : 0u);
    kvu("rule_nodes",
        fi_camp_base.trigger == FI_TRIGGER_RULE ? fi_camp_rule_state.spec.node_count : 0u);
    kvu("rule_stages",
        fi_camp_base.trigger == FI_TRIGGER_RULE ? fi_camp_rule_state.spec.stage_count : 0u);
    kvu("rule_stage",
        fi_camp_base.trigger == FI_TRIGGER_RULE ? fi_camp_rule_state.stage_index : 0u);
    kvu("rule_samples",
        fi_camp_base.trigger == FI_TRIGGER_RULE ? fi_camp_rule_state.samples_seen : 0u);
    kvu("trig_period_steps",
        fi_camp_base.trigger == FI_TRIGGER_PATTERN ? fi_camp_period_step_count() : 0u);
    kvu("trig_loss", fi_camp_trigger_capture_loss);
    kvu("events", fi_camp.state == FI_CAMPAIGN_IDLE ? 0u
#if defined(BOARD_A_FI_US_DEV)
                  : fi_camp_us_mode ? fi_us_dev.applied
#endif
                  : fi_camp_base.mode == FI_MODE_PWM_DUTY ? fi_pwm_pulse.events
                                                          : fi_dac_pulse_events);
    kvu("pwm_error", fi_camp.state == FI_CAMPAIGN_IDLE ? 0u
#if defined(BOARD_A_FI_US_DEV)
                     : fi_camp_us_mode ? fi_us_dev.fault_reason
#endif
                                       : fi_pwm_pulse.error);
    kvs("storage", fi_camp_ram_only ? "ram" : "flash");
    kv("volatile", fi_camp_ram_only);
    kv("log_volatile", fi_ram_log_volatile);
    done();
}

#if defined(BOARD_A_FI_US_DEV)
#if defined(BOARD_A_FI_SHAPE_DEV)
static void fi_camp_shape_report(void)
{
    ok();
    kvs("unit", "us");
    kv("staged", fi_camp_shape_staged);
    kv("compiled", fi_camp_shape_mode && fi_camp_base_set);
    kvu("kind", fi_camp_shape_spec.kind);
    kvu("steps", fi_camp_shape_spec.steps);
    kv("baseline_code", fi_camp_shape_spec.baseline_code);
    kv("delta_code", fi_camp_shape_spec.delta_code);
    kvu("delay_us", fi_camp_shape_spec.delay_us);
    kv("offset_us", fi_camp_shape_spec.offset_us);
    kvu("width_us", fi_camp_shape_spec.width_us);
    kvu("gap_us", fi_camp_shape_spec.gap_us);
    kvu("pulse_count", fi_camp_shape_spec.pulse_count);
    kvu("interval_us", fi_camp_shape_spec.interval_us);
    kvu("burst_count", fi_camp_shape_spec.burst_count);
    kvu("lease_ms", fi_camp_shape_spec.lease_ms);
    kvu("max_lateness_us", fi_camp_shape_spec.max_lateness_us);
    kvu("anchor_count", fi_camp_shape_spec.anchor_count);
    kvu("events", fi_camp_shape_event_count);
    done();
}

static int fi_camp_shape_anchor_report(uint32_t index)
{
    if (!fi_camp_shape_staged || index >= fi_camp_shape_spec.anchor_count)
        return 0;
    ok();
    kvu("index", index);
    kvu("at_us", fi_camp_shape_spec.anchors[index].at_us);
    kv("delta_code", fi_camp_shape_spec.anchors[index].delta_code);
    done();
    return 1;
}

static int fi_camp_shape_dormant_anchor_report(uint32_t index)
{
    if (!fi_camp_shape_staged || index >= FI_SHAPE_MAX_ANCHORS ||
        index < fi_camp_shape_spec.anchor_count ||
        (fi_camp_shape_grid_anchor_mask & (1u << index)) == 0u)
        return 0;
    ok();
    kvu("index", index);
    kvu("at_us", fi_camp_shape_spec.anchors[index].at_us);
    kv("delta_code", fi_camp_shape_spec.anchors[index].delta_code);
    done();
    return 1;
}

static int fi_camp_shape_grid_axis_report(uint32_t index)
{
    const struct fi_shape_sweep_axis *axis;

    if (index >= fi_camp_shape_grid_axis_count)
        return 0;
    axis = &fi_camp_shape_grid_axes[index];
    ok();
    kvu("index", index);
    kvu("field", axis->field);
    kvu("anchor_index", axis->anchor_index);
    kv("first", (int32_t)axis->first);
    kv("step", (int32_t)axis->step);
    kvu("choices", axis->choices);
    done();
    return 1;
}

static void fi_camp_shape_grid_report(void)
{
    ok();
    kvu("axes", fi_camp_shape_grid_axis_count);
    kvu("total", fi_camp_ready && fi_camp_shape_grid_mode ? fi_camp_shape_grid.total : 0u);
    kv("ready", fi_camp_ready && fi_camp_shape_grid_mode);
    kvu("anchor_mask", fi_camp_shape_grid_anchor_mask);
    done();
}

static void fi_camp_shape_invalidate(void)
{
    fi_camp_shape_event_count = 0u;
    fi_camp_shape_mode = 0;
    fi_camp_us_mode = 0;
    fi_camp_us_match_valid = 0;
    fi_camp_base_set = 0;
    fi_camp_predicate_set = 0;
    fi_camp_axis_count = 0u;
    fi_camp_shape_grid_axis_count = 0u;
    fi_camp_shape_grid_mode = 0;
    fi_camp_shape_grid_active_valid = 0;
    fi_camp_shape_grid_config_records = 0u;
    fi_camp_ready = 0;
    fi_camp_response_reset();
}
#endif
static void fi_camp_us_plan_report(void)
{
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_mode)
    {
        fi_camp_shape_report();
        return;
    }
#endif
    ok();
    kvs("unit", "us");
    kv("baseline_code", fi_camp_base.baseline);
    kv("delta_code", fi_camp_base.points[0].delta);
    kvu("delay_us", fi_camp_base.delay_ns / 1000u);
    kv("offset_us", fi_camp_base.offset_ns / 1000);
    kvu("width_us", fi_camp_base.period_ns / 1000u);
    kvu("gap_us", fi_camp_base.interval_ns / 1000u);
    kvu("count", fi_camp_base.count);
    kvu("lease_ms", fi_camp_base.lease_ns / 1000000u);
    kvu("points", fi_camp_base.point_count);
    kvu("trig", fi_camp_base.trigger);
    done();
}

static int fi_camp_us_axis_report(uint32_t index)
{
    const struct fi_sweep_axis *axis;
    const char *field;
    int64_t scale = 1;
    int64_t first;
    int64_t step;

    if (!fi_camp_us_mode || index >= fi_camp_axis_count)
        return 0;
    axis = &fi_camp_axes[index];
    if (axis->field == FI_SWEEP_BASELINE)
        field = "baseline_code";
    else if (axis->field == FI_SWEEP_POINT_DELTA && axis->point_index == 0u)
        field = "delta_code";
    else if (axis->field == FI_SWEEP_DELAY_NS)
    {
        field = "delay_us";
        scale = 1000;
    }
    else if (axis->field == FI_SWEEP_OFFSET_NS)
    {
        field = "offset_us";
        scale = 1000;
    }
    else if (axis->field == FI_SWEEP_PERIOD_NS)
    {
        field = "width_us";
        scale = 1000;
    }
    else if (axis->field == FI_SWEEP_INTERVAL_NS)
    {
#if defined(BOARD_A_FI_SHAPE_DEV)
        field = fi_camp_shape_mode ? "burst_interval_us" : "gap_us";
#else
        field = "gap_us";
#endif
        scale = 1000;
    }
    else if (axis->field == FI_SWEEP_COUNT)
#if defined(BOARD_A_FI_SHAPE_DEV)
        field = fi_camp_shape_mode ? "burst_count" : "count";
#else
        field = "count";
#endif
    else if (axis->field == FI_SWEEP_LEASE_NS)
    {
        field = "lease_ms";
        scale = 1000000;
    }
    else
        return 0;
    if (axis->first % scale != 0 || axis->step % scale != 0)
        return 0;
    first = axis->first / scale;
    step = axis->step / scale;
    if (first < INT32_MIN || first > INT32_MAX || step < INT32_MIN || step > INT32_MAX)
        return 0;
    ok();
    kvu("index", index);
    kvs("field", field);
    kv("first", (int32_t)first);
    kv("step", (int32_t)step);
    kvu("choices", axis->choices);
    done();
    return 1;
}
#endif

static void fi_camp_trigger_stop_capture(void)
{
    if (fi_camp_trigger_capture)
    {
        fi_stm32_pwm_high_stop();
        fi_camp_trigger_capture = 0;
    }
}

static int fi_camp_trigger_start_capture(void)
{
    int started;

    if (fi_camp_base.trigger == FI_TRIGGER_PATTERN)
        started = fi_stm32_pwm_high_start_pattern(&fi_camp_pwm_capture, &fi_camp_pwm_pattern);
    else if (fi_camp_base.trigger == FI_TRIGGER_RULE)
        started = fi_stm32_pwm_high_start(&fi_camp_pwm_capture, 1u, 2046u);
    else
        started = fi_stm32_pwm_high_start(&fi_camp_pwm_capture, fi_camp_trigger_min_hi,
                                          fi_camp_trigger_max_hi);
    if (!started)
        return 0;
    fi_camp_trigger_capture = 1;
    fi_camp_trigger_pwm_read_n = 0u;
    return 1;
}

static void fi_camp_trigger_fault(uint32_t error)
{
    struct fi_log_record record;

    fi_camp_trigger_wait = 0;
    fi_camp_trigger_cooldown = 0;
#if defined(BOARD_A_FI_US_DEV)
    fi_camp_us_match_valid = 0;
#endif
    fi_camp_trigger_stop_capture();
    fi_camp_safe(NULL);
    fi_camp.state = FI_CAMPAIGN_FAULT;
    fi_camp.error = error;
    record.event = FI_LOG_TERMINAL;
    record.flags = FI_CAMPAIGN_FAULT;
    record.sequence = fi_camp.sequence;
    record.attempt = fi_camp.attempt;
    record.uptime_ms = now_ms;
    record.data0 = fi_camp.attempt;
    record.data1 = error;
    if (fi_camp_append(NULL, &record))
        fi_camp.sequence++;
    else
        fi_camp.error = FI_CAMPAIGN_LOG_ERROR;
}

static int fi_camp_rule_arm(void)
{
    fi_camp_rule_sample_id = 0u;
    fi_camp_rule_last_processed = 0u;
    fi_camp_rule_event_last_tim4_cnt = TIM4->CNT & 0xffffu;
    return fi_trigger_rules_arm(&fi_camp_rule_state, &fi_camp_rule_state.spec, now_ms);
}

static void fi_camp_trigger_arm(uint32_t attempt)
{
    fi_camp_trigger_armed_attempt = attempt;
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_grid_mode && !fi_camp_shape_grid_prime(attempt))
    {
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_RULE_ERROR);
        return;
    }
#endif
#if defined(BOARD_A_FI_US_DEV)
    fi_camp_us_match_valid = 0;
#endif
    fi_camp_trigger_wait = fi_camp_trigger_enabled;
    fi_camp_trigger_cooldown = attempt != 0u;
    fi_camp_trigger_since_ms = now_ms;
    fi_camp_trigger_sample_ms = now_ms - 1u;
    fi_camp_trigger_outside = 0;
    fi_camp_trigger_inside_count = 0u;
    fi_camp_trigger_last_mv = 0u;
    fi_camp_trigger_last_hi = 0u;
    fi_camp_trigger_last_per = 0u;
    fi_camp_trigger_pwm_read_n = 0u;
    fi_camp_trigger_capture_loss = 0u;
    if (fi_camp_trigger_wait && !fi_camp_trigger_cooldown &&
        fi_camp_base.trigger == FI_TRIGGER_RULE && !fi_camp_rule_arm())
    {
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_RULE_ERROR);
        return;
    }
    if (fi_camp_trigger_wait && !fi_camp_trigger_cooldown &&
        (fi_camp_base.trigger == FI_TRIGGER_PWM_EDGE ||
         fi_camp_base.trigger == FI_TRIGGER_PATTERN ||
         (fi_camp_base.trigger == FI_TRIGGER_RULE && fi_camp_rule_needs_pwm)) &&
        !fi_camp_trigger_start_capture())
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_CAPTURE_ERROR);
}

static void fi_camp_trigger_poll_pwm(void)
{
    enum fi_stm32_pwm_high_status status;

    if (!fi_camp_trigger_capture)
    {
        fi_camp_trigger_capture_loss = 1u;
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_CAPTURE_ERROR);
        return;
    }
    status = fi_stm32_pwm_high_poll(&fi_camp_pwm_capture);
    fi_camp_trigger_last_per = fi_camp_pwm_capture.last_period;
    fi_camp_trigger_last_hi = fi_camp_pwm_capture.last_high;
    fi_camp_trigger_pwm_read_n = fi_camp_pwm_capture.processed;
    fi_camp_trigger_capture_loss = fi_camp_pwm_capture.loss;
    if (status == FI_STM32_PWM_HIGH_LOSS)
    {
        if (fi_camp_trigger_capture_loss == 0u)
            fi_camp_trigger_capture_loss = 1u;
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_CAPTURE_ERROR);
        return;
    }
    if (status == FI_STM32_PWM_HIGH_MATCH)
    {
        fi_camp_trigger_wait = 0;
        fi_camp_trigger_stop_capture();
    }
}

static void fi_camp_trigger_poll_rule(void)
{
    struct fi_trigger_rule_sample sample;
    enum fi_trigger_rule_result result;
    enum fi_stm32_pwm_high_status capture_status;
    uint32_t vdda;
    uint32_t adc_sample;
    uint32_t tim4_count;

    if (fi_camp_rule_needs_pwm)
    {
        if (!fi_camp_trigger_capture)
        {
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_CAPTURE_ERROR);
            return;
        }
        capture_status = fi_stm32_pwm_high_poll(&fi_camp_pwm_capture);
        fi_camp_trigger_last_per = fi_camp_pwm_capture.last_period;
        fi_camp_trigger_last_hi = fi_camp_pwm_capture.last_high;
        fi_camp_trigger_pwm_read_n = fi_camp_pwm_capture.processed;
        fi_camp_trigger_capture_loss = fi_camp_pwm_capture.loss;
        if (capture_status != FI_STM32_PWM_HIGH_WAIT)
        {
            if (fi_camp_trigger_capture_loss == 0u)
                fi_camp_trigger_capture_loss = 1u;
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_CAPTURE_ERROR);
            return;
        }
    }
    if ((uint32_t)(now_ms - fi_camp_trigger_since_ms) >= fi_camp_trigger_timeout_ms)
    {
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_TIMEOUT_ERROR);
        return;
    }
    if (now_ms == fi_camp_trigger_sample_ms)
        return;
    fi_camp_trigger_sample_ms = now_ms;
    memset(&sample, 0, sizeof sample);
    fi_camp_rule_sample_id++;
    sample.sample_id = fi_camp_rule_sample_id;
    sample.now_ticks = now_ms;
    if (fi_camp_rule_needs_pwm && fi_camp_pwm_capture.processed != fi_camp_rule_last_processed)
    {
        sample.valid_mask |= FI_TRIGGER_RULE_PWM_VALID;
        sample.pwm_high_ticks = fi_camp_pwm_capture.last_high;
        sample.pwm_period_ticks = fi_camp_pwm_capture.last_period;
        fi_camp_rule_last_processed = fi_camp_pwm_capture.processed;
    }
    if (fi_camp_rule_needs_sense)
    {
        vdda = adc_vdda_last();
        if (flt || vdda < 1800u || vdda > 3600u)
        {
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_SENSOR_ERROR);
            return;
        }
        if (!adc_conv_checked(ADC3, 5, 3, &adc_sample) ||
            !adc_conv_checked(ADC3, 5, 3, &adc_sample))
        {
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_SENSOR_ERROR);
            return;
        }
        sample.sense_mv = (adc_sample * vdda * 2u + 2047u) / 4095u;
        sample.valid_mask |= FI_TRIGGER_RULE_SENSE_VALID;
        fi_camp_trigger_last_mv = sample.sense_mv;
    }
    if (fi_camp_rule_needs_events)
    {
        if ((fi_camp_rule_event_needs_comp && (COMP2->CSR & COMP_CSR_EN) == 0u) ||
            (fi_camp_rule_event_needs_tim4 && (TIM4->CR1 & TIM_CR1_CEN) == 0u))
        {
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_SENSOR_ERROR);
            return;
        }
        sample.valid_mask |= FI_TRIGGER_RULE_EVENTS_VALID;
        if (pin_read(GPIOA, 10))
            sample.event_bits |= FI_CAMP_RULE_EVENT_PA10_HIGH;
        if (fi_camp_rule_event_needs_comp && comp_out(2))
            sample.event_bits |= FI_CAMP_RULE_EVENT_COMP2_HIGH;
        if (fi_camp_rule_event_needs_tim4)
        {
            tim4_count = TIM4->CNT & 0xffffu;
            if (tim4_count != fi_camp_rule_event_last_tim4_cnt)
                sample.event_bits |= FI_CAMP_RULE_EVENT_TIM4_CHANGED;
            fi_camp_rule_event_last_tim4_cnt = tim4_count;
        }
    }
    result = fi_trigger_rules_feed(&fi_camp_rule_state, &sample);
    if (result == FI_TRIGGER_RULE_MATCH)
    {
#if defined(BOARD_A_FI_US_DEV)
        if (fi_camp_us_mode)
        {
            fi_camp_us_match_sample = sample;
            fi_camp_us_match_attempt = fi_camp.attempt;
            fi_camp_us_match_cycle = DWT->CYCCNT;
            fi_camp_us_match_valid = 1;
        }
#endif
        fi_camp_trigger_wait = 0;
        fi_camp_trigger_stop_capture();
    }
    else if (result == FI_TRIGGER_RULE_EXPIRED)
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_TIMEOUT_ERROR);
    else if (result == FI_TRIGGER_RULE_FAULT)
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_RULE_ERROR);
}

static void fi_camp_trigger_poll(void)
{
    uint32_t sample;
    uint32_t vdda;
    uint32_t source_mv;

    if (!fi_camp_trigger_wait)
        return;
    if (fi_camp.state != FI_CAMPAIGN_WAIT)
    {
        fi_camp_trigger_wait = 0;
        fi_camp_trigger_stop_capture();
        return;
    }
    if (fi_camp_trigger_cooldown)
    {
        if ((uint32_t)(now_ms - fi_camp.wait_since_ms) < fi_camp.options.cooldown_ms)
            return;
        fi_camp_trigger_cooldown = 0;
        fi_camp_trigger_since_ms = now_ms;
        fi_camp_trigger_sample_ms = now_ms - 1u;
        if (fi_camp_base.trigger == FI_TRIGGER_RULE && !fi_camp_rule_arm())
        {
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_RULE_ERROR);
            return;
        }
        if ((fi_camp_base.trigger == FI_TRIGGER_PWM_EDGE ||
             fi_camp_base.trigger == FI_TRIGGER_PATTERN ||
             (fi_camp_base.trigger == FI_TRIGGER_RULE && fi_camp_rule_needs_pwm)) &&
            !fi_camp_trigger_start_capture())
        {
            fi_camp_trigger_capture_loss = 1u;
            fi_camp_trigger_fault(FI_CAMP_TRIGGER_CAPTURE_ERROR);
            return;
        }
    }
    if (fi_camp_base.trigger == FI_TRIGGER_RULE)
    {
        fi_camp_trigger_poll_rule();
        return;
    }
    if ((uint32_t)(now_ms - fi_camp_trigger_since_ms) >= fi_camp_trigger_timeout_ms)
    {
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_TIMEOUT_ERROR);
        return;
    }
    if (fi_camp_base.trigger == FI_TRIGGER_PWM_EDGE || fi_camp_base.trigger == FI_TRIGGER_PATTERN)
    {
        fi_camp_trigger_poll_pwm();
        return;
    }
    if (now_ms == fi_camp_trigger_sample_ms)
        return;
    fi_camp_trigger_sample_ms = now_ms;
    vdda = adc_vdda_last();
    if (flt || vdda < 1800u || vdda > 3600u)
    {
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_SENSOR_ERROR);
        return;
    }
    if (!adc_conv_checked(ADC3, 5, 3, &sample) || !adc_conv_checked(ADC3, 5, 3, &sample))
    {
        fi_camp_trigger_fault(FI_CAMP_TRIGGER_SENSOR_ERROR);
        return;
    }
    source_mv = (sample * vdda * 2u + 2047u) / 4095u;
    fi_camp_trigger_last_mv = source_mv;
    if (source_mv < fi_camp_trigger_min_mv || source_mv > fi_camp_trigger_max_mv)
    {
        fi_camp_trigger_outside = 1;
        fi_camp_trigger_inside_count = 0u;
    }
    else if (fi_camp_trigger_outside)
    {
        if (fi_camp_trigger_inside_count < 2u)
            fi_camp_trigger_inside_count++;
        if (fi_camp_trigger_inside_count == 2u)
            fi_camp_trigger_wait = 0;
    }
}

static int connected_unsupported(const char *name)
{
    return eq(name, "RUN_PWM") || eq(name, "DAC") || eq(name, "PRESET") || eq(name, "LIMITS") ||
           eq(name, "RATE") || eq(name, "ADCREC") || eq(name, "EDGEREC") ||
           eq(name, "CANCEL_ADC") || eq(name, "CANCEL_EDGE") || eq(name, "READ_ADC") ||
           eq(name, "READ_EDGE") || eq(name, "EVENTS") || eq(name, "TABLE_BEGIN") ||
           eq(name, "TABLE_SET") || eq(name, "PWM") || eq(name, "CLEAR");
}

/* Caller holds the interrupt mask. PA9 stays inactive until CMP1 has loaded. */
static int connected_enable_output(uint32_t compare, uint32_t requested_lease, int already_armed,
                                   int playlist, int unwired, int sync)
{
    uint32_t start;

    if (!adc_healthy())
        return 0;
    hrpwm_out2(0);
    HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS;
    pwm.out = 0;
    pwm.mod = SH_NONE;
    pwm.slew = 0u;
    pwm.level = -1;
    if (sync)
    {
        /* Hardware edge follower: PA7/COMP2 rising sets PA8. Falling restarts
           timer A. Sync mode 1 resets PA8 on that fall; mode 3 resets PA8 at
           CMP1 after the programmed positive extension. A missing fall leaves
           the timer running until period rollover resets PA8. */
        TA.RSTx1R = HRTIM_RST1R_SRT;
        TA.SETx1R = HRTIM_SET1R_EXTVNT1;
        TA.RSTx1R = (sync == 1 ? HRTIM_RST1R_EXTVNT6 : HRTIM_RST1R_CMP1) | HRTIM_RST1R_PER;
        TA.RSTxR = HRTIM_RSTR_EXTEVNT6;
    }
    else
    {
        TA.SETx1R = HRTIM_SET1R_PER;
        TA.RSTx1R = HRTIM_RST1R_CMP1;
        TA.RSTxR = 0u;
    }
    clone_sync_active = sync != 0;
    pwm.cmp = compare;
    pwm.now = (int32_t)compare;
    TA.CMP1xR = compare;
    delay_us(50u);
    if ((HRTIM1->sCommonRegs.ISR & (HRTIM_ISR_FLT5 | HRTIM_ISR_FLT6 | HRTIM_ISR_SYSFLT)) != 0u ||
        (unwired ? (!prot_state || !pin_read(GPIOA, 10)) : (prot_state && pin_read(GPIOA, 10))))
    {
        return 0;
    }

    start = now_ms;
    if (!already_armed)
    {
        lease_ms = requested_lease;
        deadline = start + requested_lease;
        cause = C_NONE;
        armed = 1;
        gpu_last_ms = start;
        evt(EV_ARM, 1);
    }
    pwm.out = 1;
    HRTIM1->sCommonRegs.OENR = HRTIM_OENR_TA1OEN;
    pin_mode(GPIOA, 8, 2, 13);
    program_owns_output = 1;
    program_active = playlist;
    hrpwm_out2(1);
    managed_unwired = unwired;
    return 1;
}

static void connected_start_failed(void)
{
    disarm(C_SYS);
    HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS;
    pwm.out = 0;
    playback_cancel(&program_state);
}

static struct connected_start_guard connected_guard(void)
{
    struct connected_start_guard guard;

    guard.armed = armed != 0;
    guard.output_owned = program_owns_output != 0;
    guard.fault_latched = flt != 0u;
    guard.dll_locked = dll_ok != 0;
    guard.state_protection_enabled = prot_state != 0;
    guard.interlock_open = guard.state_protection_enabled && pin_read(GPIOA, 10);
    guard.recorder_busy = log_busy() || cap.on || fi_dac_on
#if defined(BOARD_A_FI_PERIOD_DMA)
                          || fi_period_active
#endif
        ;
    return guard;
}

/* TIM2/DMA captures rising and falling edges at 170 MHz. Two disarmed captures
   compare PWM-IN with passive LINE so that replay can reproduce what the
   target actually saw through the V4.3 bypass path. */
static void connected_take_clone_capture(int input, uint32_t duration_ms,
                                         struct fi_pwm_capture *capture)
{
    cap_start(input, 0, 0, 1, 0u);
    run_for(duration_ms);
    cap_stop();
    memset(capture, 0, sizeof *capture);
    capture->periods = cap.per.n;
    capture->period_sum_ticks = cap.per.sum;
    capture->high_sum_ticks = cap.hi.sum;
    capture->period_min_ticks = cap.per.min;
    capture->period_max_ticks = cap.per.max;
    capture->high_min_ticks = cap.hi.min;
    capture->high_max_ticks = cap.hi.max;
    capture->missing_edges = cap.miss;
    capture->extra_edges = cap.extra;
    capture->overrun = cap.ovf | cap.gaps;
    clone_miss += cap.miss;
    clone_extra += cap.extra;
    clone_overrun |= capture->overrun;
}

/* The output plan is only a stable-carrier snapshot, never live edge replay. */
static enum fi_replay_status connected_clone_capture(uint32_t duration_ms)
{
    struct fi_pwm_capture capture;
    struct fi_replay_limits limits;
    struct fi_plan template_plan;
    struct fi_capability template_capability;
    struct fi_plan built_plan;
    struct fi_capability built_capability;
    uint32_t period;
    uint64_t scaled_compare;
    enum fi_replay_status result;

    clone_ready = 0;
    clone_samples = 0u;
    clone_miss = 0u;
    clone_extra = 0u;
    clone_overrun = 0u;
    clone_input_samples = 0u;
    clone_line_samples = 0u;
    if (duration_ms < 1u || duration_ms > 3u || armed || program_owns_output || fi_dac_on ||
        log_busy() || cap.on || flt || !dll_ok)
        return FI_REPLAY_CAPTURE;

    connected_take_clone_capture(2, duration_ms, &capture);
    clone_input_samples = capture.periods;

    memset(&limits, 0, sizeof limits);
    limits.minimum_period_ticks = 8u;
    limits.maximum_period_ticks = 2046u;
    limits.maximum_period_spread_ticks = 4u;
    limits.maximum_high_spread_ticks = 4u;
    limits.minimum_compare = 96u;
    limits.margin_compare = 96u;

    memset(&template_plan, 0, sizeof template_plan);
    template_plan.version = FI_PLAN_VERSION;
    template_plan.mode = (uint32_t)FI_MODE_PWM_REPLAY;
    template_plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    template_plan.period_ns = 1000u;
    template_plan.count = 1u;
    template_plan.lease_ns = 1000u;
    template_plan.point_count = 1u;

    memset(&template_capability, 0, sizeof template_capability);
    template_capability.mode = (uint32_t)FI_MODE_PWM_REPLAY;
    template_capability.quantum_ns = 1000u;
    template_capability.min_dwell_ns = 1000u;
    template_capability.max_period_ns = 1000u;
    template_capability.max_count = 1u;
    template_capability.max_total_ns = 1000u;

    result = fi_replay_build(&capture, &limits, &template_plan, &template_capability, &built_plan,
                             &built_capability, &period);
    if (result != FI_REPLAY_OK)
        return result;
    clone_input_period = period;
    clone_input_compare = (uint32_t)built_plan.baseline;

    connected_take_clone_capture(1, duration_ms, &capture);
    clone_line_samples = capture.periods;
    result = fi_replay_build(&capture, &limits, &template_plan, &template_capability, &built_plan,
                             &built_capability, &period);
    if (result != FI_REPLAY_OK)
        return result;
    clone_line_period = period;
    clone_line_compare = (uint32_t)built_plan.baseline;
    if ((clone_input_period > clone_line_period ? clone_input_period - clone_line_period
                                                : clone_line_period - clone_input_period) > 32u)
        return FI_REPLAY_UNSTABLE;

    scaled_compare =
        ((uint64_t)clone_line_compare * clone_input_period + (clone_line_period / 2u)) /
        clone_line_period;
    if (scaled_compare < 96u || scaled_compare > clone_input_period - 96u)
        return FI_REPLAY_RANGE;
    clone_period = clone_input_period;
    clone_compare = (uint32_t)scaled_compare;
    clone_samples =
        clone_input_samples < clone_line_samples ? clone_input_samples : clone_line_samples;
    clone_ready = 1;
    return FI_REPLAY_OK;
}

static void connected_clone_report(void)
{
    ok();
    kvs("mode", "stable_pwm_in_snapshot");
    kv("ready", clone_ready);
    kvu("samples", clone_samples);
    kvu("miss", clone_miss);
    kvu("extra", clone_extra);
    kvu("overrun", clone_overrun);
    kvu("per", clone_ready ? clone_period : 0u);
    kvu("cmp", clone_ready ? clone_compare : 0u);
    kvu("input_per", clone_ready ? clone_input_period : 0u);
    kvu("input_cmp", clone_ready ? clone_input_compare : 0u);
    kvu("line_per", clone_ready ? clone_line_period : 0u);
    kvu("line_cmp", clone_ready ? clone_line_compare : 0u);
    kvu("input_n", clone_input_samples);
    kvu("line_n", clone_line_samples);
    done();
}

static void connected_clone_follow_tick(uint32_t now)
{
    enum fi_follow_watch_result result;
    struct fi_follow_clock clock;

    if (clone_follow_watch.active == 0u)
        return;
    if (!fi_follow_live_guard(armed, program_owns_output, clone_sync_active, pwm.out,
                              managed_unwired, prot_state, pin_read(GPIOA, 10)))
    {
        clone_follow_loss = 3u;
        disarm(C_FOLLOW);
        return;
    }
    clock.now_ms = now;
    clock.count = (uint16_t)TIM4->CNT;
    result = fi_follow_watch_poll(&clone_follow_watch, &clock);
    if (result == FI_FOLLOW_WATCH_LEASE_EXPIRED)
        disarm(C_LEASE);
    else if (result != FI_FOLLOW_WATCH_ACTIVE)
    {
        clone_follow_loss = result == FI_FOLLOW_WATCH_SOURCE_LOST ? 1u : 2u;
        disarm(C_FOLLOW);
    }
}

static void connected_clone_follow_report(void)
{
    struct fi_follow_envelope envelope;
    struct fi_follow_profile profile;
    struct fi_follow_watch watch;
    uint32_t capture_ms;
    uint32_t loss;
    uint32_t extend_counts;
    uint32_t elapsed;
    uint32_t left;
    uint32_t now;
    uint32_t reason;
    int arm_state;
    int output_state;
    int unwired_state;
    uint32_t primask;

    primask = __get_PRIMASK();
    __disable_irq();
    envelope = clone_follow_envelope;
    profile = clone_follow_profile;
    watch = clone_follow_watch;
    capture_ms = clone_follow_capture_ms;
    loss = clone_follow_loss;
    extend_counts = clone_follow_extend_counts;
    now = now_ms;
    reason = (uint32_t)cause;
    arm_state = armed;
    output_state = pwm.out;
    unwired_state = managed_unwired;
    __set_PRIMASK(primask);
    elapsed = now - watch.started_ms;
    left = watch.active && elapsed < watch.lease_ms ? watch.lease_ms - elapsed : 0u;
    ok();
    kvs("mode",
        extend_counts == 0u ? "pwm_in_variable_duty_identity" : "pwm_in_variable_duty_extend");
    kv("configured", clone_follow_configured);
    kvu("active", watch.active);
    kvu("capture_ms", capture_ms);
    kvu("period_min_ticks", envelope.period_min_ticks);
    kvu("period_max_ticks", envelope.period_max_ticks);
    kvu("high_min_ticks", envelope.high_min_ticks);
    kvu("high_max_ticks", envelope.high_max_ticks);
    kvu("extend_counts", extend_counts);
    kvu("lease_ms", watch.lease_ms);
    kvu("input_n", profile.input_n);
    kvu("input_per_min", profile.input_per_min);
    kvu("input_per_max", profile.input_per_max);
    kvu("input_per_mean", profile.input_per_mean);
    kvu("input_hi_min", profile.input_hi_min);
    kvu("input_hi_max", profile.input_hi_max);
    kvu("line_n", profile.line_n);
    kvu("line_per_min", profile.line_per_min);
    kvu("line_per_max", profile.line_per_max);
    kvu("line_per_mean", profile.line_per_mean);
    kvu("line_hi_min", profile.line_hi_min);
    kvu("line_hi_max", profile.line_hi_max);
    kvu("timeout_per", profile.timeout_per);
    kvu32("source_edges", watch.source_edges);
    kvu("loss", loss);
    kvu("lease_left_ms", left);
    kv("armed", arm_state);
    kv("out", output_state);
    kv("unwired", unwired_state);
    kvu("cause", reason);
    done();
}

static int connected_clone_follow_start(uint32_t capture_ms,
                                        const struct fi_follow_envelope *envelope,
                                        uint32_t requested_lease, uint32_t extend_counts)
{
    struct fi_pwm_capture input;
    struct fi_pwm_capture line;
    struct fi_follow_profile profile;
    struct connected_start_guard guard;
    struct fi_follow_clock clock;
    uint32_t compare;
    uint32_t saved_period = 0u;
    uint32_t saved_compare = 0u;
    uint64_t mean_high;
    int accepted;
    int period_changed = 0;

    guard = connected_guard();
    if (!connected_unwired_start_allowed(&guard) ||
        !connected_lease_fits_new(requested_lease, 0u) ||
        (extend_counts != 0u && !fi_follow_extend_valid(envelope, extend_counts)))
        return 0;
    connected_take_clone_capture(2, capture_ms, &input);
    connected_take_clone_capture(1, capture_ms, &line);
    if (fi_follow_prepare(&input, &line, envelope, &profile) != FI_FOLLOW_OK)
        return 0;
    mean_high = (input.high_sum_ticks + input.periods / 2u) / input.periods;
    compare = extend_counts == 0u ? (uint32_t)(mean_high * FI_FOLLOW_HRTIM_SCALE) : extend_counts;
    if (compare < FI_FOLLOW_HRTIM_MARGIN ||
        compare > profile.timeout_per - FI_FOLLOW_HRTIM_MARGIN || compare < pwm.lim_lo ||
        compare > pwm.lim_hi)
        return 0;
    __disable_irq();
    guard = connected_guard();
    accepted = connected_unwired_start_allowed(&guard) &&
               connected_lease_fits_new(requested_lease, 0u) && adc_healthy();
    if (accepted)
    {
        saved_period = pwm.per;
        saved_compare = pwm.cmp;
        clone_sync_saved_period = pwm.per;
        clone_sync_saved_compare = pwm.cmp;
        pwm.per = profile.timeout_per;
        TA.PERxR = pwm.per;
        period_changed = 1;
        accepted =
            connected_enable_output(compare, requested_lease, 0, 0, 1, extend_counts == 0u ? 1 : 3);
        if (accepted)
        {
            clock.now_ms = now_ms;
            clock.count = (uint16_t)TIM4->CNT;
            accepted = fi_follow_watch_start(&clone_follow_watch, &clock, requested_lease);
        }
    }
    if (!accepted)
    {
        connected_start_failed();
        if (period_changed)
        {
            /* The ADC check in connected_enable_output may fail before it
               marks clone_sync_active, so disarm alone cannot restore PER. */
            TA.RSTx1R = HRTIM_RST1R_SRT;
            TA.SETx1R = HRTIM_SET1R_PER;
            TA.RSTx1R = HRTIM_RST1R_CMP1;
            TA.RSTxR = 0u;
            pwm.per = saved_period;
            pwm.cmp = saved_compare;
            pwm.now = (int32_t)saved_compare;
            TA.PERxR = saved_period;
            TA.CMP1xR = saved_compare;
            clone_sync_active = 0;
        }
    }
    else
    {
        clone_follow_envelope = *envelope;
        clone_follow_profile = profile;
        clone_follow_capture_ms = capture_ms;
        clone_follow_loss = 0u;
        clone_follow_extend_counts = extend_counts;
        clone_follow_configured = 1;
    }
    __enable_irq();
    return accepted;
}

enum connected_train_start_status
{
    CONNECTED_TRAIN_START_OK = 0,
    CONNECTED_TRAIN_START_ARGUMENT,
    CONNECTED_TRAIN_START_GUARD,
    CONNECTED_TRAIN_START_CAPTURE,
    CONNECTED_TRAIN_START_RANGE,
    CONNECTED_TRAIN_START_LOG
};

static enum connected_train_start_status
connected_clone_train_start_plan(uint32_t duration_ms, const struct fi_clone_train_plan *plan)
{
    int64_t magnitude;
    int64_t shifted_compare;
    struct fi_clone_train prepared;
    struct connected_start_guard guard;
    enum fi_replay_status capture_status;
    int accepted;

    if (duration_ms < 1u || duration_ms > 3u || !fi_clone_train_prepare(&prepared, plan))
        return CONNECTED_TRAIN_START_ARGUMENT;
    guard = connected_guard();
    if (!connected_unwired_start_allowed(&guard) || !connected_lease_fits_new(plan->lease_ms, 0u))
        return CONNECTED_TRAIN_START_GUARD;
    capture_status = connected_clone_capture(duration_ms);
    if (capture_status != FI_REPLAY_OK)
        return CONNECTED_TRAIN_START_CAPTURE;
    magnitude = plan->delta_counts < 0 ? -(int64_t)plan->delta_counts : plan->delta_counts;
    if (clone_period > 32751u ||
        (plan->delta_counts > 0 && magnitude > (int64_t)(clone_period - clone_compare - 96u)) ||
        (plan->delta_counts < 0 && magnitude > (int64_t)(clone_compare - 96u)))
        return CONNECTED_TRAIN_START_RANGE;
    shifted_compare = plan->delta_counts > 0 ? magnitude : (int64_t)clone_period - magnitude;
    if (shifted_compare < 96 || shifted_compare > (int64_t)(clone_period - 96u) ||
        shifted_compare < (int64_t)pwm.lim_lo || shifted_compare > (int64_t)pwm.lim_hi ||
        clone_compare < pwm.lim_lo || clone_compare > pwm.lim_hi)
        return CONNECTED_TRAIN_START_RANGE;
    if (!connected_clone_train_log_start(&prepared))
        return CONNECTED_TRAIN_START_LOG;
    __disable_irq();
    clone_train = prepared;
    guard = connected_guard();
    if (!connected_unwired_start_allowed(&guard) || !connected_lease_fits_new(plan->lease_ms, 0u))
        accepted = 0;
    else
    {
        clone_sync_saved_period = pwm.per;
        clone_sync_saved_compare = pwm.cmp;
        pwm.per = clone_period * 2u;
        TA.PERxR = pwm.per;
        accepted = connected_enable_output(clone_compare, plan->lease_ms, 0, 0, 1, 1);
        if (accepted)
        {
            clone_train_compare = (uint32_t)shifted_compare;
            accepted = fi_clone_train_begin(&clone_train, now_ms);
            if (accepted && plan->delay_ms == 0u)
            {
                if (fi_clone_train_tick(&clone_train, now_ms) != FI_CLONE_TRAIN_APPLY)
                    accepted = 0;
                else
                    connected_clone_train_select(clone_train_compare, 1);
            }
        }
    }
    if (!accepted)
        connected_start_failed();
    __enable_irq();
    return accepted ? CONNECTED_TRAIN_START_OK : CONNECTED_TRAIN_START_GUARD;
}

#define CONNECTED_SWEEP_CONFIG_RECORDS 6u
#define CONNECTED_SWEEP_AXIS_RECORDS 2u
#define CONNECTED_SWEEP_ATTEMPT_RECORDS 6u

enum connected_sweep_result
{
    CONNECTED_SWEEP_IDLE = 0,
    CONNECTED_SWEEP_RUNNING = 1,
    CONNECTED_SWEEP_FOUND = 2,
    CONNECTED_SWEEP_EXHAUSTED = 3,
    CONNECTED_SWEEP_CANCELLED = 4,
    CONNECTED_SWEEP_ERROR = 5
};

static uint32_t connected_clone_sweep_required(void)
{
    return CONNECTED_SWEEP_CONFIG_RECORDS +
           (CONNECTED_SWEEP_AXIS_RECORDS * clone_sweep.axis_count) + 1u +
           (CONNECTED_SWEEP_ATTEMPT_RECORDS * clone_sweep.plan.total);
}

static int connected_clone_sweep_append(uint32_t event, uint32_t flags, uint32_t attempt,
                                        uint32_t data0, uint32_t data1)
{
    struct fi_log_record record;
    enum fi_store_status status;

    if (fi_flash_status != (uint32_t)FI_STORE_OK || !fi_camp_safe_confirm(NULL))
        return 0;
    record.event = event;
    record.flags = flags;
    record.sequence = fi_flash_store.next_sequence;
    record.attempt = attempt;
    record.uptime_ms = now_ms;
    record.data0 = data0;
    record.data1 = data1;
    status = fi_store_append(&fi_flash_store, &record);
    if (status != FI_STORE_OK)
    {
        fi_flash_status = (uint32_t)status;
        return 0;
    }
    return 1;
}

static int connected_clone_sweep_log_config(void)
{
    const struct fi_clone_train_plan *base = &clone_sweep.plan.base;
    uint32_t attempt = fi_flash_store.next_sequence;
    uint32_t index;

    clone_sweep.first_sequence = attempt;
    if (!connected_clone_sweep_append(FI_LOG_CONFIG, 0x7800u, attempt, clone_sweep.plan.total,
                                      (uint32_t)base->delta_counts) ||
        !connected_clone_sweep_append(FI_LOG_CONFIG, 0x7801u, attempt,
                                      base->delay_ms | (base->width_ms << 16u),
                                      base->interval_ms | (base->count << 16u)) ||
        !connected_clone_sweep_append(FI_LOG_CONFIG, 0x7802u, attempt, base->lease_ms,
                                      clone_sweep.duration_ms) ||
        !connected_clone_sweep_append(FI_LOG_CONFIG, 0x7803u, attempt,
                                      clone_sweep.predicate.minimum_mv |
                                          (clone_sweep.predicate.maximum_mv << 16u),
                                      clone_sweep.cooldown_ms) ||
        !connected_clone_sweep_append(FI_LOG_CONFIG, 0x7804u, attempt, clone_sweep.axis_count,
                                      connected_clone_sweep_required()) ||
        !connected_clone_sweep_append(FI_LOG_CONFIG, 0x7805u, attempt, 1u,
                                      clone_sweep.predicate.mode))
        return 0;
    for (index = 0u; index < clone_sweep.axis_count; ++index)
    {
        const struct fi_clone_sweep_axis *axis = &clone_sweep.axes[index];

        if (!connected_clone_sweep_append(FI_LOG_CONFIG, 0x7810u + index * 2u, attempt, axis->field,
                                          (uint32_t)axis->first) ||
            !connected_clone_sweep_append(FI_LOG_CONFIG, 0x7811u + index * 2u, attempt,
                                          (uint32_t)axis->step, axis->choices))
            return 0;
    }
    return 1;
}

static int connected_clone_sweep_read_sense(uint32_t *millivolts)
{
    uint32_t sample;
    uint32_t vdda;

    if (millivolts == NULL || !fi_camp_safe_confirm(NULL))
        return 0;
    if (!adc_conv_checked(ADC3, 5, 3, &sample) || !adc_conv_checked(ADC3, 5, 3, &sample))
        return 0;
    vdda = adc_vdda_last();
    if (vdda < 1800u || vdda > 3600u || sample > 4095u)
        return 0;
    *millivolts = (sample * vdda * 2u + 2047u) / 4095u;
    return 1;
}

static void connected_clone_sweep_finish(uint32_t result, uint32_t error)
{
    clone_sweep.active = 0;
    clone_sweep.awaiting_terminal = 0;
    clone_sweep.result = result;
    clone_sweep.error = error;
    clone_sweep.found = result == (uint32_t)CONNECTED_SWEEP_FOUND;
    clone_sweep.terminal_sequence = fi_flash_store.next_sequence;
    if (!connected_clone_sweep_append(FI_LOG_TERMINAL, 0x780fu, clone_sweep.first_sequence,
                                      result | (error << 8u), clone_sweep.attempted))
    {
        clone_sweep.error = 8u;
        clone_sweep.result = (uint32_t)CONNECTED_SWEEP_ERROR;
        clone_sweep.terminal_sequence = 0u;
        clone_sweep.found = 0;
    }
}

static void connected_clone_sweep_poll(void)
{
    struct fi_clone_train_plan next_plan;
    enum connected_train_start_status start_status;
    uint32_t sensed_mv;

    if (!clone_sweep.active)
        return;
    if (clone_sweep.awaiting_terminal)
    {
        if (clone_train_log_open || clone_train_log_pending || !fi_camp_safe_confirm(NULL))
            return;
        if (fi_flash_status != (uint32_t)FI_STORE_OK ||
            clone_train_log_error != (uint32_t)FI_STORE_OK ||
            clone_train_log_terminal_seq != clone_sweep.last_attempt + 4u)
        {
            connected_clone_sweep_finish(CONNECTED_SWEEP_ERROR, 8u);
            return;
        }
        clone_sweep.last_terminal_sequence = clone_train_log_terminal_seq;
        clone_sweep.attempted++;
        if (clone_sweep.cancelled)
        {
            connected_clone_sweep_finish(clone_sweep.error != 0u ? CONNECTED_SWEEP_ERROR
                                                                 : CONNECTED_SWEEP_CANCELLED,
                                         clone_sweep.error);
            return;
        }
        if (clone_train_log_terminal.event != (uint32_t)FI_LOG_ATTEMPT_RESULT)
        {
            connected_clone_sweep_finish(CONNECTED_SWEEP_ERROR, 6u);
            return;
        }
        if (!connected_clone_sweep_read_sense(&sensed_mv))
        {
            connected_clone_sweep_finish(CONNECTED_SWEEP_ERROR, 7u);
            return;
        }
        clone_sweep.last_sense_mv = sensed_mv;
        if (!connected_clone_sweep_append(FI_LOG_CONFIG, 0x780eu, clone_sweep.last_attempt,
                                          sensed_mv, clone_sweep.attempted - 1u))
        {
            connected_clone_sweep_finish(CONNECTED_SWEEP_ERROR, 8u);
            return;
        }
        if (fi_sense_condition_match(&clone_sweep.predicate, sensed_mv))
        {
            connected_clone_sweep_finish(CONNECTED_SWEEP_FOUND, 0u);
            return;
        }
        if (clone_sweep.attempted >= clone_sweep.plan.total)
        {
            connected_clone_sweep_finish(CONNECTED_SWEEP_EXHAUSTED, 0u);
            return;
        }
        clone_sweep.awaiting_terminal = 0;
        clone_sweep.next_due_ms = now_ms + clone_sweep.cooldown_ms;
        return;
    }
    if (clone_sweep.cancelled)
    {
        connected_clone_sweep_finish(CONNECTED_SWEEP_CANCELLED, 0u);
        return;
    }
    if ((int32_t)(now_ms - clone_sweep.next_due_ms) < 0)
        return;
    if (fi_clone_sweep_get(&clone_sweep.plan, clone_sweep.attempted, &next_plan) !=
        FI_CLONE_SWEEP_OK)
    {
        connected_clone_sweep_finish(CONNECTED_SWEEP_ERROR, 1u);
        return;
    }
    start_status = connected_clone_train_start_plan(clone_sweep.duration_ms, &next_plan);
    if (start_status != CONNECTED_TRAIN_START_OK)
    {
        /* A start may have already written four train records. Its safe
           disarm will queue the corresponding abort before the sweep ends. */
        if (clone_train_log_open || clone_train_log_pending)
        {
            clone_sweep.last_attempt = clone_train_log_attempt;
            clone_sweep.awaiting_terminal = 1;
            clone_sweep.cancelled = 1;
            clone_sweep.error = (uint32_t)start_status + 1u;
        }
        else
            connected_clone_sweep_finish(CONNECTED_SWEEP_ERROR, (uint32_t)start_status + 1u);
        return;
    }
    clone_sweep.last_attempt = clone_train_log_attempt;
    clone_sweep.awaiting_terminal = 1;
}

static void connected_clone_sweep_report(void)
{
    ok();
    kvs("mode", "pwm_in_edge_shift_sweep");
    kv("configured", clone_sweep.configured);
    kv("predicate_set", clone_sweep.predicate_set);
    kv("committed", clone_sweep.committed);
    kv("active", clone_sweep.active);
    kv("awaiting", clone_sweep.awaiting_terminal);
    kv("cancelled", clone_sweep.cancelled);
    kvu("result", clone_sweep.result);
    kvu("error", clone_sweep.error);
    kvu("total", clone_sweep.plan.total);
    kvu("attempted", clone_sweep.attempted);
    kvu("axes", clone_sweep.axis_count);
    kvu("sense_mv", clone_sweep.last_sense_mv);
    kvu("predicate_mode", clone_sweep.predicate.mode);
    kv("found", clone_sweep.found);
    kvu("first_seq", clone_sweep.first_sequence);
    kvu("attempt_seq", clone_sweep.last_attempt);
    kvu("attempt_terminal_seq", clone_sweep.last_terminal_sequence);
    kvu("terminal_seq", clone_sweep.terminal_sequence);
    kv("armed", armed);
    kv("out", pwm.out);
    done();
}

static int connected_clone_sweep_command(char **args, int count)
{
    int32_t values[7];
    int32_t field, first, step, choices;
    struct fi_clone_train prepared;
    enum fi_clone_sweep_status sweep_status;
    struct connected_start_guard guard;
    uint32_t index;

    if (eq(args[0], "FI_CLONE_SWEEP?") && count == 1)
    {
        connected_clone_sweep_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_SWEEP_BASE_UNWIRED"))
    {
        struct fi_clone_train_plan proposed;

        if (count != 9 || !eq(args[8], "1") || clone_sweep.active || !fi_camp_safe_confirm(NULL) ||
            fi_camp_running() || clone_train_log_open || clone_train_log_pending)
        {
            err("FI_CLONE_SWEEP_BASE");
            return 1;
        }
        for (index = 0u; index < 7u; ++index)
        {
            if (!to_int(args[index + 1u], &values[index]))
            {
                err("FI_CLONE_SWEEP_BASE");
                return 1;
            }
        }
        if (values[0] < 1 || values[0] > 3 || values[2] < 0 || values[3] < 0 || values[4] < 0 ||
            values[5] < 0 || values[6] < 0)
        {
            err("FI_CLONE_SWEEP_BASE");
            return 1;
        }
        memset(&proposed, 0, sizeof proposed);
        proposed.delta_counts = values[1];
        proposed.delay_ms = (uint32_t)values[2];
        proposed.width_ms = (uint32_t)values[3];
        proposed.interval_ms = (uint32_t)values[4];
        proposed.count = (uint32_t)values[5];
        proposed.lease_ms = (uint32_t)values[6];
        if (!fi_clone_train_prepare(&prepared, &proposed))
        {
            err("FI_CLONE_SWEEP_BASE");
            return 1;
        }
        memset(&clone_sweep, 0, sizeof clone_sweep);
        clone_sweep.duration_ms = (uint32_t)values[0];
        clone_sweep.plan.base = proposed;
        clone_sweep.configured = 1;
        connected_clone_sweep_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_SWEEP_PRED") || eq(args[0], "FI_CLONE_SWEEP_PRED_MODE"))
    {
        int32_t minimum, maximum, cooldown;
        uint32_t mode;
        int extended = eq(args[0], "FI_CLONE_SWEEP_PRED_MODE");
        struct fi_sense_condition proposed;

        mode = (uint32_t)FI_SENSE_INSIDE;
        if (extended && count == 5)
        {
            if (eq(args[1], "inside"))
                mode = (uint32_t)FI_SENSE_INSIDE;
            else if (eq(args[1], "outside"))
                mode = (uint32_t)FI_SENSE_OUTSIDE;
            else if (eq(args[1], "at_least"))
                mode = (uint32_t)FI_SENSE_AT_LEAST;
            else if (eq(args[1], "at_most"))
                mode = (uint32_t)FI_SENSE_AT_MOST;
            else
                mode = 0u;
        }
        if (count != (extended ? 5 : 4) || !clone_sweep.configured || clone_sweep.active ||
            !fi_camp_safe_confirm(NULL) || !to_int(args[extended ? 2 : 1], &minimum) ||
            !to_int(args[extended ? 3 : 2], &maximum) ||
            !to_int(args[extended ? 4 : 3], &cooldown) || minimum < 0 || maximum < minimum ||
            maximum > 6600 || cooldown < 10 || cooldown > 5000)
        {
            err("FI_CLONE_SWEEP_PRED");
            return 1;
        }
        proposed.mode = mode;
        proposed.minimum_mv = (uint32_t)minimum;
        proposed.maximum_mv = (uint32_t)maximum;
        if (!fi_sense_condition_valid(&proposed))
        {
            err("FI_CLONE_SWEEP_PRED");
            return 1;
        }
        clone_sweep.predicate = proposed;
        clone_sweep.cooldown_ms = (uint32_t)cooldown;
        clone_sweep.predicate_set = 1;
        clone_sweep.committed = 0;
        connected_clone_sweep_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_SWEEP_AXIS"))
    {
        if (count != 5 || !clone_sweep.configured || clone_sweep.active ||
            clone_sweep.axis_count >= FI_CLONE_SWEEP_MAX_AXES || !to_int(args[1], &field) ||
            !to_int(args[2], &first) || !to_int(args[3], &step) || !to_int(args[4], &choices) ||
            field < (int32_t)FI_CLONE_SWEEP_DELTA || field > (int32_t)FI_CLONE_SWEEP_LEASE ||
            choices < 1 || choices > (int32_t)FI_CLONE_SWEEP_MAX_ATTEMPTS)
        {
            err("FI_CLONE_SWEEP_AXIS");
            return 1;
        }
        clone_sweep.axes[clone_sweep.axis_count].field = (uint32_t)field;
        clone_sweep.axes[clone_sweep.axis_count].first = first;
        clone_sweep.axes[clone_sweep.axis_count].step = step;
        clone_sweep.axes[clone_sweep.axis_count].choices = (uint32_t)choices;
        clone_sweep.axis_count++;
        clone_sweep.committed = 0;
        connected_clone_sweep_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_SWEEP_COMMIT") && count == 1)
    {
        if (!clone_sweep.configured || !clone_sweep.predicate_set || clone_sweep.active ||
            !fi_sense_condition_valid(&clone_sweep.predicate) || !fi_camp_safe_confirm(NULL))
        {
            err("FI_CLONE_SWEEP_COMMIT");
            return 1;
        }
        sweep_status = fi_clone_sweep_init(&clone_sweep.plan, &clone_sweep.plan.base,
                                           clone_sweep.axes, clone_sweep.axis_count);
        clone_sweep.committed =
            sweep_status == FI_CLONE_SWEEP_OK && fi_flash_status == (uint32_t)FI_STORE_OK &&
            fi_store_free_slots(&fi_flash_store) >= connected_clone_sweep_required();
        if (clone_sweep.committed)
            connected_clone_sweep_report();
        else
            err("FI_CLONE_SWEEP_COMMIT");
        return 1;
    }
    if (eq(args[0], "FI_CLONE_SWEEP_RUN_UNWIRED") && count == 2)
    {
        guard = connected_guard();
        if (!eq(args[1], "1") || !clone_sweep.committed || clone_sweep.active ||
            !connected_unwired_start_allowed(&guard) || !fi_camp_safe_confirm(NULL) ||
            fi_camp_running() || clone_train_log_open || clone_train_log_pending ||
            fi_flash_status != (uint32_t)FI_STORE_OK ||
            fi_store_free_slots(&fi_flash_store) < connected_clone_sweep_required())
        {
            err("FI_CLONE_SWEEP_GUARD");
            return 1;
        }
        clone_sweep.attempted = 0u;
        clone_sweep.last_sense_mv = 0u;
        clone_sweep.last_attempt = 0u;
        clone_sweep.last_terminal_sequence = 0u;
        clone_sweep.terminal_sequence = 0u;
        clone_sweep.error = 0u;
        clone_sweep.found = 0;
        clone_sweep.cancelled = 0;
        if (!connected_clone_sweep_log_config())
        {
            err("FI_CLONE_SWEEP_LOG");
            return 1;
        }
        clone_sweep.active = 1;
        clone_sweep.awaiting_terminal = 0;
        clone_sweep.result = (uint32_t)CONNECTED_SWEEP_RUNNING;
        clone_sweep.next_due_ms = now_ms;
        connected_clone_sweep_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_SWEEP_CANCEL") && count == 1)
    {
        clone_sweep.cancelled = 1;
        if (clone_train_log_open && (armed || program_owns_output))
        {
            __disable_irq();
            disarm(C_CMD);
            __enable_irq();
        }
        connected_clone_sweep_report();
        return 1;
    }
    return 0;
}

static int connected_start_program(uint32_t requested_lease, int already_armed, int unwired)
{
    struct connected_start_guard guard;
    uint32_t remaining;
    uint32_t start;
    uint32_t compare;
    uint16_t code = 0u;
    int valid;

    __disable_irq();
    start = now_ms;
    remaining = already_armed ? (uint32_t)(deadline - start) : requested_lease;
    guard = connected_guard();
    valid = (unwired ? connected_unwired_start_allowed(&guard)
                     : connected_start_allowed(&guard, already_armed != 0)) &&
            (already_armed
                 ? connected_lease_fits_existing(start, deadline, lease_ms, program.duration_ms)
                 : connected_lease_fits_new(requested_lease, program.duration_ms)) &&
            program.committed && program_per == pwm.per && program_lim_lo == pwm.lim_lo &&
            program_lim_hi == pwm.lim_hi && pwm.mod == SH_NONE && pwm.slew == 0u &&
            pwm.level == -1 && pwm.out == 0 &&
            connected_program_limits(&program, pwm.per, pwm.lim_lo, pwm.lim_hi);
    if (!valid || !playback_start(&program, &program_state, start, remaining) ||
        !playback_step(&program, &program_state, start, &code) ||
        !connected_duty_compare(code, pwm.per, pwm.lim_lo, pwm.lim_hi, &compare))
    {
        connected_start_failed();
        __enable_irq();
        return 0;
    }

    if (!connected_enable_output(compare, requested_lease, already_armed, 1, unwired, 0))
    {
        connected_start_failed();
        __enable_irq();
        return 0;
    }
    __enable_irq();
    return 1;
}

static int connected_run_hrpwm(uint32_t code, uint32_t requested_lease, uint32_t *compare,
                               int already_armed, int unwired)
{
    struct connected_start_guard guard;
    int valid;

    __disable_irq();
    guard = connected_guard();
    valid = (unwired ? connected_unwired_start_allowed(&guard)
                     : connected_start_allowed(&guard, already_armed != 0)) &&
            (already_armed ? connected_lease_fits_existing(now_ms, deadline, lease_ms, 0u)
                           : connected_lease_fits_new(requested_lease, 0u)) &&
            connected_duty_compare(code, pwm.per, pwm.lim_lo, pwm.lim_hi, compare);
    if (!valid || !connected_enable_output(*compare, requested_lease, already_armed, 0, unwired, 0))
    {
        connected_start_failed();
        __enable_irq();
        return 0;
    }
    __enable_irq();
    return 1;
}

static int fi_pwm_pulse_start_plan(const struct fi_plan *plan, int unwired)
{
    struct fi_capability capability;
    uint32_t compare;
    uint32_t point;

    if (pwm.per != fi_camp_pwm_per || pwm.lim_lo != fi_camp_pwm_low ||
        pwm.lim_hi != fi_camp_pwm_high || pwm.mod != SH_NONE || pwm.slew != 0u || pwm.level != -1 ||
        pwm.out || armed || program_owns_output || plan->lease_ns % 1000000u != 0u)
        return 0;
    fi_pwm_pulse_capability(&capability);
    if (!fi_pwm_pulse_prepare(&fi_pwm_pulse, plan, &capability) ||
        !connected_duty_compare((uint32_t)plan->baseline, pwm.per, pwm.lim_lo, pwm.lim_hi,
                                &compare))
        return 0;
    for (point = 0u; point < plan->point_count; ++point)
    {
        if (!connected_duty_compare((uint32_t)(plan->baseline + plan->points[point].delta), pwm.per,
                                    pwm.lim_lo, pwm.lim_hi, &compare))
            return 0;
    }
    if (!connected_run_hrpwm((uint32_t)plan->baseline, plan->lease_ns / 1000000u, &compare, 0,
                             unwired))
        return 0;
    if (!fi_pwm_pulse_begin(&fi_pwm_pulse, now_ms))
    {
        disarm(C_SYS);
        return 0;
    }
    return 1;
}

#if defined(BOARD_A_FI_PERIOD_DMA)
void DMA1_Channel4_IRQHandler(void)
{
    fi_stm32_hrtim_period_dma_irq(&fi_period_dev);
}
#endif

#if defined(BOARD_A_FI_US_DEV)
static int fi_us_apply(void *context, const struct fi_event *event)
{
    const struct fi_us_dev_context *selected = (const struct fi_us_dev_context *)context;
    uint32_t compare;

    if (selected == NULL || event == NULL || fi_us_gate_off || !armed || !program_owns_output ||
        !managed_unwired || !pwm.out || flt || !pin_read(GPIOA, 10) || pin_read(GPIOA, 9) ||
        (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) == 0u ||
        (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u)
        return 0;
    if (event->kind == (uint32_t)FI_EVENT_RESTORE)
        compare = selected->baseline_compare;
    else if (event->kind == (uint32_t)FI_EVENT_APPLY && event->point_index < selected->point_count)
        compare = selected->point_compare[event->point_index];
    else
        return 0;
    TA.CMP1xR = compare;
    pwm.cmp = compare;
    pwm.now = (int32_t)compare;
    return 1;
}

static void fi_us_safe_off(void *context)
{
    (void)context;
    TA.RSTx2R = HRTIM_RST2R_SRT;
    HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS;
    fi_us_gate_off = 1;
    pwm.out = 0;
}

void TIM3_IRQHandler(void)
{
    fi_stm32_us_executor_irq(&fi_us_dev);
}

static void fi_us_capability(struct fi_capability *capability)
{
    memset(capability, 0, sizeof *capability);
    capability->mode = (uint32_t)FI_MODE_PWM_DUTY;
    capability->quantum_ns = FI_US_SCHEDULE_QUANTUM_NS;
    capability->min_dwell_ns = FI_STM32_US_MIN_DWELL_NS;
    capability->max_delay_ns = FI_STM32_US_MAX_SHOT_NS;
    capability->max_period_ns = FI_STM32_US_MAX_SHOT_NS;
    capability->max_count = FI_US_SCHEDULE_MAX_COUNT;
    capability->max_total_ns = FI_STM32_US_MAX_SHOT_NS;
    capability->value_min = 1;
    capability->value_max = 4094;
    capability->allow_negative_offset = 1u;
}

static int fi_camp_us_reject(uint32_t detail)
{
    fi_camp_us_match_valid = 0;
    (void)fi_campaign_set_backend_detail(&fi_camp, detail);
    return 0;
}

/* A RULE match is sampled by the existing campaign at 1 ms cadence. TIM3
   starts only after this guarded baseline handoff, and is the action's
   microsecond origin. There is no electrical trigger-edge timestamp here. */
static int fi_camp_us_action_start(const struct fi_plan *plan, uint32_t attempt)
{
    struct fi_capability capability;
    struct fi_stm32_us_io io;
    struct connected_start_guard guard;
    uint32_t baseline_compare;
    uint32_t action_compare;
    uint32_t lease_ms;
    uint32_t current_cycle;
#if defined(BOARD_A_FI_SHAPE_DEV)
    struct fi_shape_campaign_compares shape_compares;
    struct fi_shape_duty_context shape_duty;
    uint32_t point;
    uint32_t shape_lateness_ns = FI_STM32_US_MAX_LATENESS_NS;
#endif

    if (plan == NULL || !fi_camp_us_mode || !fi_camp_ram_only || !fi_camp_unwired ||
        plan->mode != FI_MODE_PWM_DUTY || plan->trigger != FI_TRIGGER_RULE ||
        (plan->point_count != 1u
#if defined(BOARD_A_FI_SHAPE_DEV)
         && !fi_camp_shape_mode
#endif
         ) ||
        !fi_camp_us_match_valid || fi_camp_us_match_attempt != attempt ||
        fi_camp_rule_state.result != FI_TRIGGER_RULE_MATCH ||
        fi_camp_rule_state.previous_sample_id != fi_camp_us_match_sample.sample_id)
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_MATCH_INVALID);
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0u ||
        !fi_us_campaign_match_fresh(fi_camp_us_match_sample.now_ticks, now_ms,
                                    fi_camp_us_match_cycle, DWT->CYCCNT, HCLK_HZ / 1000000u))
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_MATCH_STALE);
    if (fi_us_started || (TIM3->CR1 & TIM_CR1_CEN) != 0u || !fi_camp_safe_confirm(NULL) ||
        pwm.per != fi_camp_pwm_per || pwm.lim_lo != fi_camp_pwm_low ||
        pwm.lim_hi != fi_camp_pwm_high || !pin_read(GPIOA, 9) ||
        (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) != 0u ||
        (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u)
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
    guard = connected_guard();
    if (!connected_unwired_start_allowed(&guard) || pwm.mod != SH_NONE || pwm.slew != 0u ||
        pwm.level != -1 || plan->lease_ns % 1000000u != 0u)
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
    lease_ms = plan->lease_ns / 1000000u;
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_mode)
    {
        if (fi_camp_shape_grid_mode &&
            (!fi_camp_shape_grid_active_valid || fi_camp_shape_grid_active_attempt != attempt ||
             fi_camp_shape_grid_spec_hash(&fi_camp_shape_grid_active_spec) !=
                 fi_camp_shape_grid_spec_hashes[attempt] ||
             !fi_camp_shape_grid_plan_equal(&fi_camp_shape_grid_active_plan, plan)))
            return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_PREPARE);
        shape_lateness_ns =
            (fi_camp_shape_grid_mode ? fi_camp_shape_grid_active_spec.max_lateness_us
                                     : fi_camp_shape_spec.max_lateness_us) *
            FI_US_SCHEDULE_QUANTUM_NS;
        if (lease_ms < 100u || lease_ms > 1000u)
            return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
        fi_us_capability(&capability);
        shape_duty.period = pwm.per;
        shape_duty.low = pwm.lim_lo;
        shape_duty.high = pwm.lim_hi;
        if (fi_shape_campaign_compare_table(plan, fi_camp_shape_compare, &shape_duty,
                                            &shape_compares) != FI_OK)
            return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_PREPARE);
        baseline_compare = shape_compares.baseline;
        for (point = 0u; point < shape_compares.point_count; ++point)
            fi_us_context.point_compare[point] = shape_compares.points[point];
        fi_us_context.point_count = shape_compares.point_count;
    }
    else
#endif
    {
        if (lease_ms < 100u || lease_ms > 1000u ||
            !connected_duty_compare((uint32_t)plan->baseline, pwm.per, pwm.lim_lo, pwm.lim_hi,
                                    &baseline_compare) ||
            !connected_duty_compare((uint32_t)(plan->baseline + plan->points[0].delta), pwm.per,
                                    pwm.lim_lo, pwm.lim_hi, &action_compare))
            return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
        fi_us_capability(&capability);
        fi_us_context.baseline_compare = baseline_compare;
        fi_us_context.point_compare[0] = action_compare;
        fi_us_context.point_count = 1u;
    }
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (fi_camp_shape_mode)
        fi_us_context.baseline_compare = baseline_compare;
#endif
    io.apply = fi_us_apply;
    io.safe_off = fi_us_safe_off;
    if (fi_stm32_us_executor_prepare(&fi_us_dev, plan, &capability,
#if defined(BOARD_A_FI_SHAPE_DEV)
                                     fi_camp_shape_mode ? shape_lateness_ns :
#endif
                                                        FI_STM32_US_MAX_LATENESS_NS,
                                     &io, &fi_us_context) != FI_OK)
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_PREPARE);
    if (!connected_run_hrpwm((uint32_t)plan->baseline, lease_ms, &baseline_compare, 0, 1))
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
    __disable_irq();
    current_cycle = DWT->CYCCNT;
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0u ||
        !fi_us_campaign_match_fresh(fi_camp_us_match_sample.now_ticks, now_ms,
                                    fi_camp_us_match_cycle, current_cycle, HCLK_HZ / 1000000u))
    {
        __enable_irq();
        disarm(C_SYS);
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_MATCH_STALE);
    }
    if (!armed || !program_owns_output || !managed_unwired || !pwm.out || flt ||
        !pin_read(GPIOA, 10) || pin_read(GPIOA, 9) ||
        (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) == 0u ||
        (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u || (TIM3->CR1 & TIM_CR1_CEN) != 0u)
    {
        __enable_irq();
        disarm(C_SYS);
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD);
    }
    fi_us_gate_off = 0;
    NVIC_DisableIRQ(TIM3_IRQn);
    NVIC_ClearPendingIRQ(TIM3_IRQn);
    fi_us_systick_priority = NVIC_GetPriority(SysTick_IRQn);
    fi_us_uart_priority = NVIC_GetPriority(USART3_IRQn);
    NVIC_SetPriority(SysTick_IRQn, 1u);
    NVIC_SetPriority(USART3_IRQn, 1u);
    NVIC_SetPriority(TIM3_IRQn, 0u);
    /* Recheck after priority writes. The first event is at least 100 us
       away and TIM3_IRQn remains masked until the post-start age check. */
    current_cycle = DWT->CYCCNT;
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0u ||
        !fi_us_campaign_match_fresh(fi_camp_us_match_sample.now_ticks, now_ms,
                                    fi_camp_us_match_cycle, current_cycle, HCLK_HZ / 1000000u))
    {
        NVIC_SetPriority(SysTick_IRQn, fi_us_systick_priority);
        NVIC_SetPriority(USART3_IRQn, fi_us_uart_priority);
        __enable_irq();
        disarm(C_SYS);
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_MATCH_STALE);
    }
    if (!fi_stm32_us_executor_start_rule_recent(
            &fi_us_dev, &fi_camp_rule_state, &fi_camp_us_match_sample, now_ms,
            (uint32_t)(current_cycle - fi_camp_us_match_cycle), HCLK_HZ / 1000000u))
    {
        TIM3->DIER = 0u;
        TIM3->CR1 = 0u;
        NVIC_SetPriority(SysTick_IRQn, fi_us_systick_priority);
        NVIC_SetPriority(USART3_IRQn, fi_us_uart_priority);
        __enable_irq();
        disarm(C_SYS);
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_TIMER_START);
    }
    /* TIM3 is now counting, but its IRQ is still masked. A handoff that
       crossed the age limit during the start call cannot emit an event. */
    current_cycle = DWT->CYCCNT;
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0u ||
        !fi_us_campaign_match_fresh(fi_camp_us_match_sample.now_ticks, now_ms,
                                    fi_camp_us_match_cycle, current_cycle, HCLK_HZ / 1000000u))
    {
        fi_stm32_us_executor_cancel(&fi_us_dev);
        NVIC_SetPriority(SysTick_IRQn, fi_us_systick_priority);
        NVIC_SetPriority(USART3_IRQn, fi_us_uart_priority);
        __enable_irq();
        disarm(C_SYS);
        return fi_camp_us_reject((uint32_t)FI_BACKEND_DETAIL_MATCH_STALE);
    }
    fi_us_started = 1;
    fi_camp_us_match_valid = 0;
    NVIC_EnableIRQ(TIM3_IRQn);
    __enable_irq();
    return 1;
}

static void fi_us_report(void)
{
    uint32_t due_us = 0u;
    uint32_t previous_irq_mask;
    uint32_t active_snapshot;
    uint32_t terminal_snapshot;
    uint32_t applied_snapshot;
    int armed_snapshot;
    int out_snapshot;
    int unwired_snapshot;

    previous_irq_mask = __get_PRIMASK();
    __disable_irq();
    if (fi_us_started && fi_us_dev.active == 0u)
        disarm(fi_us_dev.terminal == (uint32_t)FI_STM32_US_DONE ? C_CMD : C_SYS);
    active_snapshot = fi_us_dev.active;
    terminal_snapshot = fi_us_dev.terminal;
    applied_snapshot = fi_us_dev.applied;
    armed_snapshot = armed;
    out_snapshot = pwm.out;
    unwired_snapshot = managed_unwired;
    if (active_snapshot != 0u)
        due_us = fi_us_dev.schedule.pending.at_ns / FI_US_SCHEDULE_QUANTUM_NS;
    if (previous_irq_mask == 0u)
        __enable_irq();
    ok();
    kvs("mode", "tim3_pwm_unwired_dev");
    kvs("time_unit", "us");
    kvs("output_unit", "duty_code_12bit");
    kv("active", active_snapshot != 0u);
    kvu("terminal", terminal_snapshot);
    kvu("applied", applied_snapshot);
    kvu("due_us", due_us);
    kv("armed", armed_snapshot);
    kv("out", out_snapshot);
    kv("unwired", unwired_snapshot);
    done();
}

static int fi_us_command(char **args, int count)
{
    int32_t values[8];
    int index;
    uint32_t baseline_compare;
    uint32_t action_compare;
    struct fi_capability capability;
    struct fi_stm32_us_io io;

    if (eq(args[0], "FI_US?"))
    {
        if (count != 1)
            err("FI_US_ARGUMENT");
        else
            fi_us_report();
        return 1;
    }
    if (eq(args[0], "FI_US_CANCEL"))
    {
        if (fi_camp_us_mode && fi_camp_running())
            err("FI_US_CAMPAIGN_OWNED");
        else if (count != 1 || !fi_us_started)
            err("FI_US_NOT_RUNNING");
        else
        {
            disarm(C_CMD);
            fi_us_report();
        }
        return 1;
    }
    if (!eq(args[0], "FI_US_RUN_UNWIRED"))
        return 0;
    if (count != 10 || !eq(args[1], "1"))
    {
        err("FI_US_ACK_REQUIRED");
        return 1;
    }
    for (index = 0; index < 8; ++index)
        if (!to_int(args[index + 2], &values[index]))
        {
            err("FI_US_ARGUMENT");
            return 1;
        }
    if (values[0] < 1 || values[0] > 4094 || values[1] < -4093 || values[1] > 4093 ||
        values[2] < 0 || values[2] > 58000 || values[3] < -58000 || values[3] > 58000 ||
        values[4] < 20 || values[4] > 10000 || values[5] < 0 || values[5] > 10000 ||
        values[6] < 1 || values[6] > 64 || values[7] < 100 || values[7] > 1000)
    {
        err("FI_US_RANGE");
        return 1;
    }
    if (!fi_diag_idle_safe() || fi_flash_status != (uint32_t)FI_STORE_OK || fi_us_started ||
        pwm.mod != SH_NONE || pwm.slew != 0u || pwm.level != -1 || (TIM3->CR1 & TIM_CR1_CEN) != 0u)
    {
        err("FI_US_GUARD");
        return 1;
    }
    memset(&fi_us_plan, 0, sizeof fi_us_plan);
    fi_us_plan.version = FI_PLAN_VERSION;
    fi_us_plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    fi_us_plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    fi_us_plan.baseline = values[0];
    fi_us_plan.offset_ns = values[3] * 1000;
    fi_us_plan.delay_ns = (uint32_t)values[2] * 1000u;
    fi_us_plan.period_ns = (uint32_t)values[4] * 1000u;
    fi_us_plan.interval_ns = (uint32_t)values[5] * 1000u;
    fi_us_plan.count = (uint32_t)values[6];
    fi_us_plan.lease_ns = (uint32_t)values[7] * 1000000u;
    fi_us_plan.point_count = 1u;
    fi_us_plan.points[0].delta = values[1];
    fi_us_capability(&capability);
    if (!connected_duty_compare((uint32_t)values[0], pwm.per, pwm.lim_lo, pwm.lim_hi,
                                &baseline_compare) ||
        !connected_duty_compare((uint32_t)(values[0] + values[1]), pwm.per, pwm.lim_lo, pwm.lim_hi,
                                &action_compare))
    {
        err("FI_US_DUTY_GUARD");
        return 1;
    }
    fi_us_context.baseline_compare = baseline_compare;
    fi_us_context.point_compare[0] = action_compare;
    fi_us_context.point_count = 1u;
    io.apply = fi_us_apply;
    io.safe_off = fi_us_safe_off;
    if (fi_stm32_us_executor_prepare(&fi_us_dev, &fi_us_plan, &capability,
                                     FI_STM32_US_MAX_LATENESS_NS, &io, &fi_us_context) != FI_OK)
    {
        err("FI_US_PLAN");
        return 1;
    }
    if (!connected_run_hrpwm((uint32_t)values[0], (uint32_t)values[7], &baseline_compare, 0, 1))
    {
        err("FI_US_OUTPUT_GUARD");
        return 1;
    }
    /* A SysTick safety disarm may have happened after the guarded start
       returned. Recheck and arm TIM3 while interrupts are masked. */
    __disable_irq();
    if (!armed || !program_owns_output || !managed_unwired || !pwm.out || flt ||
        !pin_read(GPIOA, 10) || (HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u)
    {
        __enable_irq();
        disarm(C_SYS);
        err("FI_US_RECHECK_GUARD");
        return 1;
    }
    fi_us_gate_off = 0;
    NVIC_DisableIRQ(TIM3_IRQn);
    NVIC_ClearPendingIRQ(TIM3_IRQn);
    fi_us_systick_priority = NVIC_GetPriority(SysTick_IRQn);
    fi_us_uart_priority = NVIC_GetPriority(USART3_IRQn);
    NVIC_SetPriority(SysTick_IRQn, 1u);
    NVIC_SetPriority(USART3_IRQn, 1u);
    NVIC_SetPriority(TIM3_IRQn, 0u);
    if (!fi_stm32_us_executor_start(&fi_us_dev))
    {
        NVIC_SetPriority(SysTick_IRQn, fi_us_systick_priority);
        NVIC_SetPriority(USART3_IRQn, fi_us_uart_priority);
        __enable_irq();
        disarm(C_SYS);
        err("FI_US_TIMER_GUARD");
        return 1;
    }
    fi_us_started = 1;
    NVIC_EnableIRQ(TIM3_IRQn);
    __enable_irq();
    fi_us_report();
    return 1;
}
#endif

static int connected_dac_command(char **args, int count)
{
    int32_t values[9] = {0};
    int unwired;
    int sense;
    int pulse;
    int i;
    int expected;
    struct fi_analog_profile profile;

    if (eq(args[0], "FI_DAC?") && count == 1)
    {
        fi_dac_report();
        return 1;
    }
    if (eq(args[0], "FI_DAC_OFF") && count == 1)
    {
        fi_dac_stop();
        fi_dac_report();
        return 1;
    }
    sense = eq(args[0], "FI_DAC_SENSE_RAW") || eq(args[0], "FI_DAC_SENSE_RAW_UNWIRED");
    pulse = eq(args[0], "FI_DAC_PULSE") || eq(args[0], "FI_DAC_PULSE_UNWIRED");
    unwired = eq(args[0], "FI_DAC_SET_UNWIRED") || eq(args[0], "FI_DAC_SENSE_RAW_UNWIRED") ||
              eq(args[0], "FI_DAC_PULSE_UNWIRED");
    if (!sense && !pulse && !eq(args[0], "FI_DAC_SET") && !eq(args[0], "FI_DAC_SET_UNWIRED"))
        return 0;
    expected = sense ? (unwired ? 10 : 9) : (pulse ? (unwired ? 9 : 8) : (unwired ? 4 : 3));
    if (count != expected || (unwired && !eq(args[expected - 1], "1")))
    {
        err("FI_DAC_ARGUMENT");
        return 1;
    }
    for (i = 1; i < expected - unwired; ++i)
    {
        if (!to_int(args[i], &values[i - 1]))
        {
            err("FI_DAC_ARGUMENT");
            return 1;
        }
    }
    if (pulse)
    {
        if (!fi_dac_pulse_begin(values, unwired))
            err("FI_DAC_PULSE_GUARD");
        else
            fi_dac_report();
        return 1;
    }
    if (!sense)
    {
        if (values[0] < 200 || values[1] < 100 || values[1] > 30000 ||
            !fi_dac_begin((uint32_t)values[0], 0u, (uint32_t)values[1], 1, unwired))
            err("FI_DAC_GUARD");
        else
            fi_dac_report();
        return 1;
    }
    if (values[0] < 0 || values[1] < values[0] || values[2] < 200 || values[3] < 0 ||
        values[3] > 131072 || values[4] < -3000 || values[4] > 3000 || values[5] < 0 ||
        values[5] > 64 || values[6] < 1 || values[6] > 100 || values[7] < 100 || values[7] > 30000)
    {
        err("FI_DAC_RANGE");
        return 1;
    }
    memset(&profile, 0, sizeof profile);
    profile.vdda_mv = adc_vdda_last();
    /* V4.3 RS3/RS6 divide the external SENSE voltage by two at PB13. */
    profile.divider_num = 2u;
    profile.divider_den = 1u;
    profile.source_min_mv = (uint32_t)values[0];
    profile.source_max_mv = (uint32_t)values[1];
    profile.output_min_mv = 200u;
    profile.output_max_mv = profile.vdda_mv > 200u ? profile.vdda_mv - 200u : 0u;
    profile.baseline_mv = (uint32_t)values[2];
    profile.gain_q16 = (uint32_t)values[3];
    profile.offset_mv = values[4];
    profile.delay_samples = (uint32_t)values[5];
    if (fi_analog_init(&fi_dac_sense, &profile) != FI_ANALOG_OK ||
        !fi_dac_begin(profile.baseline_mv, (uint32_t)values[6], (uint32_t)values[7], 2, unwired))
        err("FI_DAC_GUARD");
    else
        fi_dac_report();
    return 1;
}

static void fi_log_report(const struct fi_log_record *record)
{
    ok();
    fi_kvu_full("event", record->event);
    fi_kvu_full("flags", record->flags);
    fi_kvu_full("seq", record->sequence);
    fi_kvu_full("attempt", record->attempt);
    fi_kvu_full("uptime_ms", record->uptime_ms);
    fi_kvu_full("data0", record->data0);
    fi_kvu_full("data1", record->data1);
    done();
}

static int fi_camp_start_allowed(int unwired)
{
    struct connected_start_guard guard;

    if (fi_camp_base.mode == FI_MODE_DAC_CONTROL)
        return fi_dac_start_allowed(unwired);
    if (fi_camp_base.mode != FI_MODE_PWM_DUTY)
        return 0;
    guard = connected_guard();
    return unwired ? connected_unwired_start_allowed(&guard) : connected_start_allowed(&guard, 0);
}

static int fi_camp_axis_values(struct fi_sweep_axis *axis, int32_t first, int32_t step,
                               int32_t choices, int32_t minimum, int32_t maximum, int64_t scale)
{
    int64_t last;

    if (choices < 1 || choices > 32 || first < minimum || first > maximum ||
        step < minimum - maximum || step > maximum - minimum || (choices > 1 && step == 0))
        return 0;
    last = (int64_t)first + (int64_t)step * (int64_t)(choices - 1);
    if (last < minimum || last > maximum)
        return 0;
    axis->first = (int64_t)first * scale;
    axis->step = (int64_t)step * scale;
    axis->choices = (uint32_t)choices;
    return 1;
}

static int fi_camp_axis_can_append(const struct fi_sweep_axis *axis)
{
    uint32_t index;
    uint32_t total = axis->choices;

    if (fi_camp_axis_count >= FI_SWEEP_MAX_AXES)
        return 0;
    for (index = 0u; index < fi_camp_axis_count; ++index)
    {
        if (fi_camp_axes[index].field == axis->field &&
            fi_camp_axes[index].point_index == axis->point_index)
            return 0;
        if (fi_camp_axes[index].choices == 0u ||
            total > FI_SWEEP_MAX_SHOTS / fi_camp_axes[index].choices)
            return 0;
        total *= fi_camp_axes[index].choices;
    }
    return 1;
}

static int fi_camp_rule_node_allowed(const struct fi_trigger_rule_node *node)
{
    if (node->max_age_ticks > 5000u)
        return 0;
    if (node->kind == FI_TRIGGER_RULE_PWM_RANGE)
        return node->lower >= 1u && node->lower <= node->upper && node->upper <= 2046u &&
               ((node->auxiliary_lower == 0u && node->auxiliary_upper == 0u) ||
                (node->auxiliary_lower >= 8u && node->auxiliary_lower <= node->auxiliary_upper &&
                 node->auxiliary_upper <= 2046u && node->lower < node->auxiliary_upper));
    if (node->kind == FI_TRIGGER_RULE_PWM_DUTY_RANGE)
        return node->lower <= node->upper && node->upper <= 10000u && node->auxiliary_lower == 0u &&
               node->auxiliary_upper == 0u;
    if (node->kind == FI_TRIGGER_RULE_EVENT_MASK)
        return node->lower != 0u && (node->lower & ~FI_CAMP_RULE_EVENT_SUPPORTED_MASK) == 0u &&
               (node->upper & ~node->lower) == 0u && node->auxiliary_lower == 0u &&
               node->auxiliary_upper == 0u && node->max_age_ticks == 0u;
    if (node->kind == FI_TRIGGER_RULE_SENSE_RANGE)
        return node->lower <= node->upper && node->upper <= 7200u && node->auxiliary_lower == 0u &&
               node->auxiliary_upper == 0u;
    if (node->kind == FI_TRIGGER_RULE_ELAPSED_RANGE)
        return node->lower <= node->upper && node->upper <= 5000u && node->auxiliary_lower == 0u &&
               node->auxiliary_upper == 0u && node->max_age_ticks == 0u;
    if (node->kind == FI_TRIGGER_RULE_SENSE_RISE || node->kind == FI_TRIGGER_RULE_SENSE_FALL)
        return node->lower >= 1u && node->lower <= node->upper && node->upper <= 7200u &&
               node->auxiliary_lower >= 1u && node->auxiliary_lower <= node->auxiliary_upper &&
               node->auxiliary_upper <= 5000u && node->max_age_ticks == 0u;
    if (node->kind == FI_TRIGGER_RULE_PWM_HIGH_RUN)
        return node->lower >= 1u && node->lower <= node->upper && node->upper <= 2045u &&
               node->auxiliary_lower >= 2u && node->auxiliary_lower <= 5000u &&
               node->auxiliary_upper >= 1u && node->auxiliary_upper <= 5000u &&
               node->max_age_ticks == 0u;
    if (node->kind == FI_TRIGGER_RULE_PWM_DUTY_RUN)
        return node->lower <= node->upper && node->upper <= 10000u && node->auxiliary_lower >= 2u &&
               node->auxiliary_lower <= 5000u && node->auxiliary_upper >= 1u &&
               node->auxiliary_upper <= 5000u && node->max_age_ticks == 0u;
    if (node->kind == FI_TRIGGER_RULE_SENSE_RUN)
        return node->lower <= node->upper && node->upper <= 7200u && node->auxiliary_lower >= 2u &&
               node->auxiliary_lower <= 5000u && node->auxiliary_upper >= 1u &&
               node->auxiliary_upper <= 5000u && node->max_age_ticks == 0u;
    if (node->kind == FI_TRIGGER_RULE_PWM_HIGH_RISE ||
        node->kind == FI_TRIGGER_RULE_PWM_HIGH_FALL ||
        node->kind == FI_TRIGGER_RULE_PWM_PERIOD_RISE ||
        node->kind == FI_TRIGGER_RULE_PWM_PERIOD_FALL)
        return node->lower >= 1u && node->lower <= node->upper && node->upper <= 2046u &&
               node->auxiliary_lower >= 1u && node->auxiliary_lower <= node->auxiliary_upper &&
               node->auxiliary_upper <= 5000u && node->max_age_ticks == 0u;
    return (node->kind == FI_TRIGGER_RULE_AND || node->kind == FI_TRIGGER_RULE_OR ||
            node->kind == FI_TRIGGER_RULE_NOT) &&
           node->lower == 0u && node->upper == 0u && node->auxiliary_lower == 0u &&
           node->auxiliary_upper == 0u && node->max_age_ticks == 0u;
}

static int connected_campaign_command(char **args, int count)
{
    int32_t values[7] = {0};
    int index;

    if (eq(args[0], "FI_CAMP?") && count == 1)
    {
        fi_camp_report();
        return 1;
    }
#if defined(BOARD_A_FI_US_DEV)
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (eq(args[0], "FI_CAMP_SHAPE?"))
    {
        if (count != 1 || !fi_camp_shape_staged)
            err("FI_CAMP_SHAPE");
        else
            fi_camp_shape_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_ANCHOR?"))
    {
        if (count != 2 || !to_int(args[1], &values[0]) || values[0] < 0 ||
            !fi_camp_shape_anchor_report((uint32_t)values[0]))
            err("FI_CAMP_SHAPE_ANCHOR");
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_DORMANT_ANCHOR?"))
    {
        if (count != 2 || !to_int(args[1], &values[0]) || values[0] < 0 ||
            !fi_camp_shape_dormant_anchor_report((uint32_t)values[0]))
            err("FI_CAMP_SHAPE_DORMANT_ANCHOR");
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_AXIS?"))
    {
        if (count != 2 || !to_int(args[1], &values[0]) || values[0] < 0 ||
            !fi_camp_shape_grid_axis_report((uint32_t)values[0]))
            err("FI_CAMP_SHAPE_AXIS");
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_GRID?") && count == 1)
    {
        fi_camp_shape_grid_report();
        return 1;
    }
#endif
    if (eq(args[0], "FI_CAMP_US_PLAN?"))
    {
        if (count != 1 || !fi_camp_us_mode || !fi_camp_base_set)
            err("FI_CAMP_US_PLAN");
        else
            fi_camp_us_plan_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_US_AXIS?"))
    {
        if (count != 2 || !to_int(args[1], &values[0]) || values[0] < 0 ||
            !fi_camp_us_axis_report((uint32_t)values[0]))
            err("FI_CAMP_US_AXIS");
        return 1;
    }
#endif
    if (eq(args[0], "FI_CAMP_RESPONSE?"))
    {
        if (count != 1 || fi_camp_running() || !fi_camp_response_enabled)
            err("FI_CAMP_RESPONSE");
        else
        {
            ok();
            kvu("nodes", fi_camp_response_state.spec.node_count);
            kvu32("node_mask", fi_camp_response_node_mask);
            kvu("window_start_ms", fi_camp_response_state.spec.window_start_ms);
            kvu("window_end_ms", fi_camp_response_state.spec.window_end_ms);
            kvu("timeout_ms", fi_camp_response_state.spec.timeout_ms);
            kvu("cooldown_ms", fi_camp_options.cooldown_ms);
            kvu("active_watchdog_ms", fi_camp_options.trigger_timeout_ms);
            kvu32("hash", fi_camp_response_hash());
            kv("valid", fi_camp_response_complete());
            done();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RESPONSE_NODE?"))
    {
        const struct fi_response_node *node;
        uint32_t response_index;

        if (count != 2 || fi_camp_running() || !fi_camp_response_enabled ||
            !to_int(args[1], &values[0]) || values[0] < 0 ||
            (uint32_t)values[0] >= fi_camp_response_state.spec.node_count ||
            (fi_camp_response_node_mask & (1u << (uint32_t)values[0])) == 0u)
        {
            err("FI_CAMP_RESPONSE_NODE");
            return 1;
        }
        response_index = (uint32_t)values[0];
        node = &fi_camp_response_state.spec.nodes[response_index];
        ok();
        kvu("index", response_index);
        kvu("node_kind", node->kind);
        kv("lower", node->lower);
        kv("upper", node->upper);
        kvu("run_length", node->run_length);
        kvu("maximum_gap_ms", node->maximum_gap_ms);
        done();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_PRED?"))
    {
        if (count != 1 || fi_camp_running() || !fi_camp_predicate_set || fi_camp_response_enabled)
            err("FI_CAMP_PRED");
        else
        {
            ok();
            kvu("mode", fi_camp_predicate.mask);
            kv("min_mv", fi_camp_predicate.minimum);
            kv("max_mv", fi_camp_predicate.maximum);
            kvu("cooldown_ms", fi_camp_options.cooldown_ms);
            kvu("trigger_timeout_ms", fi_camp_options.trigger_timeout_ms);
            done();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RULE?"))
    {
        if (count != 1 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_RULE)
            err("FI_CAMP_RULE");
        else
        {
            ok();
            kvu("nodes", fi_camp_rule_state.spec.node_count);
            kvu("stages", fi_camp_rule_state.spec.stage_count);
            kvu("node_mask", fi_camp_rule_node_mask);
            kvu("stage_mask", fi_camp_rule_stage_mask);
            kvu("timeout_ms", fi_camp_trigger_timeout_ms);
            kvu32("hash", fi_camp_rule_hash());
            kv("valid", fi_camp_rule_complete());
            kv("sampled_pwm", 1);
            done();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RULE_NODE?"))
    {
        const struct fi_trigger_rule_node *node;
        uint32_t rule_index;

        if (count != 2 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_RULE || !to_int(args[1], &values[0]) ||
            values[0] < 0 || (uint32_t)values[0] >= fi_camp_rule_state.spec.node_count ||
            (fi_camp_rule_node_mask & (1u << (uint32_t)values[0])) == 0u)
        {
            err("FI_CAMP_RULE_NODE");
            return 1;
        }
        rule_index = (uint32_t)values[0];
        node = &fi_camp_rule_state.spec.nodes[rule_index];
        ok();
        kvu("index", rule_index);
        kvu("node_kind", node->kind);
        kvu("lo", node->lower);
        kvu("hi", node->upper);
        kvu("aux_lo", node->auxiliary_lower);
        kvu("aux_hi", node->auxiliary_upper);
        kvu("age_ms", node->max_age_ticks);
        done();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RULE_STAGE?"))
    {
        const struct fi_trigger_rule_stage *stage;
        uint32_t rule_index;

        if (count != 2 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_RULE || !to_int(args[1], &values[0]) ||
            values[0] < 0 || (uint32_t)values[0] >= fi_camp_rule_state.spec.stage_count ||
            (fi_camp_rule_stage_mask & (1u << (uint32_t)values[0])) == 0u)
        {
            err("FI_CAMP_RULE_STAGE");
            return 1;
        }
        rule_index = (uint32_t)values[0];
        stage = &fi_camp_rule_state.spec.stages[rule_index];
        ok();
        kvu("index", rule_index);
        kvu("first", stage->first_node);
        kvu("count", stage->node_count);
        kvu("min_ms", stage->minimum_delay_ticks);
        kvu("max_ms", stage->maximum_delay_ticks);
        done();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_TRIG_PWM_STEP?"))
    {
        uint32_t step;

        if (count != 2 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_PATTERN || !to_int(args[1], &values[0]) ||
            values[0] < 0 || (uint32_t)values[0] >= fi_camp_pwm_pattern.count ||
            (fi_camp_pwm_pattern_steps & (1u << (uint32_t)values[0])) == 0u)
        {
            err("FI_CAMP_TRIG_PWM_STEP");
            return 1;
        }
        step = (uint32_t)values[0];
        ok();
        kvu("index", step);
        kvu("hi_min", fi_camp_pwm_pattern.steps[step].minimum_ticks);
        kvu("hi_max", fi_camp_pwm_pattern.steps[step].maximum_ticks);
        kvu("per_min", fi_camp_pwm_pattern.steps[step].minimum_period_ticks);
        kvu("per_max", fi_camp_pwm_pattern.steps[step].maximum_period_ticks);
        done();
        return 1;
    }
    if (eq(args[0], "FI_LOG?") && count == 2)
    {
        struct fi_log_record record;

        if (!to_int(args[1], &values[0]) || values[0] < 0 ||
            (uint32_t)values[0] >= fi_ram_storage.used ||
            fi_log_decode(fi_ram_log[values[0]], &record) != FI_LOG_OK)
            err("FI_LOG_INDEX");
        else
            fi_log_report(&record);
        return 1;
    }
    if (eq(args[0], "FI_FLASH?") && count == 1)
    {
        ok();
        kvu("status", fi_flash_status);
        kvu("used", fi_flash_store.next_slot);
        kvu("free", fi_store_free_slots(&fi_flash_store));
        kvu("next_seq", fi_flash_store.next_sequence);
        done();
        return 1;
    }
    if (eq(args[0], "FI_FLASH_DIAG?") && count == 1)
    {
        struct fi_stm32_flash_diag diag;

        fi_stm32_flash_get_diag(&diag);
        ok();
        fi_kvu_full("calls", diag.calls);
        fi_kvu_full("address", diag.address);
        fi_kvu_full("reason", diag.reason);
        fi_kvu_full("sr", diag.status);
        fi_kvu_full("cr", diag.control);
        fi_kvu_full("low", diag.actual_low);
        fi_kvu_full("high", diag.actual_high);
        done();
        return 1;
    }
    if (eq(args[0], "FI_FLASH_LOG?") && count == 2)
    {
        struct fi_log_record record;

        if (fi_flash_status != (uint32_t)FI_STORE_OK || !to_int(args[1], &values[0]) ||
            values[0] < 0 || (uint32_t)values[0] >= fi_flash_store.next_slot ||
            fi_log_decode(&fi_flash_store.region[(uint32_t)values[0] * FI_LOG_BYTES], &record) !=
                FI_LOG_OK)
            err("FI_FLASH_INDEX");
        else
            fi_log_report(&record);
        return 1;
    }
    if (eq(args[0], "FI_LOG_CLEAR") && count == 1)
    {
        if (fi_camp_running() || !fi_camp_safe_confirm(NULL))
            err("FI_CAMP_BUSY");
        else
        {
            fi_camp_clear();
            fi_camp_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_CANCEL") && count == 1)
    {
        if (!fi_camp_running() || fi_campaign_cancel(&fi_camp, now_ms) != FI_CAMPAIGN_OK)
            err("FI_CAMP_CANCEL");
        else
        {
            fi_camp_trigger_wait = 0;
            fi_camp_trigger_cooldown = 0;
            fi_camp_trigger_stop_capture();
            fi_camp_report();
        }
        return 1;
    }
#if defined(BOARD_A_FI_SHAPE_DEV)
    if (eq(args[0], "FI_CAMP_SHAPE_PLAN"))
    {
        struct fi_shape_spec staged;

        if (count != 8 || fi_camp_running())
        {
            err("FI_CAMP_SHAPE_PLAN");
            return 1;
        }
        for (index = 1; index < 8; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_SHAPE_PLAN");
                return 1;
            }
        }
        if (values[0] < (int32_t)FI_SHAPE_RECTANGLE || values[0] > (int32_t)FI_SHAPE_PIECEWISE ||
            values[1] < 1 || values[1] > 4094 || values[2] < -4095 || values[2] > 4095 ||
            values[3] < 0 || values[3] > 58000 || values[4] < -58000 || values[4] > 58000 ||
            values[5] < 40 || values[5] > 10000 || values[6] < 100 || values[6] > 1000)
        {
            err("FI_CAMP_SHAPE_PLAN");
            return 1;
        }
        memset(&staged, 0, sizeof staged);
        staged.kind = (uint32_t)values[0];
        staged.trigger = (uint32_t)FI_TRIGGER_RULE;
        staged.baseline_code = values[1];
        staged.delta_code = values[2];
        staged.delay_us = (uint32_t)values[3];
        staged.offset_us = values[4];
        staged.width_us = (uint32_t)values[5];
        staged.lease_ms = (uint32_t)values[6];
        staged.pulse_count = 1u;
        staged.burst_count = 1u;
        staged.max_lateness_us = FI_STM32_US_MAX_LATENESS_NS / FI_US_SCHEDULE_QUANTUM_NS;
        staged.steps =
            (staged.kind == (uint32_t)FI_SHAPE_RAMP || staged.kind == (uint32_t)FI_SHAPE_TRIANGLE)
                ? 2u
                : 0u;
        fi_camp_shape_spec = staged;
        fi_camp_shape_staged = 1;
        fi_camp_shape_grid_anchor_mask = 0u;
        fi_camp_shape_invalidate();
        fi_camp_shape_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_TIMING"))
    {
        if (count != 6 || fi_camp_running() || !fi_camp_shape_staged)
        {
            err("FI_CAMP_SHAPE_TIMING");
            return 1;
        }
        for (index = 1; index < 6; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_SHAPE_TIMING");
                return 1;
            }
        }
        if (values[0] < 1 || values[0] > (int32_t)FI_SHAPE_MAX_PULSES || values[1] < 0 ||
            values[1] > 10000 || values[2] < 1 || values[2] > (int32_t)FI_SHAPE_MAX_BURSTS ||
            values[3] < 0 || values[3] > 10000 || values[4] < 0 ||
            values[4] > (int32_t)FI_SHAPE_MAX_STEPS)
        {
            err("FI_CAMP_SHAPE_TIMING");
            return 1;
        }
        fi_camp_shape_spec.pulse_count = (uint32_t)values[0];
        fi_camp_shape_spec.gap_us = (uint32_t)values[1];
        fi_camp_shape_spec.burst_count = (uint32_t)values[2];
        fi_camp_shape_spec.interval_us = (uint32_t)values[3];
        fi_camp_shape_spec.steps = (uint32_t)values[4];
        fi_camp_shape_invalidate();
        fi_camp_shape_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_ANCHOR"))
    {
        if (count != 4 || fi_camp_running() || !fi_camp_shape_staged ||
            fi_camp_shape_spec.kind != (uint32_t)FI_SHAPE_PIECEWISE ||
            !to_int(args[1], &values[0]) || !to_int(args[2], &values[1]) ||
            !to_int(args[3], &values[2]) || values[0] < 0 ||
            values[0] >= (int32_t)FI_SHAPE_MAX_ANCHORS ||
            (uint32_t)values[0] > fi_camp_shape_spec.anchor_count || values[1] < 0 ||
            (uint32_t)values[1] >= fi_camp_shape_spec.width_us || values[2] < -4095 ||
            values[2] > 4095)
        {
            err("FI_CAMP_SHAPE_ANCHOR");
            return 1;
        }
        fi_camp_shape_spec.anchors[(uint32_t)values[0]].at_us = (uint32_t)values[1];
        fi_camp_shape_spec.anchors[(uint32_t)values[0]].delta_code = values[2];
        if ((uint32_t)values[0] == fi_camp_shape_spec.anchor_count)
            fi_camp_shape_spec.anchor_count++;
        fi_camp_shape_grid_anchor_mask |= 1u << (uint32_t)values[0];
        fi_camp_shape_invalidate();
        fi_camp_shape_anchor_report((uint32_t)values[0]);
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_DORMANT_ANCHOR"))
    {
        if (count != 4 || fi_camp_running() || !fi_camp_shape_staged ||
            !to_int(args[1], &values[0]) || !to_int(args[2], &values[1]) ||
            !to_int(args[3], &values[2]) || values[0] < 0 ||
            values[0] >= (int32_t)FI_SHAPE_MAX_ANCHORS ||
            (uint32_t)values[0] < fi_camp_shape_spec.anchor_count || values[1] < 0 ||
            (uint32_t)values[1] >= fi_camp_shape_spec.width_us || values[2] < -4095 ||
            values[2] > 4095)
        {
            err("FI_CAMP_SHAPE_DORMANT_ANCHOR");
            return 1;
        }
        fi_camp_shape_spec.anchors[(uint32_t)values[0]].at_us = (uint32_t)values[1];
        fi_camp_shape_spec.anchors[(uint32_t)values[0]].delta_code = values[2];
        fi_camp_shape_grid_anchor_mask |= 1u << (uint32_t)values[0];
        fi_camp_shape_invalidate();
        fi_camp_shape_dormant_anchor_report((uint32_t)values[0]);
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_LATENESS_US"))
    {
        if (count != 2 || fi_camp_running() || !fi_camp_shape_staged ||
            !to_int(args[1], &values[0]) || values[0] < 0 ||
            values[0] > (int32_t)(FI_STM32_US_MAX_LATENESS_NS / FI_US_SCHEDULE_QUANTUM_NS))
            err("FI_CAMP_SHAPE_LATENESS_US");
        else
        {
            fi_camp_shape_spec.max_lateness_us = (uint32_t)values[0];
            fi_camp_shape_invalidate();
            fi_camp_shape_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_COMPILE"))
    {
        struct fi_capability capability;
        struct fi_plan plan;
        uint32_t events;

        if (count != 1 || fi_camp_running() || !fi_camp_shape_staged)
        {
            err("FI_CAMP_SHAPE_COMPILE");
            return 1;
        }
        fi_us_capability(&capability);
        if (fi_shape_compile(&fi_camp_shape_spec, &capability, &plan, &events) != FI_OK)
        {
            err("FI_CAMP_SHAPE_COMPILE");
            return 1;
        }
        fi_camp_base = plan;
        fi_camp_shape_event_count = events;
        fi_camp_shape_mode = 1;
        fi_camp_us_mode = 1;
        fi_camp_shape_grid_axis_count = 0u;
        fi_camp_shape_grid_mode = 0;
        fi_camp_shape_grid_active_valid = 0;
        fi_camp_us_match_valid = 0;
        fi_camp_base_set = 1;
        fi_camp_axis_count = 0u;
        fi_camp_ready = 0;
        fi_camp_ram_only = 0;
        fi_camp_trigger_enabled = 0;
        fi_camp_trigger_wait = 0;
        fi_camp_trigger_cooldown = 0;
        fi_camp_trigger_stop_capture();
        memset(&fi_camp_pwm_pattern, 0, sizeof fi_camp_pwm_pattern);
        fi_camp_pwm_pattern_steps = 0u;
        memset(&fi_camp_rule_state, 0, sizeof fi_camp_rule_state);
        fi_camp_rule_node_mask = 0u;
        fi_camp_rule_stage_mask = 0u;
        memset(&fi_camp_predicate, 0, sizeof fi_camp_predicate);
        fi_camp_predicate_set = 0;
        fi_camp_response_reset();
        fi_camp_shape_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_AXIS_CLEAR"))
    {
        if (count != 1 || fi_camp_running() || !fi_camp_shape_mode)
            err("FI_CAMP_SHAPE_AXIS_CLEAR");
        else
        {
            fi_camp_shape_grid_axis_count = 0u;
            fi_camp_shape_grid_mode = 0;
            fi_camp_shape_grid_active_valid = 0;
            fi_camp_shape_grid_config_records = 0u;
            fi_camp_ready = 0;
            fi_camp_shape_grid_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_SHAPE_AXIS"))
    {
        struct fi_shape_sweep_axis axis;
        uint32_t candidate_total;
        uint32_t axis_index;

        if (count != 6 || fi_camp_running() || !fi_camp_shape_mode || !fi_camp_base_set ||
            fi_camp_axis_count != 0u || fi_camp_shape_grid_axis_count >= FI_SHAPE_SWEEP_MAX_AXES)
        {
            err("FI_CAMP_SHAPE_AXIS");
            return 1;
        }
        for (index = 1; index < 6; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_SHAPE_AXIS");
                return 1;
            }
        }
        if (values[0] < 1 || values[1] < 0 || values[4] < 1)
        {
            err("FI_CAMP_SHAPE_AXIS");
            return 1;
        }
        axis.field = (uint32_t)values[0];
        axis.anchor_index = (uint32_t)values[1];
        axis.first = values[2];
        axis.step = values[3];
        axis.choices = (uint32_t)values[4];
        if (!fi_shape_sweep_axis_check(&axis))
        {
            err("FI_CAMP_SHAPE_AXIS");
            return 1;
        }
        candidate_total = axis.choices;
        for (axis_index = 0u; axis_index < fi_camp_shape_grid_axis_count; ++axis_index)
        {
            const struct fi_shape_sweep_axis *other = &fi_camp_shape_grid_axes[axis_index];

            if ((axis.field == other->field && axis.anchor_index == other->anchor_index) ||
                candidate_total > FI_SHAPE_SWEEP_MAX_CANDIDATES / other->choices)
            {
                err("FI_CAMP_SHAPE_AXIS");
                return 1;
            }
            candidate_total *= other->choices;
        }
        fi_camp_shape_grid_axes[fi_camp_shape_grid_axis_count] = axis;
        fi_camp_shape_grid_axis_count++;
        fi_camp_shape_grid_mode = 0;
        fi_camp_shape_grid_active_valid = 0;
        fi_camp_shape_grid_config_records = 0u;
        fi_camp_ready = 0;
        fi_camp_shape_grid_axis_report(fi_camp_shape_grid_axis_count - 1u);
        return 1;
    }
#endif
    if (eq(args[0], "FI_CAMP_PLAN") || eq(args[0], "FI_CAMP_PWM_PLAN")
#if defined(BOARD_A_FI_US_DEV)
        || eq(args[0], "FI_CAMP_PWM_PLAN_US")
#endif
    )
    {
        int accepted;
#if defined(BOARD_A_FI_US_DEV)
        int us_plan = eq(args[0], "FI_CAMP_PWM_PLAN_US");
#endif

        if (count != 8 || fi_camp_running())
        {
            err("FI_CAMP_ARGUMENT");
            return 1;
        }
        for (index = 1; index < 8; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_ARGUMENT");
                return 1;
            }
        }
#if defined(BOARD_A_FI_US_DEV)
        if (us_plan)
        {
            accepted = fi_us_campaign_plan_from_values(values, &fi_camp_base);
        }
        else
#endif
        {
            accepted = eq(args[0], "FI_CAMP_PWM_PLAN") ? fi_pwm_pulse_plan(values, &fi_camp_base)
                                                       : fi_dac_pulse_plan(values, &fi_camp_base);
        }
        if (!accepted)
            err("FI_CAMP_PLAN");
        else
        {
#if defined(BOARD_A_FI_US_DEV)
            fi_camp_us_mode = us_plan;
            fi_camp_us_match_valid = 0;
#endif
#if defined(BOARD_A_FI_SHAPE_DEV)
            fi_camp_shape_staged = 0;
            fi_camp_shape_mode = 0;
            fi_camp_shape_event_count = 0u;
            memset(&fi_camp_shape_spec, 0, sizeof fi_camp_shape_spec);
            fi_camp_shape_grid_axis_count = 0u;
            fi_camp_shape_grid_anchor_mask = 0u;
            fi_camp_shape_grid_mode = 0;
            fi_camp_shape_grid_active_valid = 0;
#endif
            if (fi_camp_response_enabled)
            {
                memset(&fi_camp_predicate, 0, sizeof fi_camp_predicate);
                fi_camp_predicate_set = 0;
            }
            fi_camp_response_reset();
            fi_camp_base_set = 1;
            fi_camp_axis_count = 0u;
            fi_camp_ready = 0;
            fi_camp_ram_only = 0;
            fi_camp_trigger_enabled = 0;
            fi_camp_trigger_wait = 0;
            fi_camp_trigger_cooldown = 0;
            fi_camp_trigger_stop_capture();
            memset(&fi_camp_pwm_pattern, 0, sizeof fi_camp_pwm_pattern);
            fi_camp_pwm_pattern_steps = 0u;
            memset(&fi_camp_rule_state, 0, sizeof fi_camp_rule_state);
            fi_camp_rule_node_mask = 0u;
            fi_camp_rule_stage_mask = 0u;
#if defined(BOARD_A_FI_US_DEV)
            if (us_plan)
                fi_camp_us_plan_report();
            else
#endif
                fi_camp_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_POINT"))
    {
        uint32_t point;

        if (count != 3 || fi_camp_running() || !fi_camp_base_set ||
#if defined(BOARD_A_FI_US_DEV)
            fi_camp_us_mode ||
#endif
            fi_camp_base.point_count >= FI_MAX_POINTS || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || values[0] < 1 || values[0] > 3999 ||
            (uint32_t)values[0] >= fi_camp_base.period_ns / 1000000u ||
            (uint32_t)values[0] <=
                fi_camp_base.points[fi_camp_base.point_count - 1u].at_ns / 1000000u ||
            values[1] < -4093 || values[1] > 4093)
        {
            err("FI_CAMP_POINT");
            return 1;
        }
        point = fi_camp_base.point_count;
        fi_camp_base.points[point].at_ns = (uint32_t)values[0] * 1000000u;
        fi_camp_base.points[point].delta = values[1];
        fi_camp_base.point_count++;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
#if defined(BOARD_A_FI_US_DEV)
    if (eq(args[0], "FI_CAMP_OFFSET_US"))
    {
        if (count != 2 || fi_camp_running() || !fi_camp_base_set || !fi_camp_us_mode ||
#if defined(BOARD_A_FI_SHAPE_DEV)
            fi_camp_shape_mode ||
#endif
            !to_int(args[1], &values[0]) || values[0] < -58000 || values[0] > 58000)
            err("FI_CAMP_OFFSET_US");
        else
        {
            fi_camp_base.offset_ns = values[0] * 1000;
            fi_camp_ready = 0;
            fi_camp_us_plan_report();
        }
        return 1;
    }
#endif
    if (eq(args[0], "FI_CAMP_OFFSET"))
    {
        if (count != 2 || fi_camp_running() || !fi_camp_base_set || !to_int(args[1], &values[0]) ||
#if defined(BOARD_A_FI_US_DEV)
            fi_camp_us_mode ||
#endif
            values[0] < 0 || values[0] > 2147)
        {
            err("FI_CAMP_OFFSET");
            return 1;
        }
        fi_camp_base.offset_ns = values[0] * 1000000;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_AXIS"))
    {
        struct fi_sweep_axis axis;
        int64_t scale = 1;
        int32_t minimum = 0;
        int32_t maximum = 0;

        if (count != 5 || fi_camp_running() || !fi_camp_base_set ||
#if defined(BOARD_A_FI_SHAPE_DEV)
            fi_camp_shape_grid_axis_count != 0u ||
#endif
            fi_camp_axis_count >= FI_SWEEP_MAX_AXES || !to_int(args[2], &values[0]) ||
            !to_int(args[3], &values[1]) || !to_int(args[4], &values[2]))
        {
            err("FI_CAMP_AXIS");
            return 1;
        }
#if defined(BOARD_A_FI_US_DEV)
        /* Time axes in this first microsecond binding require a typed
           microsecond command. Reject the millisecond names rather than
           silently scaling them by one thousand. */
        if (fi_camp_us_mode && (eq(args[1], "delay_ms") || eq(args[1], "offset_ms") ||
                                eq(args[1], "width_ms") || eq(args[1], "interval_ms")
#if defined(BOARD_A_FI_SHAPE_DEV)
                                || (fi_camp_shape_mode && eq(args[1], "gap_us"))
#endif
                                    ))
        {
            err("FI_CAMP_AXIS_UNIT");
            return 1;
        }
#endif
        memset(&axis, 0, sizeof axis);
        if ((fi_camp_base.mode == FI_MODE_DAC_CONTROL && eq(args[1], "baseline_mv")) ||
            (fi_camp_base.mode == FI_MODE_PWM_DUTY && eq(args[1], "baseline_code")))
        {
            axis.field = FI_SWEEP_BASELINE;
            minimum = fi_camp_base.mode == FI_MODE_DAC_CONTROL ? 200 : 1;
            maximum = fi_camp_base.mode == FI_MODE_DAC_CONTROL ? 3400 : 4094;
        }
        else if ((fi_camp_base.mode == FI_MODE_DAC_CONTROL && eq(args[1], "delta_mv")) ||
                 (fi_camp_base.mode == FI_MODE_PWM_DUTY && eq(args[1], "delta_code")))
        {
            axis.field = FI_SWEEP_POINT_DELTA;
            maximum = 4093;
            minimum = -maximum;
        }
        else if (eq(args[1], "delay_ms"))
        {
            axis.field = FI_SWEEP_DELAY_NS;
            maximum = 4000;
        }
#if defined(BOARD_A_FI_US_DEV)
        else if (fi_camp_us_mode && eq(args[1], "delay_us"))
        {
            axis.field = FI_SWEEP_DELAY_NS;
            maximum = 58000;
        }
#endif
        else if (eq(args[1], "offset_ms"))
        {
            axis.field = FI_SWEEP_OFFSET_NS;
            maximum = 2147;
        }
#if defined(BOARD_A_FI_US_DEV)
        else if (fi_camp_us_mode && eq(args[1], "offset_us"))
        {
            axis.field = FI_SWEEP_OFFSET_NS;
            minimum = -58000;
            maximum = 58000;
        }
#endif
        else if (eq(args[1], "width_ms"))
        {
            axis.field = FI_SWEEP_PERIOD_NS;
            minimum = 1;
            maximum = 4000;
        }
#if defined(BOARD_A_FI_US_DEV)
        else if (fi_camp_us_mode && eq(args[1], "width_us"))
        {
            axis.field = FI_SWEEP_PERIOD_NS;
            minimum = 20;
            maximum = 10000;
        }
#endif
        else if (eq(args[1], "interval_ms"))
        {
            axis.field = FI_SWEEP_INTERVAL_NS;
            maximum = 4000;
        }
#if defined(BOARD_A_FI_US_DEV)
        else if ((fi_camp_us_mode && eq(args[1], "gap_us"))
#if defined(BOARD_A_FI_SHAPE_DEV)
                 || (fi_camp_shape_mode && eq(args[1], "burst_interval_us"))
#endif
        )
        {
            axis.field = FI_SWEEP_INTERVAL_NS;
            maximum = 10000;
        }
#endif
        else if (eq(args[1], "count")
#if defined(BOARD_A_FI_SHAPE_DEV)
                 || (fi_camp_shape_mode && eq(args[1], "burst_count"))
#endif
        )
        {
            axis.field = FI_SWEEP_COUNT;
            minimum = 1;
#if defined(BOARD_A_FI_SHAPE_DEV)
            maximum = fi_camp_shape_mode ? (int32_t)FI_SHAPE_MAX_BURSTS : 64;
#else
            maximum = 64;
#endif
        }
        else if (eq(args[1], "lease_ms"))
        {
            axis.field = FI_SWEEP_LEASE_NS;
            minimum = 100;
#if defined(BOARD_A_FI_US_DEV)
            maximum = fi_camp_us_mode ? 1000 : 4000;
#else
            maximum = 4000;
#endif
        }
        else
        {
            err("FI_CAMP_AXIS");
            return 1;
        }
        if (axis.field == FI_SWEEP_DELAY_NS || axis.field == FI_SWEEP_OFFSET_NS ||
            axis.field == FI_SWEEP_PERIOD_NS || axis.field == FI_SWEEP_INTERVAL_NS ||
            axis.field == FI_SWEEP_LEASE_NS)
            scale = 1000000;
#if defined(BOARD_A_FI_US_DEV)
        if (fi_camp_us_mode && axis.field != FI_SWEEP_LEASE_NS &&
            (axis.field == FI_SWEEP_DELAY_NS || axis.field == FI_SWEEP_OFFSET_NS ||
             axis.field == FI_SWEEP_PERIOD_NS || axis.field == FI_SWEEP_INTERVAL_NS))
            scale = 1000;
#endif
        if (!fi_camp_axis_values(&axis, values[0], values[1], values[2], minimum, maximum, scale) ||
#if defined(BOARD_A_FI_SHAPE_DEV)
            (fi_camp_shape_mode && !fi_shape_campaign_axis_supported(&fi_camp_shape_spec, &axis)) ||
#endif
            !fi_camp_axis_can_append(&axis))
        {
            err("FI_CAMP_AXIS");
            return 1;
        }
        fi_camp_axes[fi_camp_axis_count] = axis;
        fi_camp_axis_count++;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_AXIS_POINT"))
    {
        struct fi_sweep_axis axis;
        int64_t scale = 1;
        int32_t minimum = 0;
        int32_t maximum = 0;

        if (count != 6 || fi_camp_running() || !fi_camp_base_set ||
#if defined(BOARD_A_FI_SHAPE_DEV)
            fi_camp_shape_grid_axis_count != 0u ||
#endif
#if defined(BOARD_A_FI_US_DEV)
            fi_camp_us_mode ||
#endif
            fi_camp_axis_count >= FI_SWEEP_MAX_AXES || !to_int(args[1], &values[0]) ||
            !to_int(args[3], &values[1]) || !to_int(args[4], &values[2]) ||
            !to_int(args[5], &values[3]) || values[0] < 0 ||
            (uint32_t)values[0] >= fi_camp_base.point_count)
        {
            err("FI_CAMP_AXIS_POINT");
            return 1;
        }
        memset(&axis, 0, sizeof axis);
        axis.point_index = (uint32_t)values[0];
        if ((fi_camp_base.mode == FI_MODE_PWM_DUTY && eq(args[2], "delta_code")) ||
            (fi_camp_base.mode == FI_MODE_DAC_CONTROL && eq(args[2], "delta_mv")))
        {
            axis.field = FI_SWEEP_POINT_DELTA;
            maximum = 4093;
            minimum = -maximum;
        }
        else if (eq(args[2], "at_ms") && values[0] > 0)
        {
            axis.field = FI_SWEEP_POINT_AT_NS;
            minimum = 1;
            maximum = 3999;
            scale = 1000000;
        }
        else
        {
            err("FI_CAMP_AXIS_POINT");
            return 1;
        }
        if (!fi_camp_axis_values(&axis, values[1], values[2], values[3], minimum, maximum, scale) ||
            !fi_camp_axis_can_append(&axis))
        {
            err("FI_CAMP_AXIS_POINT");
            return 1;
        }
        fi_camp_axes[fi_camp_axis_count] = axis;
        fi_camp_axis_count++;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RULE_BEGIN"))
    {
        if (count != 4 || fi_camp_running() || !fi_camp_base_set || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || !to_int(args[3], &values[2]) || values[0] < 1 ||
            values[0] > (int32_t)FI_TRIGGER_RULE_MAX_NODES || values[1] < 1 ||
            values[1] > (int32_t)FI_TRIGGER_RULE_MAX_STAGES || values[2] < 1 || values[2] > 5000)
        {
            err("FI_CAMP_RULE_BEGIN");
            return 1;
        }
        memset(&fi_camp_rule_state, 0, sizeof fi_camp_rule_state);
        fi_camp_rule_state.spec.node_count = (uint32_t)values[0];
        fi_camp_rule_state.spec.stage_count = (uint32_t)values[1];
        fi_camp_rule_node_mask = 0u;
        fi_camp_rule_stage_mask = 0u;
        fi_camp_base.trigger = FI_TRIGGER_RULE;
        fi_camp_trigger_timeout_ms = (uint32_t)values[2];
        fi_camp_trigger_enabled = 1;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RULE_NODE"))
    {
        struct fi_trigger_rule_node node;
        uint32_t rule_index;

        if (count != 8 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_RULE)
        {
            err("FI_CAMP_RULE_NODE");
            return 1;
        }
        for (index = 1; index < 8; ++index)
        {
            if (!to_int(args[index], &values[index - 1]) || values[index - 1] < 0)
            {
                err("FI_CAMP_RULE_NODE");
                return 1;
            }
        }
        if ((uint32_t)values[0] >= fi_camp_rule_state.spec.node_count)
        {
            err("FI_CAMP_RULE_NODE");
            return 1;
        }
        rule_index = (uint32_t)values[0];
        memset(&node, 0, sizeof node);
        node.kind = (uint32_t)values[1];
        node.lower = (uint32_t)values[2];
        node.upper = (uint32_t)values[3];
        node.auxiliary_lower = (uint32_t)values[4];
        node.auxiliary_upper = (uint32_t)values[5];
        node.max_age_ticks = (uint32_t)values[6];
        if (!fi_camp_rule_node_allowed(&node))
        {
            err("FI_CAMP_RULE_NODE");
            return 1;
        }
        fi_camp_rule_state.spec.nodes[rule_index] = node;
        fi_camp_rule_node_mask |= 1u << rule_index;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RULE_STAGE"))
    {
        struct fi_trigger_rule_stage stage;
        uint32_t rule_index;

        if (count != 6 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_RULE)
        {
            err("FI_CAMP_RULE_STAGE");
            return 1;
        }
        for (index = 1; index < 6; ++index)
        {
            if (!to_int(args[index], &values[index - 1]) || values[index - 1] < 0)
            {
                err("FI_CAMP_RULE_STAGE");
                return 1;
            }
        }
        if ((uint32_t)values[0] >= fi_camp_rule_state.spec.stage_count ||
            (uint32_t)values[1] >= fi_camp_rule_state.spec.node_count || values[2] < 1 ||
            (uint32_t)values[2] > fi_camp_rule_state.spec.node_count - (uint32_t)values[1] ||
            values[3] > values[4] || values[4] > 5000)
        {
            err("FI_CAMP_RULE_STAGE");
            return 1;
        }
        rule_index = (uint32_t)values[0];
        stage.first_node = (uint32_t)values[1];
        stage.node_count = (uint32_t)values[2];
        stage.minimum_delay_ticks = (uint32_t)values[3];
        stage.maximum_delay_ticks = (uint32_t)values[4];
        fi_camp_rule_state.spec.stages[rule_index] = stage;
        fi_camp_rule_stage_mask |= 1u << rule_index;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_TRIG_SENSE"))
    {
        if (count != 4 || fi_camp_running() || !fi_camp_base_set || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || !to_int(args[3], &values[2]) || values[0] < 0 ||
            values[1] < values[0] || values[1] > 7200 || values[2] < 1 || values[2] > 5000)
            err("FI_CAMP_TRIG_SENSE");
        else
        {
            fi_camp_base.trigger = FI_TRIGGER_SENSE_THRESHOLD;
            fi_camp_trigger_min_mv = (uint32_t)values[0];
            fi_camp_trigger_max_mv = (uint32_t)values[1];
            fi_camp_trigger_timeout_ms = (uint32_t)values[2];
            fi_camp_trigger_enabled = 1;
            fi_camp_ready = 0;
            fi_camp_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_TRIG_PWM_HIGH"))
    {
        if (count != 4 || fi_camp_running() || !fi_camp_base_set || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || !to_int(args[3], &values[2]) || values[0] < 1 ||
            values[1] < values[0] || values[1] > 2046 || values[2] < 1 || values[2] > 5000)
            err("FI_CAMP_TRIG_PWM_HIGH");
        else
        {
            fi_camp_base.trigger = FI_TRIGGER_PWM_EDGE;
            fi_camp_trigger_min_hi = (uint32_t)values[0];
            fi_camp_trigger_max_hi = (uint32_t)values[1];
            fi_camp_trigger_timeout_ms = (uint32_t)values[2];
            fi_camp_trigger_enabled = 1;
            fi_camp_ready = 0;
            fi_camp_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_TRIG_PWM_PATTERN"))
    {
        if (count != 3 || fi_camp_running() || !fi_camp_base_set || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || values[0] < 1 ||
            values[0] > (int32_t)FI_PWM_SEQUENCE_MAX_STEPS || values[1] < 1 || values[1] > 5000)
            err("FI_CAMP_TRIG_PWM_PATTERN");
        else
        {
            memset(&fi_camp_pwm_pattern, 0, sizeof fi_camp_pwm_pattern);
            fi_camp_pwm_pattern.count = (uint32_t)values[0];
            fi_camp_pwm_pattern_steps = 0u;
            fi_camp_base.trigger = FI_TRIGGER_PATTERN;
            fi_camp_trigger_timeout_ms = (uint32_t)values[1];
            fi_camp_trigger_enabled = 1;
            fi_camp_ready = 0;
            fi_camp_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_TRIG_PWM_STEP"))
    {
        uint32_t step;

        if (count != 4 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_PATTERN || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || !to_int(args[3], &values[2]) || values[0] < 0 ||
            (uint32_t)values[0] >= fi_camp_pwm_pattern.count || values[1] < 1 ||
            values[2] < values[1] || values[2] > 2046)
        {
            err("FI_CAMP_TRIG_PWM_STEP");
            return 1;
        }
        step = (uint32_t)values[0];
        if (fi_camp_pwm_pattern.steps[step].maximum_period_ticks != 0u &&
            (uint32_t)values[1] >= fi_camp_pwm_pattern.steps[step].maximum_period_ticks)
        {
            err("FI_CAMP_TRIG_PWM_STEP");
            return 1;
        }
        fi_camp_pwm_pattern.steps[step].minimum_ticks = (uint32_t)values[1];
        fi_camp_pwm_pattern.steps[step].maximum_ticks = (uint32_t)values[2];
        fi_camp_pwm_pattern_steps |= 1u << step;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_TRIG_PWM_PERIOD_STEP"))
    {
        uint32_t step;

        if (count != 4 || fi_camp_running() || !fi_camp_base_set ||
            fi_camp_base.trigger != FI_TRIGGER_PATTERN || !to_int(args[1], &values[0]) ||
            !to_int(args[2], &values[1]) || !to_int(args[3], &values[2]) || values[0] < 0 ||
            (uint32_t)values[0] >= fi_camp_pwm_pattern.count || values[1] < 8 ||
            values[2] < values[1] || values[2] > 2046 ||
            (fi_camp_pwm_pattern_steps & (1u << (uint32_t)values[0])) == 0u)
        {
            err("FI_CAMP_TRIG_PWM_PERIOD_STEP");
            return 1;
        }
        step = (uint32_t)values[0];
        if (fi_camp_pwm_pattern.steps[step].minimum_ticks >= (uint32_t)values[2])
        {
            err("FI_CAMP_TRIG_PWM_PERIOD_STEP");
            return 1;
        }
        fi_camp_pwm_pattern.steps[step].minimum_period_ticks = (uint32_t)values[1];
        fi_camp_pwm_pattern.steps[step].maximum_period_ticks = (uint32_t)values[2];
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RESPONSE_BEGIN"))
    {
        if (count != 7 || fi_camp_running() || !fi_camp_base_set)
        {
            err("FI_CAMP_RESPONSE_BEGIN");
            return 1;
        }
        for (index = 1; index < count; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_RESPONSE_BEGIN");
                return 1;
            }
        }
        if (values[0] < 1 || values[0] > (int32_t)FI_RESPONSE_MAX_NODES || values[1] < 0 ||
            values[2] < values[1] || values[3] < 1 || values[3] > 5000 || values[2] >= values[3] ||
            values[4] < 0 || values[4] > 10000 || values[5] < values[3] || values[5] > 5000)
        {
            err("FI_CAMP_RESPONSE_BEGIN");
            return 1;
        }
        fi_camp_response_reset();
        fi_camp_response_state.spec.node_count = (uint32_t)values[0];
        fi_camp_response_state.spec.window_start_ms = (uint32_t)values[1];
        fi_camp_response_state.spec.window_end_ms = (uint32_t)values[2];
        fi_camp_response_state.spec.timeout_ms = (uint32_t)values[3];
        fi_camp_options.cooldown_ms = (uint32_t)values[4];
        fi_camp_options.trigger_timeout_ms = (uint32_t)values[5];
        memset(&fi_camp_predicate, 0, sizeof fi_camp_predicate);
        fi_camp_predicate.kind = FI_OBS_RESPONSE_RULE;
        fi_camp_predicate.mask = FI_RESPONSE_RESULT_MATCH_BIT;
        fi_camp_predicate.expected = (int32_t)FI_RESPONSE_RESULT_MATCH_BIT;
        fi_camp_predicate_set = 1;
        fi_camp_response_enabled = 1;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RESPONSE_NODE"))
    {
        struct fi_response_node node;
        uint32_t response_index;

        if (count != 7 || fi_camp_running() || !fi_camp_base_set || !fi_camp_response_enabled)
        {
            err("FI_CAMP_RESPONSE_NODE");
            return 1;
        }
        for (index = 1; index < count; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_RESPONSE_NODE");
                return 1;
            }
        }
        if (values[0] < 0 || (uint32_t)values[0] >= fi_camp_response_state.spec.node_count ||
            values[1] < 1 || values[1] > (int32_t)FI_RESPONSE_NOT || values[4] < 0 || values[5] < 0)
        {
            err("FI_CAMP_RESPONSE_NODE");
            return 1;
        }
        response_index = (uint32_t)values[0];
        node.kind = (uint32_t)values[1];
        node.lower = values[2];
        node.upper = values[3];
        node.run_length = (uint32_t)values[4];
        node.maximum_gap_ms = (uint32_t)values[5];
        if (node.kind == FI_RESPONSE_PA10_LEVEL ||
            !fi_response_rules_node_valid(&node, fi_camp_response_state.spec.timeout_ms))
        {
            err("FI_CAMP_RESPONSE_NODE");
            return 1;
        }
        fi_camp_response_state.spec.nodes[response_index] = node;
        fi_camp_response_node_mask |= 1u << response_index;
        fi_camp_ready = 0;
        fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_PRED") || eq(args[0], "FI_CAMP_PRED_MODE"))
    {
        int with_mode = eq(args[0], "FI_CAMP_PRED_MODE");
        int first = with_mode ? 1 : 0;

        if (count != (with_mode ? 6 : 5) || fi_camp_running() || fi_camp_response_enabled
#if defined(BOARD_A_FI_US_DEV)
            || fi_camp_us_mode
#endif
        )
        {
            err("FI_CAMP_ARGUMENT");
            return 1;
        }
        for (index = 1; index < count; ++index)
        {
            if (!to_int(args[index], &values[index - 1]))
            {
                err("FI_CAMP_ARGUMENT");
                return 1;
            }
        }
        if ((with_mode &&
             (values[0] < (int32_t)FI_ANALOG_INSIDE || values[0] > (int32_t)FI_ANALOG_AT_MOST)) ||
            values[first] < 0 || values[first + 1] < values[first] || values[first + 1] > 7200 ||
            values[first + 2] < 0 || values[first + 2] > 10000 || values[first + 3] < 1 ||
            values[first + 3] > 5000)
            err("FI_CAMP_PRED");
        else
        {
            memset(&fi_camp_predicate, 0, sizeof fi_camp_predicate);
            fi_camp_predicate.kind = FI_OBS_ANALOG_RANGE;
            fi_camp_predicate.mask = with_mode ? (uint32_t)values[0] : 0u;
            fi_camp_predicate.minimum = values[first];
            fi_camp_predicate.maximum = values[first + 1];
            fi_camp_options.cooldown_ms = (uint32_t)values[first + 2];
            fi_camp_options.trigger_timeout_ms = (uint32_t)values[first + 3];
            fi_camp_predicate_set = 1;
            fi_camp_ready = 0;
            fi_camp_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_CAMP_COMMIT") && count == 1)
    {
        if (!fi_camp_commit(0))
            err("FI_CAMP_COMMIT");
        else
            fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_COMMIT_RAM_UNWIRED"))
    {
        if (count != 2 || !eq(args[1], "1") || !fi_camp_commit(1))
            err("FI_CAMP_COMMIT_RAM");
        else
            fi_camp_report();
        return 1;
    }
    if (eq(args[0], "FI_CAMP_RUN") || eq(args[0], "FI_CAMP_RUN_UNWIRED") ||
        eq(args[0], "FI_CAMP_RUN_RAM_UNWIRED"))
    {
        int ram_only = eq(args[0], "FI_CAMP_RUN_RAM_UNWIRED");
        int unwired = ram_only || eq(args[0], "FI_CAMP_RUN_UNWIRED");

        if (count != (unwired ? 2 : 1) || (unwired && !eq(args[1], "1")) || !fi_camp_ready ||
            fi_camp.state != FI_CAMPAIGN_IDLE || !fi_camp_start_allowed(unwired) ||
            !fi_camp_commit(ram_only))
            err("FI_CAMP_GUARD");
        else
        {
            fi_camp_unwired = unwired;
            if (ram_only)
                fi_ram_log_volatile = 1;
            if (!fi_camp_log_config(unwired) ||
                (ram_only && fi_ram_storage.used != fi_camp_options.initial_sequence))
            {
                if (ram_only)
                {
                    if (fi_ram_record_store_truncate(&fi_ram_storage, 0u) &&
                        fi_ram_storage.used == 0u && fi_ram_storage.next_sequence == 0u)
                        fi_ram_log_volatile = 0;
                }
                fi_camp_ready = 0;
                err("FI_CAMP_LOG");
            }
            else
            {
                fi_dac_pulse_events = 0u;
                fi_pwm_pulse.events = 0u;
                fi_pwm_pulse.error = 0u;
                if (fi_campaign_begin(&fi_camp, now_ms) != FI_CAMPAIGN_OK)
                {
                    if (ram_only)
                    {
                        if (fi_ram_record_store_truncate(&fi_ram_storage, 0u) &&
                            fi_ram_storage.used == 0u && fi_ram_storage.next_sequence == 0u)
                            fi_ram_log_volatile = 0;
                    }
                    fi_camp_ready = 0;
                    err("FI_CAMP_START");
                }
                else
                {
                    fi_camp_trigger_arm(0u);
                    fi_camp_report();
                }
            }
        }
        return 1;
    }
    return 0;
}

#if defined(BOARD_A_FI_PERIOD_DMA)
#define FI_PERIOD_MAX_BURST_COUNTS 43520000u

static void fi_period_report(void)
{
    uint32_t periods;
    uint32_t transfers;

    if (fi_period_active && fi_period_dev.result != FI_STM32_HRTIM_DMA_RUNNING)
        disarm(fi_period_dev.result == FI_STM32_HRTIM_DMA_COMPLETE ? C_CMD : C_SYS);
    periods = fi_period_ready || fi_period_active ? fi_period_dma.final_period : 0u;
    transfers = fi_period_ready || fi_period_active ? fi_period_dma.transfer_count : 0u;
    ok();
    kvs("mode", "hrtim_dma_unwired_dev");
    kv("active", fi_period_active);
    kv("ready", fi_period_ready);
#if defined(BOARD_A_FI_PERIOD_DMA_ALLOW_RUN) && (BOARD_A_FI_PERIOD_DMA_ALLOW_RUN == 1)
    kv("run_available", 1);
#else
    kv("run_available", 0);
#endif
    kvu("steps", fi_period_plan.step_count);
    kvu("periods", periods);
    kvu("transfer", transfers);
    kvu("prepare_cycles", fi_period_prepare_cycles);
    kvu("result", (uint32_t)fi_period_dev.result);
    kv("armed", armed);
    kv("out", pwm.out);
    kv("unwired", managed_unwired);
    done();
}

static int fi_period_command(char **args, int count)
{
    int32_t values[6];
    uint32_t index;
    uint32_t required;
    uint32_t staged;
    uint32_t i;
    uint32_t started_cycles;

    if (eq(args[0], "FI_PERIOD?"))
    {
        if (count != 1)
            err("FI_PERIOD_ARGUMENT");
        else
            fi_period_report();
        return 1;
    }
    if (eq(args[0], "FI_PERIOD_CANCEL"))
    {
        if (count != 1 || !fi_period_active)
            err("FI_PERIOD_NOT_RUNNING");
        else
        {
            disarm(C_CMD);
            fi_period_report();
        }
        return 1;
    }
    if (eq(args[0], "FI_PERIOD_BEGIN"))
    {
        if (count != 7 || !fi_diag_idle_safe())
        {
            err("FI_PERIOD_BEGIN_GUARD");
            return 1;
        }
        for (i = 0u; i < 6u; ++i)
            if (!to_int(args[i + 1u], &values[i]))
            {
                err("FI_PERIOD_ARGUMENT");
                return 1;
            }
        if (values[0] < 1 || values[0] > 4094 || values[1] != values[0] || values[2] < 3 ||
            values[2] > 1026 || values[3] < 1 || values[3] > 32 || values[4] < 1 ||
            values[4] > 4094 || values[5] < values[4] || values[5] > 4094 ||
            pwm.per < FI_STM32_HRTIM_DMA_MIN_PER || (uint32_t)values[0] < (uint32_t)values[4] ||
            (uint32_t)values[0] > (uint32_t)values[5] ||
            (uint32_t)values[1] < (uint32_t)values[4] || (uint32_t)values[1] > (uint32_t)values[5])
        {
            err("FI_PERIOD_RANGE");
            return 1;
        }
        memset(&fi_period_plan, 0, sizeof fi_period_plan);
        memset(&fi_period_sequence, 0, sizeof fi_period_sequence);
        memset(&fi_period_dma, 0, sizeof fi_period_dma);
        fi_period_plan.carrier_period = pwm.per;
        fi_period_plan.compare_limit_low = pwm.lim_lo;
        fi_period_plan.compare_limit_high = pwm.lim_hi;
        fi_period_plan.background_code = (uint32_t)values[0];
        fi_period_plan.post_code = (uint32_t)values[1];
        fi_period_plan.lease_periods = (uint32_t)values[2];
        fi_period_plan.step_count = (uint32_t)values[3];
        fi_period_plan.minimum_code = (uint32_t)values[4];
        fi_period_plan.maximum_code = (uint32_t)values[5];
        fi_period_step_mask = 0u;
        fi_period_prepare_cycles = 0u;
        fi_period_ready = 0;
        ok();
        kv("ready", 0);
        kvu("steps", fi_period_plan.step_count);
        kvu("period", fi_period_plan.carrier_period);
        done();
        return 1;
    }
    if (eq(args[0], "FI_PERIOD_STEP"))
    {
        if (count != 5 || !fi_diag_idle_safe() || fi_period_plan.step_count == 0u)
        {
            err("FI_PERIOD_STEP_GUARD");
            return 1;
        }
        for (i = 0u; i < 4u; ++i)
            if (!to_int(args[i + 1u], &values[i]))
            {
                err("FI_PERIOD_ARGUMENT");
                return 1;
            }
        if (values[0] < 0 || (uint32_t)values[0] >= fi_period_plan.step_count || values[1] < 0 ||
            values[1] > 1023 || values[2] <= values[1] || values[2] > 1024 || values[3] < 1 ||
            values[3] > 4094)
        {
            err("FI_PERIOD_RANGE");
            return 1;
        }
        index = (uint32_t)values[0];
        fi_period_plan.steps[index].start_period = (uint32_t)values[1];
        fi_period_plan.steps[index].end_period = (uint32_t)values[2];
        fi_period_plan.steps[index].duty_code = (uint32_t)values[3];
        fi_period_step_mask |= 1u << index;
        fi_period_ready = 0;
        fi_period_prepare_cycles = 0u;
        staged = 0u;
        for (i = 0u; i < fi_period_plan.step_count; ++i)
            if ((fi_period_step_mask & (1u << i)) != 0u)
                staged++;
        ok();
        kvu("index", index);
        kvu("staged", staged);
        done();
        return 1;
    }
    if (eq(args[0], "FI_PERIOD_COMMIT"))
    {
        if (count != 1 || !fi_diag_idle_safe() || fi_period_plan.step_count == 0u ||
            pwm.per != fi_period_plan.carrier_period ||
            pwm.lim_lo != fi_period_plan.compare_limit_low ||
            pwm.lim_hi != fi_period_plan.compare_limit_high)
        {
            err("FI_PERIOD_COMMIT_GUARD");
            return 1;
        }
        required =
            fi_period_plan.step_count == 32u ? 0xffffffffu : (1u << fi_period_plan.step_count) - 1u;
        started_cycles = DWT->CYCCNT;
        if (fi_period_step_mask != required ||
            !fi_hrtim_period_sequence_prepare(&fi_period_sequence, &fi_period_plan) ||
            !fi_hrtim_period_dma_compile(&fi_period_dma, &fi_period_sequence) ||
            (uint64_t)fi_period_dma.final_period * fi_period_dma.carrier_period >
                FI_PERIOD_MAX_BURST_COUNTS ||
            !fi_stm32_hrtim_period_dma_prepare(&fi_period_dev, &fi_period_dma))
        {
            fi_period_prepare_cycles = 0u;
            fi_period_ready = 0;
            err("FI_PERIOD_COMMIT_PLAN");
            return 1;
        }
        fi_period_prepare_cycles = DWT->CYCCNT - started_cycles;
        fi_period_ready = 1;
        ok();
        kv("ready", 1);
        kvu("periods", fi_period_dma.final_period);
        kvu("transfer", fi_period_dma.transfer_count);
        kvu("prepare_cycles", fi_period_prepare_cycles);
        done();
        return 1;
    }
    if (!eq(args[0], "FI_PERIOD_RUN_UNWIRED"))
        return 0;
#if !defined(BOARD_A_FI_PERIOD_DMA_ALLOW_RUN) || (BOARD_A_FI_PERIOD_DMA_ALLOW_RUN != 1)
    err("FI_PERIOD_NOT_QUALIFIED");
    return 1;
#else
    if (count != 2 || !eq(args[1], "1") || !fi_period_ready || !fi_diag_idle_safe() ||
        fi_flash_status != (uint32_t)FI_STORE_OK || !prot_state || !pin_read(GPIOA, 10) ||
        pwm.mod != SH_NONE || pwm.slew != 0u || pwm.level != -1 ||
        pwm.per != fi_period_plan.carrier_period ||
        pwm.lim_lo != fi_period_plan.compare_limit_low ||
        pwm.lim_hi != fi_period_plan.compare_limit_high || (TIM3->CR1 & TIM_CR1_CEN) != 0u)
    {
        err("FI_PERIOD_RUN_GUARD");
        return 1;
    }
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
    (void)RCC->AHB1ENR;
    IWDG->KR = 0xCCCCu;
    IWDG->KR = 0x5555u;
    IWDG->PR = 0u;
    IWDG->RLR = 400u;
    while (IWDG->SR != 0u)
    {
    }
    IWDG->KR = 0xAAAAu;
    __disable_irq();
    if (!fi_diag_idle_safe() || !pin_read(GPIOA, 10) ||
        !fi_stm32_hrtim_period_dma_arm(&fi_period_dev, &fi_period_dma, now_ms))
    {
        __enable_irq();
        err("FI_PERIOD_ARM_GUARD");
        return 1;
    }
    fi_period_active = 1;
    fi_period_started_cycles = DWT->CYCCNT;
    fi_period_restore_pending = 1;
    fi_period_ready = 0;
    lease_ms = 100u;
    deadline = now_ms + lease_ms;
    cause = C_NONE;
    armed = 1;
    gpu_last_ms = now_ms;
    pwm.cmp = fi_period_dma.first_compare;
    pwm.now = (int32_t)fi_period_dma.first_compare;
    pwm.out = 1;
    program_owns_output = 1;
    managed_unwired = 1;
    __enable_irq();
    evt(EV_ARM, 1);
    fi_period_report();
    return 1;
#endif
}
#endif

#if defined(BOARD_A_FI_PMBUS)
static int fi_pmbus_command(char **args, int count)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_port port;
    struct fi_pmbus_us_io io;
    enum fi_pmbus_us_plan_result plan_result;
    enum fi_pmbus_board_a_clock_result clock_result;
    enum fi_pmbus_board_a_port_result port_result;

    if (eq(args[0], "FI_PMBUS?"))
    {
        if (count != 1)
            err("FI_PMBUS_ARGUMENT");
        else
        {
            ok();
            kvs("mode", "unwired_preview");
            kvs("pins", "pa15_pb7");
            kv("target_profile", 0);
            kv("bus_open", 0);
            kv("run_available", 0);
            kvu("clock_hz", FI_PMBUS_BOARD_A_CLOCK_HZ);
            done();
        }
        return 1;
    }
    if (eq(args[0], "FI_PMBUS_RUN"))
    {
        err("FI_PMBUS_NO_TARGET_PROFILE");
        return 1;
    }
    if (!eq(args[0], "FI_PMBUS_DRYRUN"))
        return 0;
    if (count != 1 || !fi_diag_idle_safe())
    {
        err("FI_PMBUS_PREVIEW_GUARD");
        return 1;
    }
    /* A synthetic, non-authorizing fixture exercises the installed compiler,
       clock and fail-closed physical port without opening I2C1 or PA15/PB7. */
    memset(&profile, 0, sizeof profile);
    memset(&train, 0, sizeof train);
    memset(&fi_pmbus_preview, 0, sizeof fi_pmbus_preview);
    memset(&clock, 0, sizeof clock);
    memset(&port, 0, sizeof port);
    memset(&io, 0, sizeof io);
    profile.vid.address_7bit = 0x25u;
    profile.vid.minimum_mv = 300u;
    profile.vid.nominal_mv = 600u;
    profile.vid.maximum_mv = 900u;
    profile.vid.maximum_step_mv = 100u;
    profile.vid.maximum_quantization_error_uv = 3125u;
    profile.vid.use_pec = 0u;
    profile.write_worst_us = 40u;
    profile.read_worst_us = 40u;
    profile.trigger_worst_us = 2u;
    profile.maximum_lateness_us = 5u;
    profile.maximum_preflight_age_us = 1000u;
    profile.rail_lag_min_us = 0u;
    profile.rail_lag_max_us = 30u;
    profile.trigger_guard_us = 5u;
    profile.maximum_window_us = 10000u;
    profile.active_lease_us = 10000u;
    profile.restore_deadline_us = 1000u;
    profile.restore_attempts = 2u;
    train.v_dip_mv = 500u;
    train.v_restore_mv = 600u;
    train.t_dip_us = 100;
    train.pulse_width_us = 100u;
    train.pulse_count = 1u;
    train.burst_count = 1u;
    train.final_nominal_gap_us = 50u;
    plan_result = fi_pmbus_board_a_dry_run(&fi_pmbus_preview, &profile, &train);
    fi_pmbus_board_a_clock_stm32_source(&source);
    clock_result = fi_pmbus_board_a_clock_init(&clock, &source);
    if (plan_result != FI_PMBUS_US_PLAN_OK || clock_result != FI_PMBUS_BOARD_A_CLOCK_OK)
    {
        err("FI_PMBUS_PREVIEW_FAILED");
        return 1;
    }
    port_result = fi_pmbus_board_a_port_prepare(&port, NULL, &clock, &fi_pmbus_preview, NULL);
    if (port_result != FI_PMBUS_BOARD_A_PORT_UNQUALIFIED ||
        fi_pmbus_board_a_port_probe_nominal(&port) != FI_PMBUS_BOARD_A_PORT_STATE ||
        fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) != FI_PMBUS_BOARD_A_PORT_STATE)
    {
        err("FI_PMBUS_UNWIRED_GUARD_FAILED");
        return 1;
    }
    ok();
    kvs("mode", "synthetic_only");
    kv("bus_open", 0);
    kv("run_available", 0);
    kvu("events", fi_pmbus_preview.count);
    kvu("first_us", fi_pmbus_preview.events[0].due_us);
    kvu("last_us", fi_pmbus_preview.events[fi_pmbus_preview.count - 1u].due_us);
    kvu("nominal_code", fi_pmbus_preview.nominal_code);
    kv("unwired_refused", 1);
    done();
    return 1;
}
#endif

static int connected_command(char **args, int count)
{
    uint32_t values[9] = {0u};
    struct playback_segment segment = {0};
    int accepted;

    if (fi_diag_command(args, count) ||
#if defined(BOARD_A_FI_PERIOD_DMA)
        fi_period_command(args, count) ||
#endif
#if defined(BOARD_A_FI_PMBUS)
        fi_pmbus_command(args, count) ||
#endif
        connected_clone_sweep_command(args, count) || connected_campaign_command(args, count) ||
        connected_dac_command(args, count))
        return 1;

    if (eq(args[0], "FI_CLONE?") && count == 1)
    {
        connected_clone_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_FOLLOW?"))
    {
        if (count != 1 || !clone_follow_configured)
            err("FI_CLONE_FOLLOW_UNCONFIGURED");
        else
            connected_clone_follow_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_FOLLOW_UNWIRED") || eq(args[0], "FI_CLONE_FOLLOW_EXTEND_UNWIRED"))
    {
        struct fi_follow_envelope envelope;
        int32_t follow_values[7];
        int follow_index;
        int extended;
        int value_count;

        extended = eq(args[0], "FI_CLONE_FOLLOW_EXTEND_UNWIRED");
        value_count = extended ? 7 : 6;
        if (count != (extended ? 9 : 8) || !eq(args[extended ? 8 : 7], "1"))
        {
            err("FI_CLONE_FOLLOW_ARGUMENT");
            return 1;
        }
        for (follow_index = 1; follow_index <= value_count; ++follow_index)
        {
            if (!to_int(args[follow_index], &follow_values[follow_index - 1]))
            {
                err("FI_CLONE_FOLLOW_ARGUMENT");
                return 1;
            }
        }
        if (!extended)
        {
            follow_values[6] = follow_values[5];
            follow_values[5] = 0;
        }
        if (follow_values[0] < 1 || follow_values[0] > 3 || follow_values[1] < 0 ||
            follow_values[2] < 0 || follow_values[3] < 0 || follow_values[4] < 0 ||
            follow_values[5] < 0 || follow_values[6] < 100 || follow_values[6] > 30000)
        {
            err("FI_CLONE_FOLLOW_ARGUMENT");
            return 1;
        }
        envelope.period_min_ticks = (uint32_t)follow_values[1];
        envelope.period_max_ticks = (uint32_t)follow_values[2];
        envelope.high_min_ticks = (uint32_t)follow_values[3];
        envelope.high_max_ticks = (uint32_t)follow_values[4];
        if (!fi_follow_envelope_valid(&envelope) ||
            (extended && !fi_follow_extend_valid(&envelope, (uint32_t)follow_values[5])))
        {
            err("FI_CLONE_FOLLOW_ARGUMENT");
            return 1;
        }
        if (!connected_clone_follow_start((uint32_t)follow_values[0], &envelope,
                                          (uint32_t)follow_values[6], (uint32_t)follow_values[5]))
            err("FI_CLONE_FOLLOW_START");
        else
            connected_clone_follow_report();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_TRAIN?") && count == 1)
    {
        ok();
        kvs("mode", "pwm_in_edge_shift_train");
        kv("prepared", clone_train.prepared);
        kv("active", clone_train.active);
        kv("phase", (int)clone_train.phase);
        kvu("completed", clone_train.completed);
        kvu("count", clone_train.plan.count);
        kvu("total_ms", clone_train.total_ms);
        kvu("log_attempt", clone_train_log_attempt);
        kv("log_pending", clone_train_log_pending);
        kvu("log_terminal_seq", clone_train_log_terminal_seq);
        kvu("log_error", clone_train_log_error);
        kv("armed", armed);
        kv("out", pwm.out);
        done();
        return 1;
    }
    if (eq(args[0], "FI_CLONE_CAPTURE"))
    {
        int32_t duration;
        enum fi_replay_status result;

        if (count != 2 || !to_int(args[1], &duration) || duration < 1 || duration > 3)
        {
            err("FI_CLONE_ARGUMENT");
            return 1;
        }
        result = connected_clone_capture((uint32_t)duration);
        if (result == FI_REPLAY_OK)
            connected_clone_report();
        else
        {
            err("FI_CLONE_CAPTURE");
        }
        return 1;
    }
    if (eq(args[0], "FI_CLONE_TRAIN_UNWIRED"))
    {
        int32_t duration, delta, delay, width, interval, count_value, requested_lease;
        struct fi_clone_train_plan plan;
        enum connected_train_start_status start_status;

        if (count != 9 || !eq(args[8], "1") || !to_int(args[1], &duration) ||
            !to_int(args[2], &delta) || !to_int(args[3], &delay) || !to_int(args[4], &width) ||
            !to_int(args[5], &interval) || !to_int(args[6], &count_value) ||
            !to_int(args[7], &requested_lease) || duration < 1 || duration > 3 || delay < 0 ||
            width < 0 || interval < 0 || count_value < 0 || requested_lease < 0)
        {
            err("FI_CLONE_TRAIN_ARGUMENT");
            return 1;
        }
        plan.delta_counts = delta;
        plan.delay_ms = (uint32_t)delay;
        plan.width_ms = (uint32_t)width;
        plan.interval_ms = (uint32_t)interval;
        plan.count = (uint32_t)count_value;
        plan.lease_ms = (uint32_t)requested_lease;
        start_status = connected_clone_train_start_plan((uint32_t)duration, &plan);
        if (start_status == CONNECTED_TRAIN_START_OK)
        {
            ok();
            kvs("mode", "pwm_in_edge_shift_train");
            kvu("per", clone_period);
            kvu("timeout_per", pwm.per);
            kvu("captured_cmp", clone_compare);
            kv("delta_counts", delta);
            kvu("shift_cmp", clone_train_compare);
            kvu("delay_ms", plan.delay_ms);
            kvu("width_ms", plan.width_ms);
            kvu("interval_ms", plan.interval_ms);
            kvu("count", plan.count);
            kvu("lease_ms", plan.lease_ms);
            kvu("samples", clone_samples);
            kvu("log_attempt", clone_train_log_attempt);
            kv("armed", armed);
            kv("out", pwm.out);
            kv("unwired", managed_unwired);
            done();
        }
        else if (start_status == CONNECTED_TRAIN_START_ARGUMENT)
            err("FI_CLONE_TRAIN_ARGUMENT");
        else if (start_status == CONNECTED_TRAIN_START_CAPTURE)
            err("FI_CLONE_TRAIN_CAPTURE");
        else if (start_status == CONNECTED_TRAIN_START_RANGE)
            err("FI_CLONE_TRAIN_RANGE");
        else if (start_status == CONNECTED_TRAIN_START_LOG)
            err("FI_CLONE_TRAIN_LOG");
        else
            err("FI_CLONE_TRAIN_GUARD");
        return 1;
    }
    if (eq(args[0], "FI_CLONE_RUN") || eq(args[0], "FI_CLONE_RUN_UNWIRED") ||
        eq(args[0], "FI_CLONE_SYNC_UNWIRED") || eq(args[0], "FI_CLONE_SHIFT_UNWIRED"))
    {
        int sync = eq(args[0], "FI_CLONE_SYNC_UNWIRED");
        int shift = eq(args[0], "FI_CLONE_SHIFT_UNWIRED");
        int unwired = eq(args[0], "FI_CLONE_RUN_UNWIRED") || sync || shift;
        int sync_mode = sync ? 1 : (shift ? 2 : 0);
        int32_t duration;
        int32_t delta;
        int32_t requested_lease;
        int64_t compare;
        struct connected_start_guard guard;
        enum fi_replay_status result;

        if (count != (unwired ? 5 : 4) || (unwired && !eq(args[4], "1")) ||
            !to_int(args[1], &duration) || !to_int(args[2], &delta) ||
            !to_int(args[3], &requested_lease) || duration < 1 || duration > 3 ||
            requested_lease < 100 || requested_lease > 30000 || (sync && delta != 0) ||
            (shift && (delta > -96 && delta < 96)))
        {
            err("FI_CLONE_ARGUMENT");
            return 1;
        }
        guard = connected_guard();
        if (!(unwired ? connected_unwired_start_allowed(&guard)
                      : connected_start_allowed(&guard, 0)) ||
            !connected_lease_fits_new((uint32_t)requested_lease, 0u))
        {
            err("FI_CLONE_GUARD");
            return 1;
        }
        result = connected_clone_capture((uint32_t)duration);
        if (result != FI_REPLAY_OK)
        {
            err("FI_CLONE_CAPTURE");
            return 1;
        }
        if (shift)
        {
            int64_t magnitude = delta < 0 ? -(int64_t)delta : (int64_t)delta;
            if ((delta > 0 && magnitude > (int64_t)(clone_period - clone_compare - 96u)) ||
                (delta < 0 && magnitude > (int64_t)(clone_compare - 96u)))
            {
                err("FI_CLONE_RANGE");
                return 1;
            }
            compare = delta > 0 ? magnitude : (int64_t)clone_period - magnitude;
            sync_mode = delta > 0 ? 3 : 2;
        }
        else
            compare = (int64_t)clone_compare + delta;
        if (compare < 96 || compare > (int64_t)(clone_period - 96u) ||
            ((sync || shift) && clone_period > 32751u) || compare < (int64_t)pwm.lim_lo ||
            compare > (int64_t)pwm.lim_hi)
        {
            err("FI_CLONE_RANGE");
            return 1;
        }
        __disable_irq();
        guard = connected_guard();
        accepted = (unwired ? connected_unwired_start_allowed(&guard)
                            : connected_start_allowed(&guard, 0)) &&
                   connected_lease_fits_new((uint32_t)requested_lease, 0u);
        if (accepted)
        {
            if (sync || shift)
            {
                clone_sync_saved_period = pwm.per;
                clone_sync_saved_compare = pwm.cmp;
            }
            pwm.per = (sync || shift) ? clone_period * 2u : clone_period;
            TA.PERxR = pwm.per;
            accepted = connected_enable_output((uint32_t)compare, (uint32_t)requested_lease, 0, 0,
                                               unwired, sync_mode);
        }
        if (!accepted)
            connected_start_failed();
        __enable_irq();
        if (accepted)
        {
            ok();
            kvs("mode", sync ? "pwm_in_event_edge_replay"
                             : (shift ? "pwm_in_edge_shift" : "stable_pwm_in_snapshot"));
            kvu("per", clone_period);
            if (sync || shift)
                kvu("timeout_per", pwm.per);
            kvu("captured_cmp", clone_compare);
            kv("delta_counts", delta);
            kvu("out_cmp", sync ? 0u : (uint32_t)compare);
            kvu("lease_ms", (uint32_t)requested_lease);
            kvu("samples", clone_samples);
            kv("armed", armed);
            kv("out", pwm.out);
            kv("unwired", managed_unwired);
            done();
        }
        else
            err("FI_CLONE_GUARD");
        return 1;
    }

    if ((eq(args[0], "CAPS") || eq(args[0], "CAPS?")) && count == 1)
    {
        ok();
        put(" profile=connected_hrtim output_unit=duty_code_12bit");
        put(" fw_ext=weact_stm32g474ceu6_fi_dev carrier=HRTIM_PA8 arm=HRTIM_PA9");
        put(" carrier_per_min=256 carrier_per_max=65503");
        put(" table_banks=4 table_points=2..64 program_segments=8");
        put(" program_duration_ms=1..30000 update_ms=1 lease_ms=100..30000");
        put(" code_endpoints=128..3967 a_uart=921600");
        put(" run_hrpwm=code,lease_ms");
        put(" preset=HRPWM,PROGRAM play=existing_lease");
        put(" unwired_commands=RUN_PROGRAM_UNWIRED,RUN_HRPWM_UNWIRED");
        put(",PLAY_UNWIRED unwired_ack=1");
        put(" fi_clone=stable_pwm_in_snapshot,pwm_in_event_edge_replay,pwm_in_edge_shift,"
            "pwm_in_edge_shift_train,pwm_in_variable_duty_identity,"
            "pwm_in_variable_duty_extend");
        put(" fi_pattern_steps=1..8 fi_pred_modes=inside,outside,at_least,at_most");
        done();
        return 1;
    }
    if (eq(args[0], "HEALTH?") && count == 1)
    {
        ok();
        kv("armed", armed);
        kv("flt", (int32_t)flt);
        kv("dll", dll_ok);
        kv("pa9", pin_read(GPIOA, 9));
        kv("prot_state", prot_state);
        kv("unwired", managed_unwired);
        kvs("profile", "connected_hrtim");
        done();
        return 1;
    }
    if (eq(args[0], "PROGRAM?") && count == 1)
    {
        connected_program_report();
        return 1;
    }
    if (eq(args[0], "PROFILE?") && count == 1)
    {
        connected_profile_report();
        return 1;
    }
    if (eq(args[0], "PROFILE_CLEAR") && count == 1)
    {
        __disable_irq();
        accepted = !armed && !program_owns_output;
        if (accepted)
            connected_profile_clear(&preset);
        __enable_irq();
        if (accepted)
        {
            ok();
            done();
        }
        else
            err("BUSY");
        return 1;
    }
    if (eq(args[0], "PRESET") && count >= 2 && eq(args[1], "HRPWM"))
    {
        accepted = connected_parse_args(args, count, 2, values, 1);
        __disable_irq();
        accepted = accepted && !armed && !program_owns_output &&
                   connected_profile_set_hrpwm(&preset, values[0], pwm.per, pwm.lim_lo, pwm.lim_hi);
        __enable_irq();
        if (accepted)
            connected_profile_report();
        else
            err("PROFILE_DENIED");
        return 1;
    }
    if (eq(args[0], "PRESET") && count == 2 && eq(args[1], "PROGRAM"))
    {
        __disable_irq();
        accepted = !armed && !program_owns_output &&
                   connected_profile_set_program(&preset, pwm.per, pwm.lim_lo, pwm.lim_hi,
                                                 connected_program_ready() != 0, program.checksum,
                                                 program.duration_ms);
        __enable_irq();
        if (accepted)
            connected_profile_report();
        else
            err("PROFILE_DENIED");
        return 1;
    }
    if (eq(args[0], "STOP") && count == 1)
    {
        /* Cancelling first also closes a campaign that is between attempts.
           A plain output disarm alone would allow the next attempt to start. */
        if (fi_camp_running())
            (void)fi_campaign_cancel(&fi_camp, now_ms);
        if (clone_sweep.active)
            clone_sweep.cancelled = 1;
        (void)fi_diag_cancel(&fi_diag_record);
        fi_camp_trigger_wait = 0;
        fi_camp_trigger_cooldown = 0;
        fi_camp_trigger_stop_capture();
        __disable_irq();
        disarm(C_CMD);
        pwm.out = 0;
        HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS;
        __enable_irq();
        ok();
        kv("armed", 0);
        kv("out", pwm.out);
        kv("pa9", pin_read(GPIOA, 9));
        kv("unwired", managed_unwired);
        done();
        return 1;
    }
    if (eq(args[0], "WAVE_TABLE_BEGIN"))
    {
        accepted = connected_parse_args(args, count, 1, values, 2);
        __disable_irq();
        accepted = accepted && !armed && !program_owns_output &&
                   playback_table_begin(&program, values[0], values[1]);
        __enable_irq();
        if (accepted)
            ok();
        else
            err("TABLE_DENIED");
        if (accepted)
            done();
        return 1;
    }
    if (eq(args[0], "WAVE_TABLE_SET"))
    {
        accepted = connected_parse_args(args, count, 1, values, 3);
        __disable_irq();
        accepted = accepted && !armed && !program_owns_output &&
                   playback_table_set(&program, values[0], values[1], values[2]);
        __enable_irq();
        if (accepted)
            ok();
        else
            err("TABLE_DENIED");
        if (accepted)
            done();
        return 1;
    }
    if (eq(args[0], "WAVE_TABLE_COMMIT"))
    {
        accepted = connected_parse_args(args, count, 1, values, 2);
        __disable_irq();
        accepted = accepted && !armed && !program_owns_output &&
                   playback_table_commit(&program, values[0], values[1]);
        __enable_irq();
        if (accepted)
            ok();
        else
            err("TABLE_CRC_OR_BUSY");
        if (accepted)
            done();
        return 1;
    }
    if (eq(args[0], "PROGRAM_BEGIN"))
    {
        accepted = connected_parse_args(args, count, 1, values, 1);
        __disable_irq();
        if (accepted && !armed && !program_owns_output)
        {
            /* Configuration can only turn outputs off; it never asserts PA9. */
            hrpwm_out2(0);
            HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS;
            pwm.out = 0;
            pwm.mod = SH_NONE;
            pwm.slew = 0u;
            pwm.level = -1;
            TA.SETx1R = HRTIM_SET1R_PER;
            TA.RSTx1R = HRTIM_RST1R_CMP1;
            accepted = playback_program_begin(&program, values[0]);
        }
        else
        {
            accepted = 0;
        }
        __enable_irq();
        if (accepted)
            ok();
        else
            err("PROGRAM_DENIED");
        if (accepted)
            done();
        return 1;
    }
    if (eq(args[0], "PROGRAM_SEG"))
    {
        accepted = connected_parse_args(args, count, 1, values, 9);
        if (accepted)
        {
            segment.bank = values[1];
            segment.period_ms = values[2];
            segment.low = values[3];
            segment.high = values[4];
            segment.phase = values[5];
            segment.interpolation = values[6];
            segment.repetitions = values[7];
            segment.duration_ms = values[8];
        }
        __disable_irq();
        accepted = accepted && !armed && !program_owns_output &&
                   playback_segment_set(&program, values[0], &segment);
        __enable_irq();
        if (accepted)
            ok();
        else
            err("SEGMENT_DENIED");
        if (accepted)
            done();
        return 1;
    }
    if (eq(args[0], "PROGRAM_COMMIT") && count == 1)
    {
        __disable_irq();
        accepted = !armed && !program_owns_output && playback_program_commit(&program) &&
                   connected_program_limits(&program, pwm.per, pwm.lim_lo, pwm.lim_hi);
        if (accepted)
        {
            program_per = pwm.per;
            program_lim_lo = pwm.lim_lo;
            program_lim_hi = pwm.lim_hi;
        }
        else
        {
            program.committed = false;
        }
        __enable_irq();
        if (accepted)
            connected_program_report();
        else
            err("PROGRAM_INCOMPLETE_OR_LIMIT");
        return 1;
    }
    if (eq(args[0], "RUN_PROGRAM") || eq(args[0], "RUN_PROGRAM_UNWIRED"))
    {
        int unwired = eq(args[0], "RUN_PROGRAM_UNWIRED");
        accepted = (unwired ? connected_parse_unwired_args(args, count, 1, values, 1)
                            : connected_parse_args(args, count, 1, values, 1)) &&
                   connected_start_program(values[0], 0, unwired);
        if (accepted)
            connected_program_report();
        else
            err("RUN_DENIED");
        return 1;
    }
    if (eq(args[0], "RUN_HRPWM") || eq(args[0], "RUN_HRPWM_UNWIRED"))
    {
        uint32_t compare = 0u;
        int unwired = eq(args[0], "RUN_HRPWM_UNWIRED");
        accepted = (unwired ? connected_parse_unwired_args(args, count, 1, values, 2)
                            : connected_parse_args(args, count, 1, values, 2)) &&
                   connected_run_hrpwm(values[0], values[1], &compare, 0, unwired);
        if (accepted)
        {
            ok();
            kvs("profile", "connected_hrtim");
            kvs("output_unit", "duty_code_12bit");
            kvu("per", pwm.per);
            kvu("cmp", compare);
            kvu("code", values[0]);
            kvu("lease_ms", values[1]);
            kv("armed", armed);
            kv("out", pwm.out);
            kv("unwired", managed_unwired);
            done();
        }
        else
        {
            err("RUN_DENIED");
        }
        return 1;
    }
    if (eq(args[0], "PLAY_PROGRAM") && count == 1)
    {
        accepted = connected_start_program(0u, 1, 0);
        if (accepted)
            connected_program_report();
        else
            err("PLAY_DENIED");
        return 1;
    }
    if (eq(args[0], "PLAY") && count == 1)
    {
        uint32_t compare = 0u;
        accepted = (prot_state != 0) && !pin_read(GPIOA, 10) &&
                   connected_profile_ready(&preset, pwm.per, pwm.lim_lo, pwm.lim_hi,
                                           connected_program_ready() != 0, program.checksum,
                                           program.duration_ms);
        if (accepted && preset.mode == CONNECTED_PROFILE_PROGRAM)
            accepted = connected_start_program(0u, 1, 0);
        else if (accepted && preset.mode == CONNECTED_PROFILE_HRPWM)
            accepted = connected_run_hrpwm(preset.duty_code, 0u, &compare, 1, 0);
        if (accepted)
            connected_profile_report();
        else
        {
            if (armed && !program_owns_output)
                connected_start_failed();
            err("PLAY_DENIED");
        }
        return 1;
    }
    if (eq(args[0], "PLAY_UNWIRED"))
    {
        uint32_t compare = 0u;
        accepted = connected_parse_unwired_args(args, count, 1, values, 1);
        if (!accepted)
        {
            err("ACK_REQUIRED");
            return 1;
        }
        accepted = connected_profile_ready(&preset, pwm.per, pwm.lim_lo, pwm.lim_hi,
                                           connected_program_ready() != 0, program.checksum,
                                           program.duration_ms);
        if (accepted && preset.mode == CONNECTED_PROFILE_PROGRAM)
            accepted = connected_start_program(values[0], 0, 1);
        else if (accepted && preset.mode == CONNECTED_PROFILE_HRPWM)
            accepted = connected_run_hrpwm(preset.duty_code, values[0], &compare, 0, 1);
        if (accepted)
            connected_profile_report();
        else
            err("PLAY_DENIED");
        return 1;
    }
    if (connected_unsupported(args[0]))
    {
        err("UNSUPPORTED_PROFILE");
        return 1;
    }
    return 0;
}

static void command(char *line)
{
    char *a[12];
    int n = tokens(line, a, 12);
    int32_t x, y;
    int32_t dump_index, scope_index;
    int trip_index, hex_index;
    uint32_t hang_start_ms, vdda, got;
    adc_stat_t st;
    meter_t m;
    if (!n)
        return;
    if (fi_diag_record.state == FI_DIAG_RUNNING && !fi_diag_command_allowed(a[0]))
    {
        err("FI_DIAG_BUSY");
        return;
    }
#if defined(BOARD_A_FI_PERIOD_DMA)
    if (fi_period_active && !eq(a[0], "FI_PERIOD?") && !eq(a[0], "FI_PERIOD_CANCEL") &&
        !eq(a[0], "STOP") && !eq(a[0], "RESET") && !(eq(a[0], "ARM") && n >= 2 && eq(a[1], "0")))
    {
        err("FI_PERIOD_BUSY");
        return;
    }
#endif
#if defined(BOARD_A_FI_US_DEV)
    if (fi_us_started && !(fi_camp_us_mode && fi_camp_running()) && !eq(a[0], "FI_US?") &&
        !eq(a[0], "FI_US_CANCEL") && !eq(a[0], "STOP") && !eq(a[0], "RESET") &&
        !(eq(a[0], "ARM") && n >= 2 && eq(a[1], "0")))
    {
        err("FI_US_BUSY");
        return;
    }
    if (fi_us_command(a, n))
        return;
#endif
    if (program_owns_output && !connected_read_only(a[0]) && !eq(a[0], "STOP") &&
        !eq(a[0], "RESET") && !eq(a[0], "FI_CLONE_SWEEP_CANCEL") &&
#if defined(BOARD_A_FI_PERIOD_DMA)
        !eq(a[0], "FI_PERIOD_CANCEL") &&
#endif
#if defined(BOARD_A_FI_US_DEV)
        !(fi_camp_us_mode && eq(a[0], "FI_CAMP_CANCEL")) &&
#endif
        !(eq(a[0], "ARM") && n >= 2 && eq(a[1], "0")))
    {
        err("PROGRAM_BUSY");
        return;
    }
    if (fi_dac_on && !connected_read_only(a[0]) && !eq(a[0], "FI_DAC_OFF") &&
        !eq(a[0], "FI_CAMP_CANCEL") && !eq(a[0], "STOP") && !eq(a[0], "RESET") &&
        !(eq(a[0], "ARM") && n >= 2 && eq(a[1], "0")))
    {
        err("FI_DAC_BUSY");
        return;
    }
    if (fi_camp_running() && !fi_camp_query_allowed(a[0]) && !eq(a[0], "FI_CAMP_CANCEL") &&
        !eq(a[0], "STOP") && !eq(a[0], "RESET"))
    {
        err("FI_CAMP_BUSY");
        return;
    }
    if (clone_sweep.active && !connected_read_only(a[0]) && !eq(a[0], "STOP") &&
        !eq(a[0], "RESET") && !eq(a[0], "FI_CLONE_SWEEP_CANCEL") &&
        !(eq(a[0], "ARM") && n >= 2 && eq(a[1], "0")))
    {
        err("FI_CLONE_SWEEP_BUSY");
        return;
    }
    if (clone_sweep.active && eq(a[0], "ARM") && n >= 2 && eq(a[1], "0"))
        clone_sweep.cancelled = 1;
    if (connected_command(a, n))
        return;
    if (log_busy() && busy_word(a[0]))
    {
        err("busy");
        return;
    }
    if (hrpwm_cmd(a, n))
        return;
    if (common_cmd(a, n))
        return;
    if (log_cmd(a, n, &LOG_HOOKS))
        return;
    if (health_cmd(a, n))
        return;
    if (eq(a[0], "ID?"))
    {
        ok();
        kvs("fw",
#ifdef UART_ON_BUS
            "dutbus"
#else
            "dut"
#endif
        );
        kv("ver", 3);
        kvs("ext", "weact_stm32g474ceu6_fi_dev");
        kvs("profile", "connected_hrtim");
        kvs("clk", clk_name);
        kv("hclk", (int32_t)HCLK_HZ);
        kvs("rst", rst_name);
        kv("dll", dll_ok);
        kvu("baud", uart_boot_baud);
        kv("filt", trip_filt);
        done();
    }
    else if (eq(a[0], "LIM"))
    {
        if (n != 3 || !to_int(a[1], &x) || !to_int(a[2], &y) || x < 0 || y < 0 || x > y)
            err("LIM");
        else
        {
            pwm.lim_lo = (uint32_t)x;
            pwm.lim_hi = (uint32_t)y;
            evt(EV_LIM, 0);
            ok();
            kv("lo", x);
            kv("hi", y);
            done();
        }
    }
    else if (eq(a[0], "ARM") && n >= 2)
    {
        if (eq(a[1], "0"))
        {
            disarm(C_CMD);
            ok();
            kv("armed", 0);
            done();
            return;
        }
        if (flt || !adc_healthy())
        {
            err(flt ? "fault" : "adc");
            return;
        }
        if (prot_state && pin_read(GPIOA, 10))
        {
            err("state");
            return;
        }
        lease_ms = 0;
        if (n > 2 && to_int(a[2], &x))
            lease_ms = (uint32_t)x;
        deadline = now_ms + lease_ms;
        cause = C_NONE;
        armed = 1;
        gpu_last_ms = now_ms;
        hrpwm_out2(1);
        evt(EV_ARM, lease_ms ? 1 : 0);
        ok();
        kv("armed", 1);
        done();
    }
    else if (eq(a[0], "KEEP"))
    {
        deadline = now_ms + lease_ms;
        ok();
        kv("armed", armed);
        done();
    }
    else if (eq(a[0], "ST?") || eq(a[0], "STATUS"))
    {
        ok();
        kv("armed", armed);
        kv("out", pwm.out);
        kv("flt", (int32_t)flt);
        kv("cause", cause);
        kv("pa9", pin_read(GPIOA, 9));
        kv("pa10", pin_read(GPIOA, 10));
        kv("prot_state", prot_state);
        kv("unwired", managed_unwired);
        kv("dac_on", fi_dac_on);
        kv("hb", hb_on);
        done();
    }
    else if (eq(a[0], "FLTCLR"))
    {
        HRTIM1->sCommonRegs.ICR = HRTIM_ICR_FLT5C | HRTIM_ICR_FLT6C | HRTIM_ICR_SYSFLTC;
        flt = 0;
        armed = 0;
        hrpwm_reenable();
        evt(EV_FLTCLR, 0);
        ok();
        kv("flt", 0);
        done();
    }
    else if (eq(a[0], "TRIP") && n == 2 && eq(a[1], "FILT?"))
    {
        ok();
        kv("filt", trip_filt);
        done();
    }
    else if (eq(a[0], "TRIP") && n == 3 && eq(a[1], "FILT"))
    { /* digital filter of both trips, 0..15; applied at once, kept to reset */
        if (!to_int(a[2], &x) || x < 0 || x > 15)
        {
            err("range");
            return;
        }
        trip_filt = (int)x;
        evt(EV_FILT, (int)x);
        for (trip_index = 0; trip_index < 2; trip_index++)
            if (trip_sel[trip_index] >= 0)
                trip_cfg(trip_index, trip_sel[trip_index]);
        ok();
        kv("filt", trip_filt);
        done();
    }
    else if (eq(a[0], "TRIP") && n == 3 && (eq(a[1], "S") || eq(a[1], "D")))
    {
        if (eq(a[2], "OFF"))
            x = -1;
        else if (!to_int(a[2], &x) || x < 0 || x > 3)
        {
            err("range");
            return;
        }
        trip_cfg(eq(a[1], "S"), x);
        evt(EV_TRIPCFG, (eq(a[1], "S") ? 16 : 0) + (int)(x + 1));
        ok();
        kvs("trip", a[1]);
        kvs("sel", a[2]);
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
        if (adc_vdda_mv() == 0u || !adc_stats_smp(adc, ch, x, y, &st))
        {
            err("adc");
            return;
        }
        ok();
        kv("min", st.min);
        kv("mean", st.mean);
        kv("max", st.max);
        kv("mid", st.mid_ppm);
        kv("p1", st.p1);
        kv("p99", st.p99);
        done();
    }
    else if (eq(a[0], "MET") && n == 4 && to_int(a[2], &x) && to_int(a[3], &y) && sel_ok(x) &&
             y > 0 && y <= 2000)
    {
        int c = src_of(a[1]);
        if (!c)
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
        comps_back();
    }
    /* the edge timer (inst.c): every period for y ms, 5.88 ns per count. As MET, it holds the main
     * loop for that time. */
    else if (eq(a[0], "CAP") && n == 4 && to_int(a[2], &x) && to_int(a[3], &y) && sel_ok(x) &&
             y > 0 && y <= 2000)
    {
        int c = src_of(a[1]);
        if (!c)
        {
            err("syntax");
            return;
        }
        comp_thr(c, x);
        cap_start(c, 0, 0, 1, 0);
        run_for((uint32_t)y);
        cap_stop();
        cap_reply();
        comps_back();
    }
    else if (eq(a[0], "DLY") && n == 6 && to_int(a[4], &x) && to_int(a[5], &y) && sel_ok(x) &&
             y > 0 && y <= 2000)
    {
        int r = src_of(a[1]), s = src_of(a[2]), fall = eq(a[3], "F");
        if (!r || !s || r == s)
        {
            err("syntax");
            return;
        }
        comp_thr(r, x);
        comp_thr(s, x);
        cap_start(r, s, fall, fall, 0);
        run_for((uint32_t)y);
        cap_stop();
        cap_reply();
        comps_back();
    }
    else if (eq(a[0], "DUMP") && n == 3 && to_int(a[1], &x) && to_int(a[2], &y) && x >= 0 &&
             y >= 1 && y <= 16)
    {
        uint32_t u, w;
        ok();
        put(" d=");
        for (dump_index = 0; dump_index < y; dump_index++)
        {
            if (!cap_snap((uint32_t)(x + dump_index), &u, &w))
                break;
            if (dump_index)
                put(",");
            put_int((int32_t)u);
            put(":");
            put_int((int32_t)w);
        }
        done();
    }
    else if (eq(a[0], "CMP?"))
    {
        comp_set(1, 2);
        comp_set(4, 3);
        comp_set(6, 3);
        ok();
        kv("c1", comp_out(1));
        kv("c2", comp_out(2));
        kv("c3", comp_out(3));
        kv("c4", comp_out(4));
        kv("c5", comp_out(5));
        kv("c6", comp_out(6));
        done();
    }
    else if (eq(a[0], "HB") && n == 2)
    {
        hb_on = eq(a[1], "1");
        ok();
        kvs("hb", a[1]);
        done();
    }
    else if (eq(a[0], "PROT") && n == 3)
    {
        if (eq(a[1], "STATE"))
            prot_state = eq(a[2], "1");
        else
            prot_gpu = eq(a[2], "1");
        ok();
        kvs("prot", a[1]);
        kvs("on", a[2]);
        done();
    }
    else if (eq(a[0], "WDG"))
    {
        IWDG->KR = 0xCCCC;
        IWDG->KR = 0x5555;
        IWDG->PR = 0;
        IWDG->RLR = 400; /* 32 kHz / 4 / 400 = 50 ms */
        while (IWDG->SR)
        {
        }
        IWDG->KR = 0xAAAA;
        evt(EV_WDG, 0);
        ok();
        kv("wdg", 1);
        done();
    }
    else if (eq(a[0], "HANG"))
    {
        x = 0;
        if (n > 1)
            to_int(a[1], &x);
        evt(EV_HANG, x == 0 ? 0 : 1);
        ok();
        kv("hang", x);
        done();
        hang_start_ms = now_ms;
        while (x == 0 || now_ms - hang_start_ms < (uint32_t)x)
        {
        } /* the main loop stands still: no watchdog feed, no heartbeat */
    }
    else if (eq(a[0], "RESET"))
    {
        if (program_owns_output || fi_dac_on)
            disarm(C_CMD);
        evt(EV_RESETCMD, 0);
        ok();
        done();
        delay_ms(5);
        NVIC_SystemReset();
    }
    /* version 3: the sampler on board A's own pins, as on the second WeAct. With board A's own PWM
       the converter and the HRTIM share the crystal: sample k sits at phase (k x 1920) mod PER, so
       8192 samples cover one period in 184 ps steps */
    else if (eq(a[0], "SCOPE") && n >= 3 && to_int(a[2], &x) && x >= 1 && x <= (int32_t)SCOPE_MAX)
    {
        ADC_TypeDef *adc;
        int ch;
        y = 0;
        if (!adc_ch(a[1], &adc, &ch) || (n > 3 && (!to_int(a[3], &y) || y < 0 || y > 7)))
        {
            err("syntax");
            return;
        }
        if (cap.on)
        {
            err("state");
            return;
        }
        vdda = adc_vdda_mv();
        if (vdda == 0u)
        {
            err("adc");
            return;
        }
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
        b[3] = 0;
        ok();
        put(" d=");
        for (scope_index = 0; scope_index < y; scope_index++)
        {
            uint32_t v = scope_get((uint32_t)(x + scope_index));
            for (hex_index = 0; hex_index < 3; hex_index++)
                b[hex_index] = "0123456789ABCDEF"[(v >> (8u - 4u * (uint32_t)hex_index)) & 15u];
            put(b);
        }
        done();
    }
    else if (eq(a[0], "PINS?"))
    {
        ok();
        kvs("pb1", pin_mode_name(GPIOB, 1));
        kvs("pb10", pin_mode_name(GPIOB, 10));
        kvs("pa8", pin_mode_name(GPIOA, 8));
        kvs("pa9", pin_mode_name(GPIOA, 9));
        done();
    }
#ifndef UART_ON_BUS /* the bus probe leads carry the serial link in that build */
    else if (eq(a[0], "SNIFF") && n == 2 && to_int(a[1], &x) && x > 0 && x <= 2000)
    {
        comp_set(4, 3);
        comp_set(6, 3);
        sniff((uint32_t)x);
    }
#endif
    else
        err("unknown");
}

int main(void)
{
    static char line[128];
    uint32_t hb_last = 0;
    sys_init();
    fi_diag_init(&fi_diag_record);
    fi_camp_clear();
    fi_flash_open();
    health_boot(
#ifdef UART_ON_BUS
        "dutbus",
#else
        "dut",
#endif
        3,
        "shapes,tab,slew,log,scope,evt,temp,crc,selftest,weact_stm32g474ceu6_fi_dev,duty_program,"
        "fi_clone_"
        "snapshot,fi_clone_sync_events,fi_clone_edge_shift,fi_clone_edge_train,fi_dac_pulse,fi_"
        "campaign_flash,fi_pwm_"
        "campaign,"
        "fi_campaign_shape,fi_point_sweep,"
        "fi_stop_cancels,fi_sense_trigger,fi_clone_train_flash_log,fi_clone_sweep_sense_stop");
    pin_mode(GPIOA, 10, 0, 0);
    pin_pull(GPIOA, 10, 1); /* interlock state: high means tripped or wire off */
    pin_write(GPIOB, 15, 0);
    pin_mode(GPIOB, 15, 1, 0); /* heartbeat */
    uart_init();
    (void)adc_init();
    playback_init(&program);
    dll_ok = hrpwm_init(1);
    comp_set(1, 2);
    comp_set(3, 1);
    comp_set(4, 3);
    comp_set(5, 1);
    comp_set(6, 3);
    gpu_watch_init();
    for (;;)
    {
        uint32_t c0 = DWT->CYCCNT;
        uint32_t c;
        int had = 0;
#if defined(BOARD_A_FI_US_DEV)
        /* Reconcile a completed IRQ shot before reading the next UART line. */
        if (fi_us_started && fi_us_dev.active == 0u)
            disarm(fi_us_dev.terminal == (uint32_t)FI_STM32_US_DONE ? C_CMD : C_SYS);
#endif
#if defined(BOARD_A_FI_PERIOD_DMA)
        if (fi_period_active)
        {
            if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0u || DWT->CYCCNT == c0 ||
                (uint32_t)(DWT->CYCCNT - fi_period_started_cycles) >= HCLK_HZ / 100u)
                fi_stm32_hrtim_period_dma_cancel(&fi_period_dev);
            fi_stm32_hrtim_period_dma_watchdog(&fi_period_dev, now_ms);
            if (fi_period_dev.result != FI_STM32_HRTIM_DMA_RUNNING)
                disarm(fi_period_dev.result == FI_STM32_HRTIM_DMA_COMPLETE ? C_CMD : C_SYS);
        }
#endif
        connected_clone_train_log_poll();
        if (uart_line(line, sizeof line))
        {
            cnt_cmd++;
            had = 1;
            command(line);
        }
        fi_diag_poll();
        log_poll();
        poll_faults();
#if defined(BOARD_A_FI_US_DEV)
        if (fi_us_started && !pin_read(GPIOA, 10))
            disarm(C_STATE);
#endif
        if (!adc_healthy() && (armed || fi_dac_on))
            disarm(C_SYS);
        connected_clone_sweep_poll();
        fi_camp_trigger_poll();
        if (fi_camp_running() && !fi_camp_trigger_wait)
        {
            (void)fi_campaign_poll(&fi_camp, now_ms);
            if (fi_camp_trigger_enabled && fi_camp.state == FI_CAMPAIGN_WAIT &&
                fi_camp.attempt != fi_camp_trigger_armed_attempt)
                fi_camp_trigger_arm(fi_camp.attempt);
        }
        if (armed && lease_ms && connected_lease_expired(now_ms, deadline))
            disarm(C_LEASE);
        if (armed && prot_state && !managed_unwired && pin_read(GPIOA, 10))
            disarm(C_STATE);
        c = TIM4->CNT;
        if (c != gpu_last_cnt)
        {
            gpu_last_cnt = c;
            gpu_last_ms = now_ms;
        }
        if (armed && prot_gpu && now_ms - gpu_last_ms > 10)
            disarm(C_GPU);
        /* the arm output switched off by the timer itself (a fault input): OENR reads back whether
           it is on. ODSR alone is no test: it keeps the state of the last time the output was
           switched off, also after it is on again. A trip that lands between poll_faults() above
           and this line clears OENR too: read the fault flags again first, so that it is reported
           as the trip it is (cause 4/5), not as cause 7. */
        if (armed && !(HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN))
        {
            poll_faults();
            if (armed)
                disarm(C_SYS);
        }
        /* Ordinary operation feeds only after a complete pass. The opt-in
           grid COMMIT also feeds at finite, output-off candidate boundaries. */
        IWDG->KR = 0xAAAA;
        if (hb_on && now_ms >= 3000 && now_ms != hb_last)
        {
            hb_last = now_ms;
            GPIOB->ODR ^= 1u << 15u;
        } /* 500 Hz, silent for 3 s after reset */
        health_pass(DWT->CYCCNT - c0, had);
    }
}
