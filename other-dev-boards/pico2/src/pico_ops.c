#include "pico_ops.h"
#include "bridge.h"
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#include "pico_observer.h"
#endif
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include <stdio.h>

#define PWM_PIN 2u
#define SDA_PIN 6u
#define SCL_PIN 7u
#define HB_PIN 8u
#define PA9_PIN 10u
#define LINE_EDGE_PIN 11u
enum local_adc_channel
{
    LOCAL_ADC_DUMMY = 0,
    LOCAL_ADC_LINE = 1,
    LOCAL_ADC_CTRL = 2
};

static volatile uint32_t hb_edges;
static volatile uint32_t pa9_falls;
static volatile uint32_t line_edges;
static volatile int32_t hb_first_ms = -1;
static uint64_t boot_us;

static bool fits(int written, size_t capacity)
{
    return written >= 0 && (size_t)written < capacity;
}

static void edge_irq(uint gpio, uint32_t events)
{
    if (gpio == HB_PIN && (events & (uint32_t)GPIO_IRQ_EDGE_FALL))
    {
        ++hb_edges;
        if (hb_first_ms < 0)
        {
            hb_first_ms = (int32_t)((time_us_64() - boot_us) / UINT64_C(1000));
        }
    }
    else if (gpio == PA9_PIN && (events & (uint32_t)GPIO_IRQ_EDGE_FALL))
    {
        ++pa9_falls;
    }
    else if (gpio == LINE_EDGE_PIN && (events & (uint32_t)GPIO_IRQ_EDGE_RISE))
    {
        ++line_edges;
    }
}

static void pwm_off(void)
{
    gpio_set_dir(PWM_PIN, GPIO_IN);
    gpio_set_function(PWM_PIN, GPIO_FUNC_SIO);
    gpio_disable_pulls(PWM_PIN);
}

void pico_ops_init(void)
{
    static const uint pins[] = {SDA_PIN, SCL_PIN, HB_PIN, PA9_PIN, LINE_EDGE_PIN};
    unsigned i;
    boot_us = time_us_64();
    gpio_init(PWM_PIN);
    pwm_off();
    for (i = 0u; i < sizeof pins / sizeof pins[0]; ++i)
    {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_IN);
        gpio_disable_pulls(pins[i]);
    }
    gpio_set_irq_enabled_with_callback(HB_PIN, GPIO_IRQ_EDGE_FALL, true, edge_irq);
    gpio_set_irq_enabled_with_callback(PA9_PIN, GPIO_IRQ_EDGE_FALL, true, edge_irq);
    gpio_set_irq_enabled_with_callback(LINE_EDGE_PIN, GPIO_IRQ_EDGE_RISE, true, edge_irq);
    adc_init();
    adc_gpio_init(26u);
    adc_gpio_init(27u);
    adc_gpio_init(28u);
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    pico_observer_init();
#endif
}

void pico_ops_poll(void)
{
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    pico_observer_poll();
#endif
}

static bool gpio_snapshot(char *answer, size_t capacity)
{
    uint32_t saved = save_and_disable_interrupts();
    uint32_t hb = hb_edges;
    uint32_t pa9 = pa9_falls;
    uint32_t line = line_edges;
    int32_t first = hb_first_ms;
    restore_interrupts(saved);
    return fits(snprintf(answer, capacity,
                         "{\"ok\":true,\"pa9\":%u,\"pa9_falls\":%u,\"hb_edges\":%u,"
                         "\"hb_first_ms\":%ld,\"line_edges\":%u,\"sda\":%u,\"scl\":%u}",
                         gpio_get(PA9_PIN), (unsigned)pa9, (unsigned)hb, (long)first,
                         (unsigned)line, gpio_get(SDA_PIN), gpio_get(SCL_PIN)),
                capacity);
}

static bool adc_snapshot(enum local_adc_channel channel, uint32_t samples, char *answer,
                         size_t capacity)
{
    uint32_t min_raw = 4095u, max_raw = 0u, sum = 0u, mid = 0u;
    uint32_t i;
    const char *name = channel == 0u ? "dummy" : (channel == 1u ? "line" : "ctrl");
    adc_select_input(channel);
    (void)adc_read();
    for (i = 0u; i < samples; ++i)
    {
        uint32_t raw = adc_read();
        if (raw < min_raw)
        {
            min_raw = raw;
        }
        if (raw > max_raw)
        {
            max_raw = raw;
        }
        sum += raw;
        if (raw * 3300u > 450u * 4095u && raw * 3300u < 1350u * 4095u)
        {
            ++mid;
        }
    }
    return fits(snprintf(answer, capacity,
                         "{\"ok\":true,\"channel\":\"%s\",\"samples\":%u,"
                         "\"min_mv\":%u,\"mean_mv\":%u,\"max_mv\":%u,\"mid_ppm\":%u,"
                         "\"vref_assumed_mv\":3300}",
                         name, (unsigned)samples, (unsigned)(min_raw * 3300u / 4095u),
                         (unsigned)(sum * 3300u / (4095u * samples)),
                         (unsigned)(max_raw * 3300u / 4095u), (unsigned)(mid * 1000000u / samples)),
                capacity);
}

bool pico_ops_dispatch(void *context, unsigned action, uint32_t a, uint32_t b, char *answer,
                       size_t capacity)
{
    (void)context;
    if (action == BRIDGE_LOCAL_GPIO)
    {
        return gpio_snapshot(answer, capacity);
    }
    if (action >= BRIDGE_LOCAL_ADC_DUMMY && action <= BRIDGE_LOCAL_ADC_CTRL)
    {
        return adc_snapshot((enum local_adc_channel)(action - BRIDGE_LOCAL_ADC_DUMMY), a, answer,
                            capacity);
    }
    if (action == BRIDGE_LOCAL_PWM_OFF)
    {
        pwm_off();
        return fits(snprintf(answer, capacity, "{\"ok\":true,\"pwm\":\"off\"}"), capacity);
    }
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    if (action == BRIDGE_LOCAL_OBSERVER_ARM)
    {
        return pico_observer_arm(a, b) && pico_observer_status_json(answer, capacity);
    }
    if (action == BRIDGE_LOCAL_OBSERVER_SNAPSHOT)
    {
        return pico_observer_snapshot(a, b) && pico_observer_status_json(answer, capacity);
    }
    if (action == BRIDGE_LOCAL_OBSERVER_STATUS)
    {
        return pico_observer_status_json(answer, capacity);
    }
    if (action == BRIDGE_LOCAL_OBSERVER_CANCEL)
    {
        pico_observer_cancel();
        return pico_observer_status_json(answer, capacity);
    }
    if (action == BRIDGE_LOCAL_OBSERVER_RAW_PAGE)
    {
        return pico_observer_raw_page_json(a, b, answer, capacity);
    }
    if (action == BRIDGE_LOCAL_OBSERVER_EDGE_PAGE)
    {
        return pico_observer_edge_page_json(a, b, answer, capacity);
    }
#else
    (void)b;
#endif
    return false;
}
