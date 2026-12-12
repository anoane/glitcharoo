#ifndef BOARD_A_FAULT_FI_PMBUS_I2C1_ADAPTER_H
#define BOARD_A_FAULT_FI_PMBUS_I2C1_ADAPTER_H

#include "fi_pmbus_actuator.h"

/* Bind an already opened I2C1 bus. Board A exposes this peripheral on PA15
   (SCL) and PB7 (SDA), which requires cable rerouting from PB10/PB11. */
void fi_pmba_bind_stm32_i2c1(struct fi_pmba_bus *destination, struct fi_i2c1_bus *bus);

#endif
