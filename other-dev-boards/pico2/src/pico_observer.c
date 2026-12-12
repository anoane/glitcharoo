#include "pico_observer.h"
#include "pico_observer_core.h"
#include "pico_observer.pio.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define OBSERVER_GATE_PIN 10u
#define OBSERVER_LINE_PIN 11u
#define OBSERVER_ARM_TIMEOUT_US UINT64_C(5000000)
#define OBSERVER_CAPTURE_SLACK_US UINT64_C(20000)
#define OBSERVER_ANALYZE_SAMPLES_PER_POLL 4096u
#define OBSERVER_DMA_ERROR_BITS                                                                    \
    (DMA_CH0_CTRL_TRIG_AHB_ERROR_BITS | DMA_CH0_CTRL_TRIG_READ_ERROR_BITS |                        \
     DMA_CH0_CTRL_TRIG_WRITE_ERROR_BITS)

enum observer_state
{
    OBSERVER_IDLE = 0,
    OBSERVER_ARMED,
    OBSERVER_CAPTURING,
    OBSERVER_ANALYZING,
    OBSERVER_COMPLETE,
    OBSERVER_TIMEOUT,
    OBSERVER_ERROR,
    OBSERVER_CANCELED
};

enum observer_error
{
    OBSERVER_ERROR_NONE = 0,
    OBSERVER_ERROR_CLOCK = 1,
    OBSERVER_ERROR_RESOURCE = 2,
    OBSERVER_ERROR_CONFIG = 3,
    OBSERVER_ERROR_DMA = 4,
    OBSERVER_ERROR_FIFO = 5,
    OBSERVER_ERROR_ANALYSIS = 6
};

static uint32_t observer_words[PICO_OBSERVER_MAX_WORDS];
static uint32_t observer_edge_index[PICO_OBSERVER_EDGE_INDEX_MAX];
static uint32_t observer_stop_mask;
static struct pico_observer_summary observer_summary;
static struct pico_observer_analyzer observer_analyzer;
static PIO observer_pio;
static const pio_program_t *observer_program;
static uint observer_sm;
static uint observer_offset;
static int observer_sample_dma = -1;
static int observer_stop_dma = -1;
static uint32_t observer_rate_mhz;
static uint32_t observer_duration_us;
static uint32_t observer_requested_words;
static uint32_t observer_received_words;
static uint32_t observer_error_code;
static uint64_t observer_arm_deadline_us;
static uint64_t observer_capture_deadline_us;
static enum observer_state observer_state_value;
static bool observer_pins_assigned;

static bool fits(int written, size_t capacity)
{
    return (written >= 0) && ((size_t)written < capacity);
}

static const char *state_name(void)
{
    switch (observer_state_value)
    {
        case OBSERVER_IDLE:
            return "idle";
        case OBSERVER_ARMED:
            return "armed";
        case OBSERVER_CAPTURING:
            return "capturing";
        case OBSERVER_ANALYZING:
            return "analyzing";
        case OBSERVER_COMPLETE:
            return "complete";
        case OBSERVER_TIMEOUT:
            return "timeout";
        case OBSERVER_ERROR:
            return "error";
        case OBSERVER_CANCELED:
            return "canceled";
        default:
            return "error";
    }
}

static uint32_t dma_remaining(void)
{
    if (observer_sample_dma < 0)
    {
        return 0u;
    }
    return dma_channel_hw_addr((uint)observer_sample_dma)->transfer_count &
           DMA_CH0_TRANS_COUNT_COUNT_BITS;
}

static void release_hardware(void)
{
    if (observer_pio != NULL)
    {
        pio_sm_set_enabled(observer_pio, observer_sm, false);
    }
    /* RP2350-E5: both the active DMA channel and its chain target must have
       EN cleared before either abort, or an abort can retrigger the chain. */
    if (observer_sample_dma >= 0)
    {
        hw_clear_bits(&dma_channel_hw_addr((uint)observer_sample_dma)->ctrl_trig,
                      DMA_CH0_CTRL_TRIG_EN_BITS);
    }
    if (observer_stop_dma >= 0)
    {
        hw_clear_bits(&dma_channel_hw_addr((uint)observer_stop_dma)->ctrl_trig,
                      DMA_CH0_CTRL_TRIG_EN_BITS);
    }
    if (observer_sample_dma >= 0)
    {
        dma_channel_abort((uint)observer_sample_dma);
    }
    if (observer_stop_dma >= 0)
    {
        dma_channel_abort((uint)observer_stop_dma);
    }
    if (observer_pins_assigned)
    {
        gpio_set_function(OBSERVER_GATE_PIN, GPIO_FUNC_SIO);
        gpio_set_function(OBSERVER_LINE_PIN, GPIO_FUNC_SIO);
        gpio_set_dir(OBSERVER_GATE_PIN, GPIO_IN);
        gpio_set_dir(OBSERVER_LINE_PIN, GPIO_IN);
        gpio_disable_pulls(OBSERVER_GATE_PIN);
        gpio_disable_pulls(OBSERVER_LINE_PIN);
        gpio_acknowledge_irq(OBSERVER_GATE_PIN, GPIO_IRQ_EDGE_FALL);
        gpio_acknowledge_irq(OBSERVER_LINE_PIN, GPIO_IRQ_EDGE_RISE);
        gpio_set_irq_enabled(OBSERVER_GATE_PIN, GPIO_IRQ_EDGE_FALL, true);
        gpio_set_irq_enabled(OBSERVER_LINE_PIN, GPIO_IRQ_EDGE_RISE, true);
        observer_pins_assigned = false;
    }
    if (observer_sample_dma >= 0)
    {
        dma_channel_unclaim((uint)observer_sample_dma);
        observer_sample_dma = -1;
    }
    if (observer_stop_dma >= 0)
    {
        dma_channel_unclaim((uint)observer_stop_dma);
        observer_stop_dma = -1;
    }
    if (observer_pio != NULL)
    {
        pio_remove_program_and_unclaim_sm(observer_program, observer_pio, observer_sm,
                                          observer_offset);
        observer_pio = NULL;
    }
}

static void finish_error(uint32_t error)
{
    observer_error_code = error;
    observer_state_value = OBSERVER_ERROR;
    release_hardware();
}

void pico_observer_init(void)
{
    observer_pio = NULL;
    observer_program = &pico_observer_program;
    observer_sample_dma = -1;
    observer_stop_dma = -1;
    observer_pins_assigned = false;
    observer_state_value = OBSERVER_IDLE;
    observer_error_code = OBSERVER_ERROR_NONE;
    observer_requested_words = 0u;
    observer_received_words = 0u;
    memset(&observer_summary, 0, sizeof observer_summary);
    memset(&observer_analyzer, 0, sizeof observer_analyzer);
    observer_summary.first_gate_edge = UINT32_MAX;
    observer_summary.first_line_edge = UINT32_MAX;
}

static bool observer_start(uint32_t rate_mhz, uint32_t duration_us, bool immediate)
{
    uint32_t requested = pico_observer_words_for_duration(rate_mhz, duration_us);
    uint32_t sys_hz = clock_get_hz(clk_sys);
    dma_channel_config sample_config;
    dma_channel_config stop_config;
    pio_sm_config sm_config;
    int configured;
    if ((requested == 0u) || (observer_state_value == OBSERVER_ARMED) ||
        (observer_state_value == OBSERVER_CAPTURING) ||
        (observer_state_value == OBSERVER_ANALYZING) ||
        (!immediate && (gpio_get(OBSERVER_GATE_PIN) == 0u)))
    {
        return false;
    }
    observer_requested_words = requested;
    observer_received_words = 0u;
    observer_rate_mhz = rate_mhz;
    observer_duration_us = duration_us;
    observer_error_code = OBSERVER_ERROR_NONE;
    memset(&observer_summary, 0, sizeof observer_summary);
    memset(&observer_analyzer, 0, sizeof observer_analyzer);
    observer_summary.first_gate_edge = UINT32_MAX;
    observer_summary.first_line_edge = UINT32_MAX;
    if (sys_hz != 150000000u)
    {
        finish_error(OBSERVER_ERROR_CLOCK);
        return false;
    }
    observer_program = immediate ? &pico_observer_snapshot_program : &pico_observer_program;
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(observer_program, &observer_pio,
                                                          &observer_sm, &observer_offset,
                                                          OBSERVER_GATE_PIN, 2u, false))
    {
        finish_error(OBSERVER_ERROR_RESOURCE);
        return false;
    }
    observer_sample_dma = dma_claim_unused_channel(false);
    observer_stop_dma = dma_claim_unused_channel(false);
    if ((observer_sample_dma < 0) || (observer_stop_dma < 0))
    {
        finish_error(OBSERVER_ERROR_RESOURCE);
        return false;
    }

    gpio_set_irq_enabled(OBSERVER_GATE_PIN, GPIO_IRQ_EDGE_FALL, false);
    gpio_set_irq_enabled(OBSERVER_LINE_PIN, GPIO_IRQ_EDGE_RISE, false);
    observer_pins_assigned = true;
    gpio_disable_pulls(OBSERVER_GATE_PIN);
    gpio_disable_pulls(OBSERVER_LINE_PIN);
    pio_gpio_init(observer_pio, OBSERVER_GATE_PIN);
    pio_gpio_init(observer_pio, OBSERVER_LINE_PIN);
    sm_config = immediate ? pico_observer_snapshot_program_get_default_config(observer_offset)
                          : pico_observer_program_get_default_config(observer_offset);
    sm_config_set_in_pins(&sm_config, OBSERVER_GATE_PIN);
    sm_config_set_in_shift(&sm_config, true, true, 32u);
    sm_config_set_fifo_join(&sm_config, PIO_FIFO_JOIN_RX);
    sm_config_set_clkdiv(&sm_config, rate_mhz == 150u ? 1.0f : 2.0f);
    configured = pio_sm_init(observer_pio, observer_sm, observer_offset, &sm_config);
    if (configured != PICO_OK)
    {
        finish_error(OBSERVER_ERROR_CONFIG);
        return false;
    }
    configured =
        pio_sm_set_consecutive_pindirs(observer_pio, observer_sm, OBSERVER_GATE_PIN, 2u, false);
    if (configured != PICO_OK)
    {
        finish_error(OBSERVER_ERROR_CONFIG);
        return false;
    }
    pio_sm_clear_fifos(observer_pio, observer_sm);
    pio_sm_restart(observer_pio, observer_sm);
    observer_pio->fdebug = 1u << (PIO_FDEBUG_RXSTALL_LSB + observer_sm);
    observer_stop_mask = 1u << observer_sm;

    stop_config = dma_channel_get_default_config((uint)observer_stop_dma);
    channel_config_set_read_increment(&stop_config, false);
    channel_config_set_write_increment(&stop_config, false);
    channel_config_set_high_priority(&stop_config, true);
    dma_channel_configure((uint)observer_stop_dma, &stop_config,
                          hw_clear_alias(&observer_pio->ctrl), &observer_stop_mask,
                          dma_encode_transfer_count(1u), false);

    sample_config = dma_channel_get_default_config((uint)observer_sample_dma);
    channel_config_set_read_increment(&sample_config, false);
    channel_config_set_write_increment(&sample_config, true);
    channel_config_set_dreq(&sample_config, pio_get_dreq(observer_pio, observer_sm, false));
    channel_config_set_chain_to(&sample_config, (uint)observer_stop_dma);
    channel_config_set_high_priority(&sample_config, true);
    dma_channel_configure((uint)observer_sample_dma, &sample_config, observer_words,
                          &observer_pio->rxf[observer_sm], dma_encode_transfer_count(requested),
                          true);
    observer_state_value = immediate ? OBSERVER_CAPTURING : OBSERVER_ARMED;
    observer_arm_deadline_us = time_us_64() + OBSERVER_ARM_TIMEOUT_US;
    observer_capture_deadline_us =
        immediate ? time_us_64() + (uint64_t)observer_duration_us + OBSERVER_CAPTURE_SLACK_US : 0u;
    pio_sm_set_enabled(observer_pio, observer_sm, true);
    return true;
}

bool pico_observer_arm(uint32_t rate_mhz, uint32_t duration_us)
{
    return observer_start(rate_mhz, duration_us, false);
}

bool pico_observer_snapshot(uint32_t rate_mhz, uint32_t duration_us)
{
    return observer_start(rate_mhz, duration_us, true);
}

void pico_observer_poll(void)
{
    uint32_t remaining;
    uint32_t sample_ctrl;
    uint32_t stop_ctrl;
    uint32_t stall_bit;
    uint64_t now;
    if (observer_state_value == OBSERVER_ANALYZING)
    {
        (void)pico_observer_analyzer_step(observer_words, &observer_analyzer,
                                          OBSERVER_ANALYZE_SAMPLES_PER_POLL, observer_edge_index,
                                          PICO_OBSERVER_EDGE_INDEX_MAX);
        if (pico_observer_analyzer_done(&observer_analyzer))
        {
            observer_summary = observer_analyzer.summary;
            observer_state_value = OBSERVER_COMPLETE;
        }
        return;
    }
    if ((observer_state_value != OBSERVER_ARMED) && (observer_state_value != OBSERVER_CAPTURING))
    {
        return;
    }
    now = time_us_64();
    remaining = dma_remaining();
    if (remaining > observer_requested_words)
    {
        finish_error(OBSERVER_ERROR_DMA);
        return;
    }
    observer_received_words = observer_requested_words - remaining;
    sample_ctrl = dma_channel_hw_addr((uint)observer_sample_dma)->ctrl_trig;
    stop_ctrl = dma_channel_hw_addr((uint)observer_stop_dma)->ctrl_trig;
    stall_bit = 1u << (PIO_FDEBUG_RXSTALL_LSB + observer_sm);
    if (((sample_ctrl | stop_ctrl) & OBSERVER_DMA_ERROR_BITS) != 0u)
    {
        finish_error(OBSERVER_ERROR_DMA);
        return;
    }
    if ((observer_state_value == OBSERVER_ARMED) && (observer_received_words != 0u))
    {
        observer_state_value = OBSERVER_CAPTURING;
        observer_capture_deadline_us =
            now + (uint64_t)observer_duration_us + OBSERVER_CAPTURE_SLACK_US;
    }
    if ((remaining == 0u) && !dma_channel_is_busy((uint)observer_sample_dma) &&
        !dma_channel_is_busy((uint)observer_stop_dma) &&
        ((dma_channel_hw_addr((uint)observer_stop_dma)->transfer_count &
          DMA_CH0_TRANS_COUNT_COUNT_BITS) == 0u))
    {
        pio_sm_set_enabled(observer_pio, observer_sm, false);
        if ((observer_pio->fdebug & stall_bit) != 0u)
        {
            finish_error(OBSERVER_ERROR_FIFO);
            return;
        }
        release_hardware();
        if (!pico_observer_analyzer_init(observer_words, observer_requested_words,
                                         &observer_analyzer))
        {
            observer_state_value = OBSERVER_ERROR;
            observer_error_code = OBSERVER_ERROR_ANALYSIS;
            return;
        }
        observer_state_value = OBSERVER_ANALYZING;
        return;
    }
    if ((observer_pio->fdebug & stall_bit) != 0u)
    {
        finish_error(OBSERVER_ERROR_FIFO);
        return;
    }
    if (((observer_state_value == OBSERVER_ARMED) && (now >= observer_arm_deadline_us)) ||
        ((observer_state_value == OBSERVER_CAPTURING) && (now >= observer_capture_deadline_us)))
    {
        observer_state_value = OBSERVER_TIMEOUT;
        release_hardware();
    }
}

void pico_observer_cancel(void)
{
    release_hardware();
    observer_state_value = OBSERVER_CANCELED;
    observer_requested_words = 0u;
    observer_received_words = 0u;
    observer_error_code = OBSERVER_ERROR_NONE;
}

bool pico_observer_status_json(char *answer, size_t capacity)
{
    int32_t first_gate = -1;
    int32_t first_line = -1;
    if ((answer == NULL) || (capacity == 0u))
    {
        return false;
    }
    pico_observer_poll();
    if (observer_state_value == OBSERVER_COMPLETE)
    {
        if (observer_summary.first_gate_edge != UINT32_MAX)
        {
            first_gate = (int32_t)observer_summary.first_gate_edge;
        }
        if (observer_summary.first_line_edge != UINT32_MAX)
        {
            first_line = (int32_t)observer_summary.first_line_edge;
        }
    }
    return fits(snprintf(answer, capacity,
                         "{\"ok\":true,\"state\":\"%s\",\"rate_mhz\":%u,\"duration_us\":%u,"
                         "\"words\":%u,\"received\":%u,\"samples\":%u,"
                         "\"gate_edges\":%u,\"line_edges\":%u,\"transitions\":%u,"
                         "\"first_gate\":%ld,\"first_line\":%ld,\"edge_trunc\":%u,\"error\":%u}",
                         state_name(), (unsigned)observer_rate_mhz, (unsigned)observer_duration_us,
                         (unsigned)observer_requested_words, (unsigned)observer_received_words,
                         (unsigned)observer_summary.samples, (unsigned)observer_summary.gate_edges,
                         (unsigned)observer_summary.line_edges,
                         (unsigned)observer_summary.transitions, (long)first_gate, (long)first_line,
                         (unsigned)(observer_analyzer.index_truncated ? 1u : 0u),
                         (unsigned)observer_error_code),
                capacity);
}

bool pico_observer_raw_page_json(uint32_t offset, uint32_t count, char *answer, size_t capacity)
{
    size_t used;
    uint32_t i;
    int written;
    if ((answer == NULL) || (capacity == 0u) || (observer_state_value != OBSERVER_COMPLETE) ||
        (count == 0u) || (count > PICO_OBSERVER_RAW_PAGE_MAX) ||
        (offset > observer_requested_words) || (count > observer_requested_words - offset))
    {
        return false;
    }
    written =
        snprintf(answer, capacity, "{\"ok\":true,\"offset\":%u,\"words\":[", (unsigned)offset);
    if (!fits(written, capacity))
    {
        return false;
    }
    used = (size_t)written;
    for (i = 0u; i < count; ++i)
    {
        written = snprintf(answer + used, capacity - used, "%s\"%08lx\"", i == 0u ? "" : ",",
                           (unsigned long)observer_words[offset + i]);
        if (!fits(written, capacity - used))
        {
            return false;
        }
        used += (size_t)written;
    }
    written =
        snprintf(answer + used, capacity - used, "],\"next\":%u}", (unsigned)(offset + count));
    return fits(written, capacity - used);
}

bool pico_observer_edge_page_json(uint32_t offset, uint32_t count, char *answer, size_t capacity)
{
    uint32_t returned;
    uint32_t i;
    size_t used;
    int written;
    if ((answer == NULL) || (capacity == 0u) || (observer_state_value != OBSERVER_COMPLETE) ||
        (offset > observer_analyzer.indexed_edges) || (count == 0u) ||
        (count > PICO_OBSERVER_EDGE_PAGE_MAX))
    {
        return false;
    }
    returned = observer_analyzer.indexed_edges - offset;
    if (returned > count)
    {
        returned = count;
    }
    written =
        snprintf(answer, capacity, "{\"ok\":true,\"offset\":%u,\"edges\":[", (unsigned)offset);
    if (!fits(written, capacity))
    {
        return false;
    }
    used = (size_t)written;
    for (i = 0u; i < returned; ++i)
    {
        uint32_t sample = observer_edge_index[offset + i];
        written = snprintf(answer + used, capacity - used, "%s[%u,%u]", i == 0u ? "" : ",",
                           (unsigned)sample,
                           (unsigned)pico_observer_sample_level(observer_words, sample));
        if (!fits(written, capacity - used))
        {
            return false;
        }
        used += (size_t)written;
    }
    written =
        snprintf(answer + used, capacity - used, "],\"next\":%u,\"total\":%u,\"truncated\":%u}",
                 (unsigned)(offset + returned), (unsigned)observer_analyzer.indexed_edges,
                 (unsigned)(observer_analyzer.index_truncated ? 1u : 0u));
    return fits(written, capacity - used);
}
