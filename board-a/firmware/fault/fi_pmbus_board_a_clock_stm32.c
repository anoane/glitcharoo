#include "fi_pmbus_board_a_clock.h"

#include "stm32g474xx.h"

#include <stddef.h>
#include <stdint.h>

extern uint32_t millis(void);
extern uint32_t SystemCoreClock;

static uint32_t fi_pmbus_board_a_stm32_millis(void *context)
{
    (void)context;
    return millis();
}

static uint32_t fi_pmbus_board_a_stm32_cycles(void *context)
{
    (void)context;
    return DWT->CYCCNT;
}

static int fi_pmbus_board_a_stm32_cycles_enabled(void *context)
{
    (void)context;
    return (SystemCoreClock == FI_PMBUS_BOARD_A_CLOCK_HZ) &&
                   ((CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk) != 0u) &&
                   ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) != 0u)
               ? 1
               : 0;
}

void fi_pmbus_board_a_clock_stm32_source(struct fi_pmbus_board_a_clock_source *source)
{
    if (source == NULL)
    {
        return;
    }
    source->context = NULL;
    source->millis = fi_pmbus_board_a_stm32_millis;
    source->cycles = fi_pmbus_board_a_stm32_cycles;
    source->cycles_enabled = fi_pmbus_board_a_stm32_cycles_enabled;
}
