#ifndef BOARD_A_FAULT_FI_PMBUS_H
#define BOARD_A_FAULT_FI_PMBUS_H

#include <stdint.h>

enum fi_pmbus_status
{
    FI_PMBUS_OK = 0,
    FI_PMBUS_NULL = 1,
    FI_PMBUS_PROFILE = 2,
    FI_PMBUS_RANGE = 3,
    FI_PMBUS_QUANTIZATION = 4,
    FI_PMBUS_PEC = 5
};

struct fi_pmbus_profile
{
    uint32_t address_7bit;
    uint32_t vout_command;
    int32_t linear16_exponent;
    uint32_t minimum_mv;
    uint32_t nominal_mv;
    uint32_t maximum_mv;
    uint32_t maximum_error_mv;
    uint32_t use_pec;
};

/* A target driver supplies the regulator-specific mode sequence and bus
   timing. These functions only encode a bounded LINEAR16 VOUT setpoint. */
enum fi_pmbus_status fi_pmbus_validate(const struct fi_pmbus_profile *profile);
enum fi_pmbus_status fi_pmbus_voltage_to_code(const struct fi_pmbus_profile *profile,
                                              uint32_t millivolts, uint16_t *code);
enum fi_pmbus_status fi_pmbus_code_to_voltage(const struct fi_pmbus_profile *profile, uint16_t code,
                                              uint32_t *millivolts);
enum fi_pmbus_status fi_pmbus_write_word(const struct fi_pmbus_profile *profile, uint16_t code,
                                         uint8_t bytes[4], uint32_t *length);
enum fi_pmbus_status fi_pmbus_check_read_word(const struct fi_pmbus_profile *profile,
                                              uint8_t command, const uint8_t bytes[3],
                                              uint16_t *code);
uint8_t fi_pmbus_pec(const uint8_t *bytes, uint32_t length);

#endif
