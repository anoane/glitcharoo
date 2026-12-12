#ifndef BOARD_A_FAULT_FI_MP2888B_VID_H
#define BOARD_A_FAULT_FI_MP2888B_VID_H

#include <stdint.h>

#define FI_MP2888B_REFERENCE_ADDRESS_7BIT 0x25u
#define FI_MP2888B_VOUT_COMMAND 0x21u
#define FI_MP2888B_UV_PER_CODE 6250u

enum fi_mp2888b_vid_status
{
    FI_MP2888B_VID_OK = 0,
    FI_MP2888B_VID_NULL = 1,
    FI_MP2888B_VID_PROFILE = 2,
    FI_MP2888B_VID_RANGE = 3,
    FI_MP2888B_VID_QUANTIZATION = 4,
    FI_MP2888B_VID_PEC = 5
};

/* Bounds must come from a characterized target. The VOUT_COMMAND register
   and 6.25 mV code quantum follow the cited GA100 MP2888B configuration,
   not a claim about every MP2888B board. Address is target configurable.
   This module neither selects PMBus mode nor proves the physical rail. */
struct fi_mp2888b_vid_profile
{
    uint32_t address_7bit;
    uint32_t minimum_mv;
    uint32_t nominal_mv;
    uint32_t maximum_mv;
    uint32_t maximum_step_mv;
    uint32_t maximum_quantization_error_uv;
    uint32_t use_pec;
};

enum fi_mp2888b_vid_status fi_mp2888b_vid_validate(const struct fi_mp2888b_vid_profile *profile);
enum fi_mp2888b_vid_status fi_mp2888b_vid_from_mv(const struct fi_mp2888b_vid_profile *profile,
                                                  uint32_t millivolts, uint16_t *code,
                                                  uint32_t *actual_uv);
enum fi_mp2888b_vid_status fi_mp2888b_vid_to_uv(const struct fi_mp2888b_vid_profile *profile,
                                                uint16_t code, uint32_t *actual_uv);
enum fi_mp2888b_vid_status fi_mp2888b_vid_check_step(const struct fi_mp2888b_vid_profile *profile,
                                                     uint16_t from_code, uint16_t to_code);
enum fi_mp2888b_vid_status
fi_mp2888b_vid_write_command(const struct fi_mp2888b_vid_profile *profile, uint16_t code,
                             uint8_t bytes[4], uint32_t *length);
enum fi_mp2888b_vid_status
fi_mp2888b_vid_check_command_read(const struct fi_mp2888b_vid_profile *profile,
                                  const uint8_t *bytes, uint32_t length, uint16_t *code,
                                  uint32_t *actual_uv);

#endif
