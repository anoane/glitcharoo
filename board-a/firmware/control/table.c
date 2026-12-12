/* The three V6.1 table helpers used by playback, kept local to this target. */
#include "lab.h"

#include <stddef.h>

bool lab_table_begin(struct lab_table *table, uint32_t length)
{
    uint32_t index;

    if (table == NULL || length < 2u || length > LAB_TABLE_MAX)
    {
        return false;
    }
    table->length = length;
    for (index = 0u; index < LAB_TABLE_MAX; index++)
    {
        table->written[index] = false;
        table->values[index] = 0u;
    }
    return true;
}

bool lab_table_set(struct lab_table *table, uint32_t index, uint32_t value)
{
    if (table == NULL || table->length > LAB_TABLE_MAX || index >= table->length ||
        value > LAB_ADC_MAX)
    {
        return false;
    }
    table->values[index] = (uint16_t)value;
    table->written[index] = true;
    return true;
}

bool lab_table_ready(const struct lab_table *table)
{
    uint32_t index;

    if (table == NULL || table->length < 2u || table->length > LAB_TABLE_MAX)
    {
        return false;
    }
    for (index = 0u; index < table->length; index++)
    {
        if (!table->written[index])
        {
            return false;
        }
    }
    return true;
}
