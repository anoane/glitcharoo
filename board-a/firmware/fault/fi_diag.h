#ifndef BOARD_A_FAULT_FI_DIAG_H
#define BOARD_A_FAULT_FI_DIAG_H

#include <stdint.h>

#define FI_DIAG_CAPACITY 32u
#define FI_DIAG_PAGE_SIZE 8u

enum fi_diag_state
{
    FI_DIAG_EMPTY = 0,
    FI_DIAG_READY = 1,
    FI_DIAG_RUNNING = 2,
    FI_DIAG_COMPLETE = 3,
    FI_DIAG_CANCELLED = 4,
    FI_DIAG_STALE = 5,
    FI_DIAG_UNAVAILABLE = 6
};

enum fi_diag_due_result
{
    FI_DIAG_WAIT = 0,
    FI_DIAG_SAMPLE_DUE = 1,
    FI_DIAG_TERMINAL = 2
};

struct fi_diag_config
{
    uint32_t interval_ms;
    uint32_t expected;
    uint32_t low_code;
    uint32_t high_code;
};

struct fi_diag_sample
{
    uint32_t tick_ms;
    uint32_t code;
};

struct fi_diag_observation
{
    uint32_t tick_ms;
    uint32_t code;
    int valid;
};

struct fi_diag
{
    struct fi_diag_config config;
    struct fi_diag_sample samples[FI_DIAG_CAPACITY];
    uint32_t id;
    uint32_t count;
    uint32_t started_ms;
    uint32_t below;
    uint32_t above;
    uint32_t crc;
    enum fi_diag_state state;
};

/* A finite, volatile, raw ADC-code recorder. It owns no peripheral or output.
   The caller alone admits a disarmed ADC3 SENSE capture and supplies actual
   measured ticks and checked conversion results. No sample is fabricated. */
void fi_diag_init(struct fi_diag *diag);
int fi_diag_configure(struct fi_diag *diag, const struct fi_diag_config *config);
int fi_diag_start(struct fi_diag *diag, uint32_t now_ms);
enum fi_diag_due_result fi_diag_due(struct fi_diag *diag, uint32_t now_ms);
int fi_diag_submit(struct fi_diag *diag, const struct fi_diag_observation *observation);
int fi_diag_cancel(struct fi_diag *diag);
int fi_diag_unavailable(struct fi_diag *diag);
int fi_diag_page(const struct fi_diag *diag, uint32_t page, uint32_t *first, uint32_t *count);
const char *fi_diag_state_name(enum fi_diag_state state);

#endif
