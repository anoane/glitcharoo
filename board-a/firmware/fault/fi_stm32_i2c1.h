#ifndef BOARD_A_FAULT_FI_STM32_I2C1_H
#define BOARD_A_FAULT_FI_STM32_I2C1_H

#include <stdint.h>

enum fi_i2c1_status
{
    FI_I2C1_OK = 0,
    FI_I2C1_NULL = 1,
    FI_I2C1_PARAMETER = 2,
    FI_I2C1_DISABLED = 3,
    FI_I2C1_BUSY = 4,
    FI_I2C1_NACK = 5,
    FI_I2C1_TIMEOUT = 6,
    FI_I2C1_BUS_ERROR = 7,
    FI_I2C1_ARBITRATION = 8,
    FI_I2C1_OVERRUN = 9
};

struct fi_i2c1_bus
{
    uint32_t poll_budget;
    uint32_t last_isr;
    uint32_t active;
    uint32_t in_transaction;
};

struct fi_i2c1_register
{
    uint8_t address_7bit;
    uint8_t command;
};

/* PA15=SCL and PB7=SDA, AF4 open drain. External pull-ups and a common
   return are required. The caller supplies a TIMINGR value calculated for
   the measured bus rise/fall times and the 170 MHz PCLK1. This transport is
   linked into the current combined image but is never opened by its preview
   commands; a target-specific regulator profile must authorize bus use. */
enum fi_i2c1_status fi_stm32_i2c1_open(struct fi_i2c1_bus *bus, uint32_t timingr,
                                       uint32_t poll_budget);
void fi_stm32_i2c1_close(struct fi_i2c1_bus *bus);
enum fi_i2c1_status fi_stm32_i2c1_write(struct fi_i2c1_bus *bus, uint8_t address_7bit,
                                        const uint8_t *bytes, uint32_t length);
enum fi_i2c1_status fi_stm32_i2c1_read_register(struct fi_i2c1_bus *bus,
                                                const struct fi_i2c1_register *target,
                                                uint8_t *bytes, uint32_t length);

#endif
