#include "fi_pmbus.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_pmbus_profile profile(void)
{
    struct fi_pmbus_profile result;

    (void)memset(&result, 0, sizeof(result));
    result.address_7bit = 0x40u;
    result.vout_command = 0x21u;
    result.linear16_exponent = -9;
    result.minimum_mv = 800u;
    result.nominal_mv = 1000u;
    result.maximum_mv = 1200u;
    result.maximum_error_mv = 1u;
    result.use_pec = 1u;
    return result;
}

static void linear16_and_pec(void)
{
    struct fi_pmbus_profile config;
    uint16_t code;
    uint16_t decoded;
    uint32_t millivolts;
    uint8_t bytes[4];
    uint8_t read_bytes[3];
    uint8_t pec_input[5];
    uint32_t length;
    const uint8_t standard_text[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    const uint8_t write_example[4] = {0xB0u, 0x21u, 0x00u, 0x18u};
    const uint8_t read_example[5] = {0xB0u, 0x88u, 0xB1u, 0xCCu, 0xF9u};

    config = profile();
    assert(fi_pmbus_pec(standard_text, 9u) == 0xF4u);
    assert(fi_pmbus_pec(write_example, 4u) == 0xF8u);
    assert(fi_pmbus_pec(read_example, 5u) == 0x31u);
    assert(fi_pmbus_validate(&config) == FI_PMBUS_OK);
    assert(fi_pmbus_voltage_to_code(&config, 1000u, &code) == FI_PMBUS_OK);
    assert(code == 512u);
    assert(fi_pmbus_code_to_voltage(&config, code, &millivolts) == FI_PMBUS_OK);
    assert(millivolts == 1000u);
    assert(fi_pmbus_write_word(&config, code, bytes, &length) == FI_PMBUS_OK);
    assert(length == 4u);
    assert(bytes[0] == 0x21u);
    assert(bytes[1] == 0u);
    assert(bytes[2] == 2u);
    pec_input[0] = 0x80u;
    pec_input[1] = 0x8Bu;
    pec_input[2] = 0x81u;
    pec_input[3] = 0u;
    pec_input[4] = 2u;
    read_bytes[0] = 0u;
    read_bytes[1] = 2u;
    read_bytes[2] = fi_pmbus_pec(pec_input, 5u);
    assert(fi_pmbus_check_read_word(&config, 0x8Bu, read_bytes, &decoded) == FI_PMBUS_OK);
    assert(decoded == 512u);
    read_bytes[2] ^= 1u;
    assert(fi_pmbus_check_read_word(&config, 0x8Bu, read_bytes, &decoded) == FI_PMBUS_PEC);
    config.use_pec = 0u;
    assert(fi_pmbus_write_word(&config, code, bytes, &length) == FI_PMBUS_OK);
    assert(length == 3u);
    assert(fi_pmbus_check_read_word(&config, 0x8Bu, read_bytes, &decoded) == FI_PMBUS_OK);
    assert(fi_pmbus_write_word(&config, 65535u, bytes, &length) == FI_PMBUS_RANGE);
}

static void rejected(void)
{
    struct fi_pmbus_profile config;
    uint16_t code;

    config = profile();
    assert(fi_pmbus_voltage_to_code(&config, 700u, &code) == FI_PMBUS_RANGE);
    config.linear16_exponent = 10;
    assert(fi_pmbus_voltage_to_code(&config, 1000u, &code) == FI_PMBUS_RANGE);
    config = profile();
    config.address_7bit = 0u;
    assert(fi_pmbus_validate(&config) == FI_PMBUS_PROFILE);
    assert(fi_pmbus_voltage_to_code(NULL, 1000u, &code) == FI_PMBUS_NULL);
}

int main(void)
{
    linear16_and_pec();
    rejected();
    (void)puts("fi_pmbus C89 tests passed");
    return 0;
}
