#include "fi_sense_condition.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

int main(void)
{
    struct fi_sense_condition condition;
    uint32_t mode;

    assert(fi_sense_condition_valid(NULL) == 0);
    assert(fi_sense_condition_match(NULL, 1000u) == 0);
    condition.minimum_mv = 900u;
    condition.maximum_mv = 1100u;
    for (mode = (uint32_t)FI_SENSE_INSIDE; mode <= (uint32_t)FI_SENSE_AT_MOST; ++mode)
    {
        condition.mode = mode;
        assert(fi_sense_condition_valid(&condition) != 0);
    }
    condition.mode = (uint32_t)FI_SENSE_INSIDE;
    assert(fi_sense_condition_match(&condition, 899u) == 0);
    assert(fi_sense_condition_match(&condition, 900u) != 0);
    assert(fi_sense_condition_match(&condition, 1100u) != 0);
    assert(fi_sense_condition_match(&condition, 1101u) == 0);
    condition.mode = (uint32_t)FI_SENSE_OUTSIDE;
    assert(fi_sense_condition_match(&condition, 899u) != 0);
    assert(fi_sense_condition_match(&condition, 900u) == 0);
    assert(fi_sense_condition_match(&condition, 1100u) == 0);
    assert(fi_sense_condition_match(&condition, 1101u) != 0);
    condition.mode = (uint32_t)FI_SENSE_AT_LEAST;
    assert(fi_sense_condition_match(&condition, 899u) == 0);
    assert(fi_sense_condition_match(&condition, 900u) != 0);
    condition.mode = (uint32_t)FI_SENSE_AT_MOST;
    assert(fi_sense_condition_match(&condition, 1100u) != 0);
    assert(fi_sense_condition_match(&condition, 1101u) == 0);
    assert(fi_sense_condition_match(&condition, 7201u) == 0);
    condition.minimum_mv = 1200u;
    assert(fi_sense_condition_valid(&condition) == 0);
    condition.minimum_mv = 0u;
    condition.maximum_mv = 7201u;
    assert(fi_sense_condition_valid(&condition) == 0);
    condition.maximum_mv = 7200u;
    condition.mode = 0u;
    assert(fi_sense_condition_valid(&condition) == 0);
    condition.mode = 5u;
    assert(fi_sense_condition_valid(&condition) == 0);
    return 0;
}
