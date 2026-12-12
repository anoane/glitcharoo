#include "fi_stm32_i2c1.h"

#include "stm32g474xx.h"

#include <stddef.h>
#include <stdint.h>

#define FI_I2C1_SCL_PIN 15u
#define FI_I2C1_SDA_PIN 7u
#define FI_I2C1_MAX_BYTES 32u
#define FI_I2C1_ERROR_FLAGS                                                                        \
    (I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR | I2C_ISR_TIMEOUT | I2C_ISR_NACKF)
#define FI_I2C1_CLEAR_FLAGS                                                                        \
    (I2C_ICR_NACKCF | I2C_ICR_STOPCF | I2C_ICR_BERRCF | I2C_ICR_ARLOCF | I2C_ICR_OVRCF |           \
     I2C_ICR_TIMOUTCF)

static struct fi_i2c1_bus *fi_i2c1_owner;

static void fi_i2c1_release_pins(void)
{
    GPIOA->MODER &= ~(3u << (FI_I2C1_SCL_PIN * 2u));
    GPIOB->MODER &= ~(3u << (FI_I2C1_SDA_PIN * 2u));
}

static enum fi_i2c1_status fi_i2c1_wait(struct fi_i2c1_bus *bus, uint32_t flag, uint32_t *remaining)
{
    uint32_t isr;
    uint32_t budget;

    budget = *remaining;
    while (budget != 0u)
    {
        isr = I2C1->ISR;
        /* Success is common and the hardware flag is polled repeatedly. Keep
           the shared budget and diagnostic ISR out of that inner loop while
           still giving every error flag priority over the requested flag. */
        if ((isr & FI_I2C1_ERROR_FLAGS) == 0u)
        {
            if ((isr & flag) != 0u)
            {
                *remaining = budget;
                bus->last_isr = isr;
                return FI_I2C1_OK;
            }
        }
        else
        {
            *remaining = budget;
            bus->last_isr = isr;
            if ((isr & I2C_ISR_BERR) != 0u)
            {
                return FI_I2C1_BUS_ERROR;
            }
            if ((isr & I2C_ISR_ARLO) != 0u)
            {
                return FI_I2C1_ARBITRATION;
            }
            if ((isr & I2C_ISR_OVR) != 0u)
            {
                return FI_I2C1_OVERRUN;
            }
            if ((isr & I2C_ISR_TIMEOUT) != 0u)
            {
                return FI_I2C1_TIMEOUT;
            }
            return FI_I2C1_NACK;
        }
        budget--;
    }
    *remaining = 0u;
    bus->last_isr = I2C1->ISR;
    return FI_I2C1_TIMEOUT;
}

static enum fi_i2c1_status fi_i2c1_finish(struct fi_i2c1_bus *bus, enum fi_i2c1_status result,
                                          uint32_t *remaining)
{
    uint32_t isr;

    if (result == FI_I2C1_OK)
    {
        result = fi_i2c1_wait(bus, I2C_ISR_STOPF, remaining);
    }
    if (result != FI_I2C1_OK)
    {
        isr = I2C1->ISR;
        if (((isr & I2C_ISR_BUSY) != 0u) && ((isr & I2C_ISR_STOPF) == 0u) &&
            ((isr & I2C_ISR_ARLO) == 0u))
        {
            I2C1->CR2 |= I2C_CR2_STOP;
        }
        while ((*remaining != 0u) && ((I2C1->ISR & I2C_ISR_BUSY) != 0u))
        {
            *remaining -= 1u;
        }
    }
    bus->last_isr = I2C1->ISR;
    I2C1->ICR = FI_I2C1_CLEAR_FLAGS;
    bus->in_transaction = 0u;
    if ((bus->last_isr & I2C_ISR_BUSY) != 0u)
    {
        fi_stm32_i2c1_close(bus);
        return FI_I2C1_BUSY;
    }
    return result;
}

static enum fi_i2c1_status fi_i2c1_preflight(const struct fi_i2c1_bus *bus, uint8_t address_7bit,
                                             const uint8_t *bytes, uint32_t length)
{
    if ((bus == NULL) || (bytes == NULL))
    {
        return FI_I2C1_NULL;
    }
    if ((address_7bit < 3u) || (address_7bit > 0x77u) || (length == 0u) ||
        (length > FI_I2C1_MAX_BYTES))
    {
        return FI_I2C1_PARAMETER;
    }
    if ((fi_i2c1_owner != bus) || (bus->active == 0u))
    {
        return FI_I2C1_DISABLED;
    }
    if ((bus->in_transaction != 0u) || ((I2C1->ISR & I2C_ISR_BUSY) != 0u))
    {
        return FI_I2C1_BUSY;
    }
    return FI_I2C1_OK;
}

enum fi_i2c1_status fi_stm32_i2c1_open(struct fi_i2c1_bus *bus, uint32_t timingr,
                                       uint32_t poll_budget)
{
    if (bus == NULL)
    {
        return FI_I2C1_NULL;
    }
    if (fi_i2c1_owner != NULL)
    {
        return FI_I2C1_BUSY;
    }
    if ((timingr == 0u) || ((timingr & I2C_TIMINGR_SCLL) < 3u) ||
        (((timingr & I2C_TIMINGR_SCLH) >> I2C_TIMINGR_SCLH_Pos) < 3u) ||
        ((timingr & I2C_TIMINGR_SCLDEL) == 0u) || (poll_budget < 1000u) ||
        (poll_budget > 10000000u) || ((RCC->CFGR & RCC_CFGR_PPRE1) != 0u))
    {
        return FI_I2C1_PARAMETER;
    }
    bus->poll_budget = poll_budget;
    bus->last_isr = 0u;
    bus->active = 0u;
    bus->in_transaction = 0u;
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN;
    (void)RCC->AHB2ENR;
    fi_i2c1_release_pins();
    GPIOA->PUPDR &= ~(3u << (FI_I2C1_SCL_PIN * 2u));
    GPIOB->PUPDR &= ~(3u << (FI_I2C1_SDA_PIN * 2u));
    if (((GPIOA->IDR & (1u << FI_I2C1_SCL_PIN)) == 0u) ||
        ((GPIOB->IDR & (1u << FI_I2C1_SDA_PIN)) == 0u))
    {
        return FI_I2C1_BUSY;
    }
    GPIOA->OTYPER |= 1u << FI_I2C1_SCL_PIN;
    GPIOB->OTYPER |= 1u << FI_I2C1_SDA_PIN;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(15u << 28u)) | (4u << 28u);
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~(15u << 28u)) | (4u << 28u);
    GPIOA->MODER =
        (GPIOA->MODER & ~(3u << (FI_I2C1_SCL_PIN * 2u))) | (2u << (FI_I2C1_SCL_PIN * 2u));
    GPIOB->MODER =
        (GPIOB->MODER & ~(3u << (FI_I2C1_SDA_PIN * 2u))) | (2u << (FI_I2C1_SDA_PIN * 2u));
    RCC->CCIPR &= ~RCC_CCIPR_I2C1SEL;
    RCC->APB1ENR1 |= RCC_APB1ENR1_I2C1EN;
    (void)RCC->APB1ENR1;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_I2C1RST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_I2C1RST;
    I2C1->CR1 = 0u;
    I2C1->TIMINGR = timingr;
    I2C1->ICR = FI_I2C1_CLEAR_FLAGS;
    I2C1->CR1 = I2C_CR1_PE;
    if ((I2C1->ISR & I2C_ISR_BUSY) != 0u)
    {
        I2C1->CR1 = 0u;
        fi_i2c1_release_pins();
        return FI_I2C1_BUSY;
    }
    bus->active = 1u;
    fi_i2c1_owner = bus;
    return FI_I2C1_OK;
}

void fi_stm32_i2c1_close(struct fi_i2c1_bus *bus)
{
    if ((bus == NULL) || (fi_i2c1_owner != bus))
    {
        return;
    }
    I2C1->CR1 = 0u;
    I2C1->ICR = FI_I2C1_CLEAR_FLAGS;
    fi_i2c1_release_pins();
    bus->active = 0u;
    bus->in_transaction = 0u;
    fi_i2c1_owner = NULL;
}

enum fi_i2c1_status fi_stm32_i2c1_write(struct fi_i2c1_bus *bus, uint8_t address_7bit,
                                        const uint8_t *bytes, uint32_t length)
{
    enum fi_i2c1_status result;
    uint32_t remaining;
    uint32_t index;

    result = fi_i2c1_preflight(bus, address_7bit, bytes, length);
    if (result != FI_I2C1_OK)
    {
        return result;
    }
    bus->in_transaction = 1u;
    remaining = bus->poll_budget;
    I2C1->ICR = FI_I2C1_CLEAR_FLAGS;
    I2C1->CR2 = ((uint32_t)address_7bit << 1u) | (length << I2C_CR2_NBYTES_Pos) | I2C_CR2_AUTOEND |
                I2C_CR2_START;
    for (index = 0u; index < length; ++index)
    {
        result = fi_i2c1_wait(bus, I2C_ISR_TXIS, &remaining);
        if (result != FI_I2C1_OK)
        {
            break;
        }
        I2C1->TXDR = bytes[index];
    }
    return fi_i2c1_finish(bus, result, &remaining);
}

enum fi_i2c1_status fi_stm32_i2c1_read_register(struct fi_i2c1_bus *bus,
                                                const struct fi_i2c1_register *target,
                                                uint8_t *bytes, uint32_t length)
{
    enum fi_i2c1_status result;
    uint32_t remaining;
    uint32_t index;

    if (target == NULL)
    {
        return FI_I2C1_NULL;
    }
    result = fi_i2c1_preflight(bus, target->address_7bit, bytes, length);
    if (result != FI_I2C1_OK)
    {
        return result;
    }
    bus->in_transaction = 1u;
    remaining = bus->poll_budget;
    I2C1->ICR = FI_I2C1_CLEAR_FLAGS;
    I2C1->CR2 = ((uint32_t)target->address_7bit << 1u) | (1u << I2C_CR2_NBYTES_Pos) | I2C_CR2_START;
    result = fi_i2c1_wait(bus, I2C_ISR_TXIS, &remaining);
    if (result == FI_I2C1_OK)
    {
        I2C1->TXDR = target->command;
        result = fi_i2c1_wait(bus, I2C_ISR_TC, &remaining);
    }
    if (result == FI_I2C1_OK)
    {
        I2C1->CR2 = ((uint32_t)target->address_7bit << 1u) | (length << I2C_CR2_NBYTES_Pos) |
                    I2C_CR2_RD_WRN | I2C_CR2_AUTOEND | I2C_CR2_START;
        for (index = 0u; index < length; ++index)
        {
            result = fi_i2c1_wait(bus, I2C_ISR_RXNE, &remaining);
            if (result != FI_I2C1_OK)
            {
                break;
            }
            bytes[index] = (uint8_t)(I2C1->RXDR & 0xFFu);
        }
    }
    return fi_i2c1_finish(bus, result, &remaining);
}
