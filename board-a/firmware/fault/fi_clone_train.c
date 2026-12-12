#include "fi_clone_train.h"

#include <stddef.h>
#include <stdint.h>

int fi_clone_train_prepare(struct fi_clone_train *train, const struct fi_clone_train_plan *plan)
{
    uint64_t total;

    if ((train == NULL) || (plan == NULL) || (plan->delta_counts < -4096) ||
        (plan->delta_counts > 4096) || ((plan->delta_counts > -96) && (plan->delta_counts < 96)) ||
        (plan->delay_ms > 4000u) || (plan->width_ms == 0u) || (plan->width_ms > 4000u) ||
        (plan->interval_ms > 4000u) || (plan->count == 0u) ||
        (plan->count > FI_CLONE_TRAIN_MAX_COUNT) ||
        ((plan->count > 1u) && (plan->interval_ms == 0u)) || (plan->lease_ms < 100u) ||
        (plan->lease_ms > FI_CLONE_TRAIN_MAX_LEASE_MS))
    {
        return 0;
    }
    total = (uint64_t)plan->delay_ms + ((uint64_t)plan->count * plan->width_ms) +
            ((uint64_t)(plan->count - 1u) * plan->interval_ms);
    if ((total + 5u) > plan->lease_ms)
    {
        return 0;
    }
    train->plan = *plan;
    train->start_ms = 0u;
    train->boundary_ms = 0u;
    train->total_ms = (uint32_t)total;
    train->completed = 0u;
    train->phase = FI_CLONE_TRAIN_IDLE;
    train->prepared = 1;
    train->active = 0;
    return 1;
}

int fi_clone_train_begin(struct fi_clone_train *train, uint32_t now_ms)
{
    if ((train == NULL) || !train->prepared || train->active)
    {
        return 0;
    }
    train->start_ms = now_ms;
    train->boundary_ms = train->plan.delay_ms;
    train->completed = 0u;
    train->phase = FI_CLONE_TRAIN_DELAY;
    train->active = 1;
    return 1;
}

enum fi_clone_train_event fi_clone_train_tick(struct fi_clone_train *train, uint32_t now_ms)
{
    uint32_t elapsed;

    if ((train == NULL) || !train->active)
    {
        return FI_CLONE_TRAIN_WAIT;
    }
    elapsed = now_ms - train->start_ms;
    if ((elapsed >= train->plan.lease_ms) || (elapsed > train->boundary_ms + 1u))
    {
        train->active = 0;
        train->phase = FI_CLONE_TRAIN_FAULT;
        return FI_CLONE_TRAIN_ERROR;
    }
    if (elapsed < train->boundary_ms)
    {
        return FI_CLONE_TRAIN_WAIT;
    }
    if ((train->phase == FI_CLONE_TRAIN_DELAY) || (train->phase == FI_CLONE_TRAIN_INTERVAL))
    {
        train->phase = FI_CLONE_TRAIN_SHIFT;
        train->boundary_ms += train->plan.width_ms;
        return FI_CLONE_TRAIN_APPLY;
    }
    if (train->phase == FI_CLONE_TRAIN_SHIFT)
    {
        train->completed += 1u;
        if (train->completed == train->plan.count)
        {
            train->active = 0;
            train->phase = FI_CLONE_TRAIN_COMPLETE;
            return FI_CLONE_TRAIN_DONE;
        }
        train->phase = FI_CLONE_TRAIN_INTERVAL;
        train->boundary_ms += train->plan.interval_ms;
        return FI_CLONE_TRAIN_RESTORE;
    }
    train->active = 0;
    train->phase = FI_CLONE_TRAIN_FAULT;
    return FI_CLONE_TRAIN_ERROR;
}

void fi_clone_train_cancel(struct fi_clone_train *train)
{
    if (train != NULL)
    {
        if (train->active)
        {
            train->phase = FI_CLONE_TRAIN_IDLE;
        }
        train->active = 0;
    }
}
