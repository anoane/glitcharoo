#include "fi_pmbus.h"

#include <stddef.h>
#include <stdint.h>

uint8_t fi_pmbus_pec(const uint8_t *bytes, uint32_t length)
{
    uint8_t crc;
    uint32_t index;
    uint32_t bit;

    crc = 0u;
    if ((bytes == NULL) && (length != 0u))
    {
        return 0u;
    }
    for (index = 0u; index < length; ++index)
    {
        crc ^= bytes[index];
        for (bit = 0u; bit < 8u; ++bit)
        {
            if ((crc & 0x80u) != 0u)
            {
                crc = (uint8_t)((((uint32_t)crc) << 1u) ^ 0x07u);
            }
            else
            {
                crc = (uint8_t)(crc << 1u);
            }
        }
    }
    return crc;
}

enum fi_pmbus_status fi_pmbus_validate(const struct fi_pmbus_profile *profile)
{
    if (profile == NULL)
    {
        return FI_PMBUS_NULL;
    }
    if ((profile->address_7bit < 3u) || (profile->address_7bit > 0x77u) ||
        (profile->vout_command > 255u) || (profile->linear16_exponent < -16) ||
        (profile->linear16_exponent > 15) || (profile->minimum_mv == 0u) ||
        (profile->minimum_mv > profile->nominal_mv) ||
        (profile->nominal_mv > profile->maximum_mv) || (profile->maximum_mv > 30000u) ||
        (profile->maximum_error_mv > 1000u) || (profile->use_pec > 1u))
    {
        return FI_PMBUS_PROFILE;
    }
    return FI_PMBUS_OK;
}

enum fi_pmbus_status fi_pmbus_code_to_voltage(const struct fi_pmbus_profile *profile, uint16_t code,
                                              uint32_t *millivolts)
{
    uint64_t value;
    uint32_t divisor;

    if ((profile == NULL) || (millivolts == NULL))
    {
        return FI_PMBUS_NULL;
    }
    if (fi_pmbus_validate(profile) != FI_PMBUS_OK)
    {
        return FI_PMBUS_PROFILE;
    }
    if (profile->linear16_exponent < 0)
    {
        divisor = 1u << (uint32_t)(-profile->linear16_exponent);
        value = (((uint64_t)code * 1000u) + (divisor / 2u)) / divisor;
    }
    else
    {
        value = (uint64_t)code * 1000u * (1u << (uint32_t)profile->linear16_exponent);
    }
    if (value > UINT32_MAX)
    {
        return FI_PMBUS_RANGE;
    }
    *millivolts = (uint32_t)value;
    return FI_PMBUS_OK;
}

enum fi_pmbus_status fi_pmbus_voltage_to_code(const struct fi_pmbus_profile *profile,
                                              uint32_t millivolts, uint16_t *code)
{
    uint64_t numerator;
    uint64_t divisor;
    uint64_t raw;
    uint32_t actual;
    uint32_t error;
    enum fi_pmbus_status status;

    if ((profile == NULL) || (code == NULL))
    {
        return FI_PMBUS_NULL;
    }
    if (fi_pmbus_validate(profile) != FI_PMBUS_OK)
    {
        return FI_PMBUS_PROFILE;
    }
    if ((millivolts < profile->minimum_mv) || (millivolts > profile->maximum_mv))
    {
        return FI_PMBUS_RANGE;
    }
    if (profile->linear16_exponent < 0)
    {
        numerator = (uint64_t)millivolts * (1u << (uint32_t)(-profile->linear16_exponent));
        divisor = 1000u;
    }
    else
    {
        numerator = millivolts;
        divisor = (uint64_t)1000u * (1u << (uint32_t)profile->linear16_exponent);
    }
    raw = (numerator + (divisor / 2u)) / divisor;
    if ((raw == 0u) || (raw > 65535u))
    {
        return FI_PMBUS_RANGE;
    }
    status = fi_pmbus_code_to_voltage(profile, (uint16_t)raw, &actual);
    if (status != FI_PMBUS_OK)
    {
        return status;
    }
    error = actual > millivolts ? actual - millivolts : millivolts - actual;
    if (error > profile->maximum_error_mv)
    {
        return FI_PMBUS_QUANTIZATION;
    }
    *code = (uint16_t)raw;
    return FI_PMBUS_OK;
}

enum fi_pmbus_status fi_pmbus_write_word(const struct fi_pmbus_profile *profile, uint16_t code,
                                         uint8_t bytes[4], uint32_t *length)
{
    uint8_t pec_input[4];
    uint32_t millivolts;

    if ((profile == NULL) || (bytes == NULL) || (length == NULL))
    {
        return FI_PMBUS_NULL;
    }
    if (fi_pmbus_validate(profile) != FI_PMBUS_OK)
    {
        return FI_PMBUS_PROFILE;
    }
    if ((fi_pmbus_code_to_voltage(profile, code, &millivolts) != FI_PMBUS_OK) ||
        (millivolts < profile->minimum_mv) || (millivolts > profile->maximum_mv))
    {
        return FI_PMBUS_RANGE;
    }
    bytes[0] = (uint8_t)profile->vout_command;
    bytes[1] = (uint8_t)(code & 0xFFu);
    bytes[2] = (uint8_t)(code >> 8u);
    *length = 3u;
    if (profile->use_pec != 0u)
    {
        pec_input[0] = (uint8_t)(profile->address_7bit << 1u);
        pec_input[1] = bytes[0];
        pec_input[2] = bytes[1];
        pec_input[3] = bytes[2];
        bytes[3] = fi_pmbus_pec(pec_input, 4u);
        *length = 4u;
    }
    return FI_PMBUS_OK;
}

enum fi_pmbus_status fi_pmbus_check_read_word(const struct fi_pmbus_profile *profile,
                                              uint8_t command, const uint8_t bytes[3],
                                              uint16_t *code)
{
    uint8_t pec_input[5];

    if ((profile == NULL) || (bytes == NULL) || (code == NULL))
    {
        return FI_PMBUS_NULL;
    }
    if (fi_pmbus_validate(profile) != FI_PMBUS_OK)
    {
        return FI_PMBUS_PROFILE;
    }
    pec_input[0] = (uint8_t)(profile->address_7bit << 1u);
    pec_input[1] = command;
    pec_input[2] = (uint8_t)((profile->address_7bit << 1u) | 1u);
    pec_input[3] = bytes[0];
    pec_input[4] = bytes[1];
    if ((profile->use_pec != 0u) && (fi_pmbus_pec(pec_input, 5u) != bytes[2]))
    {
        return FI_PMBUS_PEC;
    }
    *code = (uint16_t)(((uint32_t)bytes[0]) | (((uint32_t)bytes[1]) << 8u));
    return FI_PMBUS_OK;
}
