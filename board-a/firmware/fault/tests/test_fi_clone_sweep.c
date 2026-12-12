#include "fi_clone_sweep.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    struct fi_clone_train_plan base;
    struct fi_clone_train_plan candidate;
    struct fi_clone_sweep_axis axes[2];
    struct fi_clone_sweep sweep;

    base.delta_counts = 400;
    base.delay_ms = 100u;
    base.width_ms = 100u;
    base.interval_ms = 100u;
    base.count = 2u;
    base.lease_ms = 700u;
    axes[0].field = FI_CLONE_SWEEP_DELTA;
    axes[0].first = -400;
    axes[0].step = 800;
    axes[0].choices = 2u;
    axes[1].field = FI_CLONE_SWEEP_DELAY;
    axes[1].first = 100;
    axes[1].step = 20;
    axes[1].choices = 3u;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_OK);
    assert(sweep.total == 6u);
    assert(fi_clone_sweep_get(&sweep, 0u, &candidate) == FI_CLONE_SWEEP_OK);
    assert(candidate.delta_counts == -400 && candidate.delay_ms == 100u);
    assert(fi_clone_sweep_get(&sweep, 1u, &candidate) == FI_CLONE_SWEEP_OK);
    assert(candidate.delta_counts == 400 && candidate.delay_ms == 100u);
    assert(fi_clone_sweep_get(&sweep, 4u, &candidate) == FI_CLONE_SWEEP_OK);
    assert(candidate.delta_counts == -400 && candidate.delay_ms == 140u);
    assert(fi_clone_sweep_get(&sweep, 6u, &candidate) == FI_CLONE_SWEEP_INDEX);
    axes[1].field = FI_CLONE_SWEEP_DELTA;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_INVALID);
    axes[1].field = FI_CLONE_SWEEP_DELAY;
    axes[0].first = -400;
    axes[0].step = 400;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_BAD_PLAN);
    axes[0].step = 800;
    axes[0].choices = 65u;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_INVALID);
    axes[0].choices = 2u;
    axes[1].choices = 33u;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_TOO_LARGE);
    axes[1].choices = 3u;
    axes[1].field = FI_CLONE_SWEEP_WIDTH;
    axes[1].first = 100;
    axes[1].step = 400;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_BAD_PLAN);
    assert(fi_clone_sweep_init(NULL, &base, axes, 2u) == FI_CLONE_SWEEP_NULL);
    (void)puts("fi_clone_sweep C89 tests passed");
    return 0;
}
