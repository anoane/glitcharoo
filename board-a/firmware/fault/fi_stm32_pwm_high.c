#include "fi_stm32_pwm_high.h"

#include "bsp.h"

#include <stddef.h>
#include <stdint.h>

#define FI_PWM_DMA_RING_SIZE 8192u
#define FI_PWM_DMA_RING_MASK (FI_PWM_DMA_RING_SIZE - 1u)
#define FI_PWM_BATCH_LIMIT 512u
#define FI_PWM_EDGE_MARGIN_TICKS 1024u

static const struct fi_stm32_pwm_high fi_pwm_high_empty = {0u};

int fi_stm32_pwm_high_start(struct fi_stm32_pwm_high *state, uint32_t minimum_ticks,
                            uint32_t maximum_ticks)
{
    if ((state == NULL) || (minimum_ticks == 0u) || (minimum_ticks > maximum_ticks) ||
        (maximum_ticks > 2046u) || cap.on || log_busy())
    {
        return 0;
    }
    *state = fi_pwm_high_empty;
    state->minimum_ticks = minimum_ticks;
    state->maximum_ticks = maximum_ticks;
    cap_start(2, 0, 0, 1, 0u);
    return cap.on != 0;
}

int fi_stm32_pwm_high_start_pattern(struct fi_stm32_pwm_high *state,
                                    const struct fi_pwm_sequence_spec *spec)
{
    if ((state == NULL) || (fi_pwm_sequence_valid(spec) == 0) ||
        (fi_stm32_pwm_high_start(state, 1u, 2046u) == 0))
    {
        return 0;
    }
    if (fi_pwm_sequence_init(&state->sequence, spec) == 0)
    {
        fi_stm32_pwm_high_stop();
        return 0;
    }
    state->sequence_mode = 1u;
    return 1;
}

void fi_stm32_pwm_high_stop(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    TIM2->CCER = 0u;
    TIM2->DIER = 0u;
    TIM2->CR1 = 0u;
    DMA1_Channel1->CCR = 0u;
    DMA1_Channel2->CCR = 0u;
    cap.on = 0;
    if (primask == 0u)
    {
        __enable_irq();
    }
}

enum fi_stm32_pwm_high_status fi_stm32_pwm_high_poll(struct fi_stm32_pwm_high *state)
{
    volatile const uint32_t *rises;
    volatile const uint32_t *falls;
    uint32_t primask;
    uint32_t flags;
    uint32_t overcapture;
    uint32_t write_rise;
    uint32_t write_fall;
    uint32_t now;
    uint32_t available_rise;
    uint32_t available_fall;
    uint32_t batch;
    uint32_t next_rise;
    uint32_t fall;
    uint32_t period;
    uint32_t high;

    if ((state == NULL) || !cap.on)
    {
        return FI_STM32_PWM_HIGH_LOSS;
    }
    rises = cap_dma_buffer(1u);
    falls = cap_dma_buffer(2u);
    if ((rises == NULL) || (falls == NULL))
    {
        state->loss |= 16u;
        return FI_STM32_PWM_HIGH_LOSS;
    }
    primask = __get_PRIMASK();
    __disable_irq();
    flags = DMA1->ISR & 0x66u;
    write_rise = (FI_PWM_DMA_RING_SIZE - DMA1_Channel1->CNDTR) & FI_PWM_DMA_RING_MASK;
    write_fall = (FI_PWM_DMA_RING_SIZE - DMA1_Channel2->CNDTR) & FI_PWM_DMA_RING_MASK;
    now = TIM2->CNT;
    overcapture = TIM2->SR & (TIM_SR_CC1OF | TIM_SR_CC2OF);
    if (primask == 0u)
    {
        __enable_irq();
    }
    DMA1->IFCR = flags;
    available_rise = (write_rise - state->read_rise) & FI_PWM_DMA_RING_MASK;
    available_fall = (write_fall - state->read_fall) & FI_PWM_DMA_RING_MASK;
    if (overcapture != 0u)
    {
        state->loss |= 1u;
    }
    if (((flags & 0x06u) == 0x06u) || ((flags & 0x60u) == 0x60u))
    {
        state->loss |= 2u;
    }
    if ((available_rise > FI_PWM_DMA_RING_SIZE / 2u) ||
        (available_fall > FI_PWM_DMA_RING_SIZE / 2u))
    {
        state->loss |= 4u;
    }
    if (state->loss != 0u)
    {
        return FI_STM32_PWM_HIGH_LOSS;
    }
    batch = 0u;
    while ((batch < FI_PWM_BATCH_LIMIT) && (available_rise != 0u))
    {
        if (state->have_rise == 0u)
        {
            state->previous_rise = rises[state->read_rise];
            state->read_rise = (state->read_rise + 1u) & FI_PWM_DMA_RING_MASK;
            state->have_rise = 1u;
            available_rise--;
        }
        while (available_fall != 0u &&
               (int32_t)(falls[state->read_fall] - state->previous_rise) < 0)
        {
            if (state->processed != 0u)
            {
                state->loss |= 8u;
                return FI_STM32_PWM_HIGH_LOSS;
            }
            state->read_fall = (state->read_fall + 1u) & FI_PWM_DMA_RING_MASK;
            available_fall--;
        }
        if ((available_rise == 0u) || (available_fall == 0u))
        {
            break;
        }
        next_rise = rises[state->read_rise];
        if ((uint32_t)(now - next_rise) < FI_PWM_EDGE_MARGIN_TICKS)
        {
            break;
        }
        fall = falls[state->read_fall];
        period = next_rise - state->previous_rise;
        high = fall - state->previous_rise;
        if ((period < 8u) || (period > 2046u) || (high == 0u) || (high >= period))
        {
            state->loss |= 8u;
            return FI_STM32_PWM_HIGH_LOSS;
        }
        state->read_rise = (state->read_rise + 1u) & FI_PWM_DMA_RING_MASK;
        state->read_fall = (state->read_fall + 1u) & FI_PWM_DMA_RING_MASK;
        state->previous_rise = next_rise;
        state->last_period = period;
        state->last_high = high;
        state->processed++;
        available_rise--;
        available_fall--;
        batch++;
        if (state->sequence_mode != 0u)
        {
            int matched = fi_pwm_sequence_feed_sample(&state->sequence, period, high);

            if (matched < 0)
            {
                state->loss |= 8u;
                return FI_STM32_PWM_HIGH_LOSS;
            }
            if (matched > 0)
            {
                return FI_STM32_PWM_HIGH_MATCH;
            }
        }
        else if ((high < state->minimum_ticks) || (high > state->maximum_ticks))
        {
            state->outside = 1u;
            state->inside_count = 0u;
        }
        else if (state->outside != 0u)
        {
            state->inside_count++;
            if (state->inside_count >= 2u)
            {
                return FI_STM32_PWM_HIGH_MATCH;
            }
        }
    }
    return FI_STM32_PWM_HIGH_WAIT;
}
