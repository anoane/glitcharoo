#ifndef BOARD_A_FAULT_FI_SENSE_CONDITION_H
#define BOARD_A_FAULT_FI_SENSE_CONDITION_H

#include <stdint.h>

enum fi_sense_condition_mode
{
    FI_SENSE_INSIDE = 1,
    FI_SENSE_OUTSIDE = 2,
    FI_SENSE_AT_LEAST = 3,
    FI_SENSE_AT_MOST = 4
};

struct fi_sense_condition
{
    uint32_t mode;
    uint32_t minimum_mv;
    uint32_t maximum_mv;
};

/* The condition describes an observation, never a commanded rail voltage. */
int fi_sense_condition_valid(const struct fi_sense_condition *condition);
int fi_sense_condition_match(const struct fi_sense_condition *condition, uint32_t measured_mv);

#endif
