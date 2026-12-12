#ifndef BOARD_A_FAULT_FI_PMBUS_BOARD_A_CLOCK_H
#define BOARD_A_FAULT_FI_PMBUS_BOARD_A_CLOCK_H

#include <stdint.h>

#define FI_PMBUS_BOARD_A_CLOCK_HZ 170000000u
#define FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS 170000u
#define FI_PMBUS_BOARD_A_CLOCK_MAX_MS 1200000u

/* The millisecond source must be independent of the DWT cycle counter.
   Board A uses platform millis() and DWT->CYCCNT. No interrupt or timer is
   installed by this module. The source must continue to run during an
   attempt, including restoration. */
struct fi_pmbus_board_a_clock_source
{
    void *context;
    uint32_t (*millis)(void *context);
    uint32_t (*cycles)(void *context);
    int (*cycles_enabled)(void *context);
};

enum fi_pmbus_board_a_clock_result
{
    FI_PMBUS_BOARD_A_CLOCK_OK = 0,
    FI_PMBUS_BOARD_A_CLOCK_NULL = 1,
    FI_PMBUS_BOARD_A_CLOCK_SOURCE = 2,
    FI_PMBUS_BOARD_A_CLOCK_FAULT = 3
};

struct fi_pmbus_board_a_clock_sample
{
    uint64_t ticks;
    uint32_t now_us;
};

struct fi_pmbus_board_a_clock
{
    struct fi_pmbus_board_a_clock_source source;
    uint32_t base_ms;
    uint32_t base_cycles;
    uint32_t last_ms;
    uint64_t last_ticks;
    uint32_t active;
    uint32_t fault;
};

/* Zero-initialize before init. A fault latches until the object is discarded.
   Millisecond and cycle readings are sampled together with bounded retries.
   The independent millisecond count disambiguates 32-bit cycle wraps. It
   faults when cycle time differs from millisecond time by more than 1 ms;
   shorter clock discrepancies can remain undetected temporarily. */
enum fi_pmbus_board_a_clock_result
fi_pmbus_board_a_clock_init(struct fi_pmbus_board_a_clock *clock,
                            const struct fi_pmbus_board_a_clock_source *source);
enum fi_pmbus_board_a_clock_result
fi_pmbus_board_a_clock_sample(struct fi_pmbus_board_a_clock *clock,
                              struct fi_pmbus_board_a_clock_sample *sample);
uint64_t fi_pmbus_board_a_clock_now_ticks(void *context);
uint32_t fi_pmbus_board_a_clock_now_us(void *context);

/* The fallback is only millisecond resolution. It remains available when
   DWT fails so the PMBus core can attempt bounded nominal restoration. */
uint32_t fi_pmbus_board_a_clock_fallback_us(const struct fi_pmbus_board_a_clock *clock);

/* STM32G474 binding for the existing platform millis() and DWT->CYCCNT.
   This only fills callbacks; it does not initialize or alter a peripheral. */
void fi_pmbus_board_a_clock_stm32_source(struct fi_pmbus_board_a_clock_source *source);

#endif
