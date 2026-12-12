#include "fi_stm32_flash.h"

#include "stm32g4xx.h"

#include <stddef.h>
#include <stdint.h>

#define FI_FLASH_KEY1 0x45670123u
#define FI_FLASH_KEY2 0xCDEF89ABu
#define FI_FLASH_WAIT_LOOPS 10000000u
#define FI_FLASH_RAM __attribute__((section(".ccm.text"), noinline))
#define FI_FLASH_ERRORS                                                                            \
    (FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR | FLASH_SR_SIZERR |     \
     FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR | FLASH_SR_RDERR)

static volatile struct fi_stm32_flash_diag fi_last_diag;

void fi_stm32_flash_get_diag(struct fi_stm32_flash_diag *out)
{
    if (out != NULL)
    {
        out->calls = fi_last_diag.calls;
        out->address = fi_last_diag.address;
        out->reason = fi_last_diag.reason;
        out->status = fi_last_diag.status;
        out->control = fi_last_diag.control;
        out->actual_low = fi_last_diag.actual_low;
        out->actual_high = fi_last_diag.actual_high;
    }
}

static int FI_FLASH_RAM fi_flash_wait(void)
{
    uint32_t remaining;

    remaining = FI_FLASH_WAIT_LOOPS;
    while ((FLASH->SR & FLASH_SR_BSY) != 0u)
    {
        if (remaining == 0u)
        {
            return 0;
        }
        remaining -= 1u;
    }
    return 1;
}

static uint32_t FI_FLASH_RAM fi_word(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0]) | (((uint32_t)bytes[1]) << 8u) | (((uint32_t)bytes[2]) << 16u) |
           (((uint32_t)bytes[3]) << 24u);
}

int FI_FLASH_RAM fi_stm32_program64(void *context, uint32_t address, const uint8_t bytes[8])
{
    volatile uint32_t *target;
    uint32_t low;
    uint32_t high;
    uint32_t primask;
    uint32_t cache_was_on;
    uint32_t status;
    int success;

    (void)context;
    fi_last_diag.calls += 1u;
    fi_last_diag.address = address;
    fi_last_diag.reason = 1u;
    fi_last_diag.status = FLASH->SR;
    fi_last_diag.control = FLASH->CR;
    fi_last_diag.actual_low = 0u;
    fi_last_diag.actual_high = 0u;
    if ((bytes == NULL) || (address < FI_STM32_LOG_BASE) || (address > (FI_STM32_LOG_END - 8u)) ||
        ((address & 7u) != 0u))
    {
        return 0;
    }
    target = (volatile uint32_t *)(uintptr_t)address;
    low = fi_word(&bytes[0]);
    high = fi_word(&bytes[4]);
    primask = __get_PRIMASK();
    __disable_irq();
    cache_was_on = FLASH->ACR & FLASH_ACR_DCEN;
    if (cache_was_on != 0u)
    {
        FLASH->ACR &= ~FLASH_ACR_DCEN;
    }
    success = 0;
    fi_last_diag.reason = 2u;
    if ((fi_flash_wait() != 0) && (target[0] == 0xFFFFFFFFu) && (target[1] == 0xFFFFFFFFu))
    {
        if ((FLASH->CR & FLASH_CR_LOCK) != 0u)
        {
            FLASH->KEYR = FI_FLASH_KEY1;
            FLASH->KEYR = FI_FLASH_KEY2;
        }
        if ((FLASH->CR & FLASH_CR_LOCK) == 0u)
        {
            fi_last_diag.reason = 4u;
            FLASH->SR = FI_FLASH_ERRORS | FLASH_SR_EOP;
            FLASH->CR |= FLASH_CR_PG;
            target[0] = low;
            __ISB();
            target[1] = high;
            __DSB();
            if (fi_flash_wait() != 0)
            {
                status = FLASH->SR;
                fi_last_diag.status = status;
                /* ST's HAL accepts a completed operation with no error flags
                   even when EOP is absent. The caller also checks
                   the exact doubleword and the final record CRC. */
                if ((status & FI_FLASH_ERRORS) == 0u)
                {
                    success = 1;
                }
            }
            FLASH->CR &= ~FLASH_CR_PG;
            FLASH->SR = FI_FLASH_ERRORS | FLASH_SR_EOP;
            FLASH->CR |= FLASH_CR_LOCK;
        }
        else
        {
            fi_last_diag.reason = 3u;
        }
    }
    if (cache_was_on != 0u)
    {
        FLASH->ACR |= FLASH_ACR_DCRST;
        FLASH->ACR |= FLASH_ACR_DCEN;
    }
    __set_PRIMASK(primask);
    fi_last_diag.control = FLASH->CR;
    fi_last_diag.actual_low = target[0];
    fi_last_diag.actual_high = target[1];
    if ((success == 0) || (target[0] != low) || (target[1] != high))
    {
        if (success != 0)
        {
            fi_last_diag.reason = 5u;
        }
        return 0;
    }
    fi_last_diag.reason = 0u;
    return 1;
}
