#include "fi_clone_train.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static struct fi_clone_train_plan valid_plan(void)
{
    struct fi_clone_train_plan plan;

    plan.delta_counts = 400;
    plan.delay_ms = 2u;
    plan.width_ms = 3u;
    plan.interval_ms = 2u;
    plan.count = 3u;
    plan.lease_ms = 100u;
    return plan;
}

static void test_validation(void)
{
    struct fi_clone_train train;
    struct fi_clone_train_plan plan;

    plan = valid_plan();
    assert(!fi_clone_train_prepare(NULL, &plan));
    assert(!fi_clone_train_prepare(&train, NULL));
    plan.delta_counts = 95;
    assert(!fi_clone_train_prepare(&train, &plan));
    plan.delta_counts = -96;
    assert(fi_clone_train_prepare(&train, &plan));
    plan = valid_plan();
    plan.interval_ms = 0u;
    assert(!fi_clone_train_prepare(&train, &plan));
    plan = valid_plan();
    plan.count = FI_CLONE_TRAIN_MAX_COUNT + 1u;
    assert(!fi_clone_train_prepare(&train, &plan));
    plan = valid_plan();
    plan.lease_ms = 15u;
    assert(!fi_clone_train_prepare(&train, &plan));
    plan = valid_plan();
    plan.delay_ms = 4000u;
    plan.width_ms = 4000u;
    plan.interval_ms = 4000u;
    plan.count = FI_CLONE_TRAIN_MAX_COUNT;
    assert(!fi_clone_train_prepare(&train, &plan));
}

static void test_three_windows_and_wrap(void)
{
    struct fi_clone_train train;
    struct fi_clone_train_plan plan;
    uint32_t start;

    plan = valid_plan();
    assert(fi_clone_train_prepare(&train, &plan));
    start = UINT32_MAX - 2u;
    assert(fi_clone_train_begin(&train, start));
    assert(fi_clone_train_tick(&train, start) == FI_CLONE_TRAIN_WAIT);
    assert(fi_clone_train_tick(&train, start + 1u) == FI_CLONE_TRAIN_WAIT);
    assert(fi_clone_train_tick(&train, start + 2u) == FI_CLONE_TRAIN_APPLY);
    assert(fi_clone_train_tick(&train, start + 4u) == FI_CLONE_TRAIN_WAIT);
    assert(fi_clone_train_tick(&train, start + 5u) == FI_CLONE_TRAIN_RESTORE);
    assert(train.completed == 1u);
    assert(fi_clone_train_tick(&train, start + 7u) == FI_CLONE_TRAIN_APPLY);
    assert(fi_clone_train_tick(&train, start + 10u) == FI_CLONE_TRAIN_RESTORE);
    assert(fi_clone_train_tick(&train, start + 12u) == FI_CLONE_TRAIN_APPLY);
    assert(fi_clone_train_tick(&train, start + 15u) == FI_CLONE_TRAIN_DONE);
    assert(train.completed == 3u);
    assert(train.phase == FI_CLONE_TRAIN_COMPLETE);
    assert(!train.active);
    assert(fi_clone_train_tick(&train, start + 16u) == FI_CLONE_TRAIN_WAIT);
}

static void test_late_tick_and_cancel(void)
{
    struct fi_clone_train train;
    struct fi_clone_train_plan plan;

    plan = valid_plan();
    assert(fi_clone_train_prepare(&train, &plan));
    assert(fi_clone_train_begin(&train, 100u));
    assert(fi_clone_train_tick(&train, 104u) == FI_CLONE_TRAIN_ERROR);
    assert(train.phase == FI_CLONE_TRAIN_FAULT);
    assert(!train.active);
    assert(fi_clone_train_prepare(&train, &plan));
    assert(fi_clone_train_begin(&train, 200u));
    fi_clone_train_cancel(&train);
    assert(fi_clone_train_tick(&train, 202u) == FI_CLONE_TRAIN_WAIT);
    assert(train.phase == FI_CLONE_TRAIN_IDLE);
}

int main(void)
{
    test_validation();
    test_three_windows_and_wrap();
    test_late_tick_and_cancel();
    puts("fi_clone_train C89 tests passed");
    return 0;
}
