#include "duty.h"

#include "playback.h"
#include <stddef.h>

#define CONNECTED_PERIOD_MIN 256u
#define CONNECTED_PERIOD_MAX 0xffdfu
#define CONNECTED_COMPARE_GUARD 96u
#define CONNECTED_DUTY_CODE_MAX 4095u

bool connected_duty_compare(uint32_t code, uint32_t period, uint32_t limit_low, uint32_t limit_high,
                            uint32_t *compare)
{
    uint32_t low;
    uint32_t high;
    uint32_t value;

    if (compare == NULL || code > CONNECTED_DUTY_CODE_MAX || period < CONNECTED_PERIOD_MIN ||
        period > CONNECTED_PERIOD_MAX)
    {
        return false;
    }

    low = limit_low > CONNECTED_COMPARE_GUARD ? limit_low : CONNECTED_COMPARE_GUARD;
    high = limit_high < period - CONNECTED_COMPARE_GUARD ? limit_high
                                                         : period - CONNECTED_COMPARE_GUARD;
    if (low > high)
    {
        return false;
    }

    value = (uint32_t)(((uint64_t)code * period + (CONNECTED_DUTY_CODE_MAX / 2u)) /
                       CONNECTED_DUTY_CODE_MAX);
    if (value < low || value > high)
    {
        return false;
    }
    *compare = value;
    return true;
}

bool connected_program_limits(const struct playback_program *program, uint32_t period,
                              uint32_t limit_low, uint32_t limit_high)
{
    uint32_t compare;
    uint32_t index;

    if (program == NULL || !program->committed || program->count == 0u ||
        program->count > PLAYBACK_SEGMENTS)
    {
        return false;
    }
    for (index = 0u; index < program->count; index++)
    {
        const struct playback_segment *segment = &program->segments[index];
        if (!segment->written ||
            !connected_duty_compare(segment->low, period, limit_low, limit_high, &compare) ||
            !connected_duty_compare(segment->high, period, limit_low, limit_high, &compare))
        {
            return false;
        }
    }
    return true;
}
