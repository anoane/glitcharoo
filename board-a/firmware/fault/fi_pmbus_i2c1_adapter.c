#include "fi_pmbus_i2c1_adapter.h"

#include <stddef.h>
#include <stdint.h>

static enum fi_i2c1_status fi_pmba_i2c1_write(void *context, uint8_t address_7bit,
                                              const uint8_t *bytes, uint32_t length)
{
    return fi_stm32_i2c1_write((struct fi_i2c1_bus *)context, address_7bit, bytes, length);
}

static enum fi_i2c1_status fi_pmba_i2c1_read(void *context, const struct fi_i2c1_register *target,
                                             uint8_t *bytes, uint32_t length)
{
    return fi_stm32_i2c1_read_register((struct fi_i2c1_bus *)context, target, bytes, length);
}

void fi_pmba_bind_stm32_i2c1(struct fi_pmba_bus *destination, struct fi_i2c1_bus *bus)
{
    if (destination == NULL)
    {
        return;
    }
    destination->context = bus;
    if (bus == NULL)
    {
        destination->write = NULL;
        destination->read_register = NULL;
    }
    else
    {
        destination->write = fi_pmba_i2c1_write;
        destination->read_register = fi_pmba_i2c1_read;
    }
}
