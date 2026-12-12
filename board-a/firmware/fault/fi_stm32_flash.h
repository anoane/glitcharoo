#ifndef BOARD_A_FAULT_FI_STM32_FLASH_H
#define BOARD_A_FAULT_FI_STM32_FLASH_H

#include <stdint.h>

#define FI_STM32_LOG_BASE 0x08070000u
#define FI_STM32_LOG_END 0x08080000u
#define FI_STM32_LOG_BYTES (FI_STM32_LOG_END - FI_STM32_LOG_BASE)

/* Programs one previously erased STM32G474 flash doubleword. No erase path is
   exposed to the runtime. Only the reserved journal address range is accepted. */
int fi_stm32_program64(void *context, uint32_t address, const uint8_t bytes[8]);

/* Volatile diagnostic snapshot of the most recent append attempt. Reason:
   0 success, 1 bad argument, 2 busy or not erased, 3 unlock, 4 post-write
   wait/status, 5 readback mismatch. This is diagnostic only; callers still
   treat any nonzero reason as failure. */
struct fi_stm32_flash_diag
{
    uint32_t calls;
    uint32_t address;
    uint32_t reason;
    uint32_t status;
    uint32_t control;
    uint32_t actual_low;
    uint32_t actual_high;
};

void fi_stm32_flash_get_diag(struct fi_stm32_flash_diag *out);

#endif
