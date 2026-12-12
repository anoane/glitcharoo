/* STM32G474CEU6 only. One internal temperature recording after reset. */
#include "observation.h"

/* Fixed linker symbols, with no arbitrary address or channel API. */
extern volatile unsigned int adc_clock;
extern volatile unsigned int adc_common;
extern volatile unsigned int adc_control;
extern volatile unsigned int adc_status;
extern volatile unsigned int adc_sampling;
extern volatile unsigned int adc_sequence;
extern volatile const unsigned int adc_result;
extern volatile unsigned int tick_control;
extern volatile unsigned int tick_reload;
extern volatile unsigned int tick_current;

extern volatile unsigned int published_length;
extern volatile unsigned int boot_number;
extern volatile unsigned int boot_inverse;
extern volatile unsigned char published_bytes[OBS_MAX_BYTES];

#define ADC_CLOCK_BIT 0x2000U
#define REGULATOR 0x10000000U
#define CALIBRATE 0x80000000U
#define ADC_ENABLE 1U
#define ADC_START 4U
#define ADC_READY 1U
#define ADC_DONE 4U
#define COUNT_FLAG 0x10000U
#define WAIT_BUDGET 50000U
#define SAMPLE_COUNT 16U
#define STEP_MS 10U

void temperature_reset(void);
void temperature_fault(void);

extern void idle_until_reset(void);

static unsigned int next_recording(void)
{
    const unsigned int retained = boot_number;
    const unsigned int inverse = boot_inverse;
    unsigned int id = 1U;
    if ((retained == (~inverse)) && (retained < 0xFFFFFFFFU))
    {
        id = retained + 1U;
    }
    boot_number = id;
    boot_inverse = ~id;
    return id;
}

static unsigned int wait_ticks(unsigned int ticks)
{
    unsigned int left = ticks;
    unsigned int budget = WAIT_BUDGET;
    while ((left != 0U) && (budget != 0U))
    {
        const unsigned int status = tick_control;
        if ((status & COUNT_FLAG) != 0U)
        {
            --left;
            budget = WAIT_BUDGET;
        }
        else
        {
            --budget;
        }
    }
    return left;
}

static unsigned int wait_adc(unsigned int mask)
{
    unsigned int budget = WAIT_BUDGET;
    unsigned int value = adc_status;
    while (((value & mask) == 0U) && (budget != 0U))
    {
        --budget;
        value = adc_status;
    }
    return value & mask;
}

static unsigned int prepare_sensor(void)
{
    unsigned int value;
    unsigned int ready = 0U;
    adc_clock |= ADC_CLOCK_BIT;
    value = adc_clock;
    if ((value & ADC_CLOCK_BIT) != 0U)
    {
        /* HCLK/2, internal temperature sensor. No external channels. */
        adc_control = 0U;
        adc_control = REGULATOR;
        adc_common = 0x00820000U;
        if (wait_ticks(2U) == 0U)
        {
            unsigned int budget = WAIT_BUDGET;
            adc_control = REGULATOR | CALIBRATE;
            value = adc_control;
            while (((value & CALIBRATE) != 0U) && (budget != 0U))
            {
                --budget;
                value = adc_control;
            }
            if ((value & CALIBRATE) == 0U)
            {
                /* ADC1 internal channel 16, longest sample interval. */
                adc_sampling = 0x001C0000U;
                adc_sequence = 0x00000400U;
                adc_status = ADC_READY;
                adc_control = REGULATOR | ADC_ENABLE;
                ready = wait_adc(ADC_READY);
            }
        }
    }
    return ready;
}

static void acquire(obs_record *record)
{
    unsigned int index;
    unsigned int available = prepare_sensor();
    for (index = 0U; index < SAMPLE_COUNT; ++index)
    {
        if (available != 0U)
        {
            available = 0U;
            if (wait_ticks(STEP_MS) == 0U)
            {
                adc_control = REGULATOR | ADC_ENABLE | ADC_START;
                if (wait_adc(ADC_DONE) != 0U)
                {
                    obs_sample sample;
                    sample.tick_ms = index * STEP_MS;
                    sample.code = adc_result;
                    if (obs_append(record, sample) == OBS_OPEN)
                    {
                        available = 1U;
                    }
                }
            }
        }
    }
    if (available == 0U)
    {
        (void)obs_end(record, OBS_UNAVAILABLE);
    }
    else
    {
        (void)obs_end(record, OBS_COMPLETE);
    }
}

void temperature_reset(void)
{
    obs_record record;
    unsigned int i;
    published_length = 0U;
    (void)obs_begin(&record, next_recording());
    /* Reset clock HSI16. SysTick uses core clock with interrupts disabled. */
    tick_reload = 15999U;
    tick_current = 0U;
    tick_control = 5U;
    acquire(&record);
    tick_control = 0U;
    for (i = 0U; i < OBS_MAX_BYTES; ++i)
    {
        published_bytes[i] = record.bytes[i];
    }
    published_length = record.length;
    idle_until_reset();
}

void temperature_fault(void)
{
    published_length = 0U;
    idle_until_reset();
}
