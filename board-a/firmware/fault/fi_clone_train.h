#ifndef BOARD_A_FAULT_FI_CLONE_TRAIN_H
#define BOARD_A_FAULT_FI_CLONE_TRAIN_H

#include <stdint.h>

#define FI_CLONE_TRAIN_MAX_COUNT 64u
#define FI_CLONE_TRAIN_MAX_LEASE_MS 30000u

enum fi_clone_train_phase
{
    FI_CLONE_TRAIN_IDLE = 0,
    FI_CLONE_TRAIN_DELAY = 1,
    FI_CLONE_TRAIN_SHIFT = 2,
    FI_CLONE_TRAIN_INTERVAL = 3,
    FI_CLONE_TRAIN_COMPLETE = 4,
    FI_CLONE_TRAIN_FAULT = 5
};

enum fi_clone_train_event
{
    FI_CLONE_TRAIN_WAIT = 0,
    FI_CLONE_TRAIN_APPLY = 1,
    FI_CLONE_TRAIN_RESTORE = 2,
    FI_CLONE_TRAIN_DONE = 3,
    FI_CLONE_TRAIN_ERROR = -1
};

struct fi_clone_train_plan
{
    int32_t delta_counts;
    uint32_t delay_ms;
    uint32_t width_ms;
    uint32_t interval_ms;
    uint32_t count;
    uint32_t lease_ms;
};

struct fi_clone_train
{
    struct fi_clone_train_plan plan;
    uint32_t start_ms;
    uint32_t boundary_ms;
    uint32_t total_ms;
    uint32_t completed;
    enum fi_clone_train_phase phase;
    int prepared;
    int active;
};

/* A train is a finite sequence of millisecond-wide shift windows. The HRTIM
   applies each selected shift to individual PWM-IN edges in hardware. */
int fi_clone_train_prepare(struct fi_clone_train *train, const struct fi_clone_train_plan *plan);
int fi_clone_train_begin(struct fi_clone_train *train, uint32_t now_ms);
enum fi_clone_train_event fi_clone_train_tick(struct fi_clone_train *train, uint32_t now_ms);
void fi_clone_train_cancel(struct fi_clone_train *train);

#endif
