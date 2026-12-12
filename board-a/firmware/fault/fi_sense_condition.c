#include "fi_sense_condition.h"

#include <stddef.h>

int fi_sense_condition_valid(const struct fi_sense_condition *condition)
{
    if ((condition == NULL) || (condition->mode < (uint32_t)FI_SENSE_INSIDE) ||
        (condition->mode > (uint32_t)FI_SENSE_AT_MOST) ||
        (condition->minimum_mv > condition->maximum_mv) || (condition->maximum_mv > 7200u))
    {
        return 0;
    }
    return 1;
}

int fi_sense_condition_match(const struct fi_sense_condition *condition, uint32_t measured_mv)
{
    if ((fi_sense_condition_valid(condition) == 0) || (measured_mv > 7200u))
    {
        return 0;
    }
    if (condition->mode == (uint32_t)FI_SENSE_INSIDE)
    {
        return (measured_mv >= condition->minimum_mv) && (measured_mv <= condition->maximum_mv);
    }
    if (condition->mode == (uint32_t)FI_SENSE_OUTSIDE)
    {
        return (measured_mv < condition->minimum_mv) || (measured_mv > condition->maximum_mv);
    }
    if (condition->mode == (uint32_t)FI_SENSE_AT_LEAST)
    {
        return measured_mv >= condition->minimum_mv;
    }
    return measured_mv <= condition->maximum_mv;
}
