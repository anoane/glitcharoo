/* Protocol credit: dalzyu/pico-ga100vfi, commit e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c,
 * and darkmaniac7/cmp170hx-8gb-vfi-tools, commit b0af266c849d65e129e933f3aedfa16c54a12316.
 * This Board A C89 GA100-reference VOUT_COMMAND codec is rewritten.
 * MIT permission notices: ../../../THIRD_PARTY_NOTICES.md.
 */
#include "fi_mp2888b_vid.h"

#include "fi_pmbus.h"

#include <stddef.h>

enum fi_mp2888b_vid_status fi_mp2888b_vid_validate(const struct fi_mp2888b_vid_profile *profile)
{
    uint32_t nominal_uv;
    uint32_t nominal_code;
    uint32_t represented_uv;

    if (profile == NULL)
    {
        return FI_MP2888B_VID_NULL;
    }
    if ((profile->address_7bit < 8u) || (profile->address_7bit > 119u) ||
        (profile->minimum_mv == 0u) || (profile->minimum_mv > profile->nominal_mv) ||
        (profile->nominal_mv > profile->maximum_mv) || (profile->maximum_mv > 5000u) ||
        (profile->maximum_step_mv == 0u) || (profile->maximum_step_mv > 1000u) ||
        (profile->maximum_quantization_error_uv > (FI_MP2888B_UV_PER_CODE / 2u)) ||
        (profile->use_pec > 1u))
    {
        return FI_MP2888B_VID_PROFILE;
    }
    nominal_uv = profile->nominal_mv * 1000u;
    nominal_code = (nominal_uv + (FI_MP2888B_UV_PER_CODE / 2u)) / FI_MP2888B_UV_PER_CODE;
    represented_uv = nominal_code * FI_MP2888B_UV_PER_CODE;
    if ((nominal_code > 65535u) || (represented_uv < (profile->minimum_mv * 1000u)) ||
        (represented_uv > (profile->maximum_mv * 1000u)) ||
        ((represented_uv > nominal_uv) &&
         ((represented_uv - nominal_uv) > profile->maximum_quantization_error_uv)) ||
        ((nominal_uv > represented_uv) &&
         ((nominal_uv - represented_uv) > profile->maximum_quantization_error_uv)))
    {
        return FI_MP2888B_VID_PROFILE;
    }
    return FI_MP2888B_VID_OK;
}

enum fi_mp2888b_vid_status fi_mp2888b_vid_from_mv(const struct fi_mp2888b_vid_profile *profile,
                                                  uint32_t millivolts, uint16_t *code,
                                                  uint32_t *actual_uv)
{
    uint32_t requested_uv;
    uint32_t rounded_code;
    uint32_t rounded_uv;

    if ((profile == NULL) || (code == NULL) || (actual_uv == NULL))
    {
        return FI_MP2888B_VID_NULL;
    }
    if (fi_mp2888b_vid_validate(profile) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_PROFILE;
    }
    if ((millivolts < profile->minimum_mv) || (millivolts > profile->maximum_mv))
    {
        return FI_MP2888B_VID_RANGE;
    }
    requested_uv = millivolts * 1000u;
    rounded_code = (requested_uv + (FI_MP2888B_UV_PER_CODE / 2u)) / FI_MP2888B_UV_PER_CODE;
    rounded_uv = rounded_code * FI_MP2888B_UV_PER_CODE;
    if (rounded_code > 65535u)
    {
        return FI_MP2888B_VID_RANGE;
    }
    if (((rounded_uv > requested_uv) &&
         ((rounded_uv - requested_uv) > profile->maximum_quantization_error_uv)) ||
        ((requested_uv > rounded_uv) &&
         ((requested_uv - rounded_uv) > profile->maximum_quantization_error_uv)))
    {
        return FI_MP2888B_VID_QUANTIZATION;
    }
    if ((rounded_uv < (profile->minimum_mv * 1000u)) ||
        (rounded_uv > (profile->maximum_mv * 1000u)))
    {
        return FI_MP2888B_VID_RANGE;
    }
    *code = (uint16_t)rounded_code;
    *actual_uv = rounded_uv;
    return FI_MP2888B_VID_OK;
}

enum fi_mp2888b_vid_status fi_mp2888b_vid_to_uv(const struct fi_mp2888b_vid_profile *profile,
                                                uint16_t code, uint32_t *actual_uv)
{
    uint32_t voltage_uv;

    if ((profile == NULL) || (actual_uv == NULL))
    {
        return FI_MP2888B_VID_NULL;
    }
    if (fi_mp2888b_vid_validate(profile) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_PROFILE;
    }
    voltage_uv = ((uint32_t)code) * FI_MP2888B_UV_PER_CODE;
    if ((voltage_uv < profile->minimum_mv * 1000u) || (voltage_uv > profile->maximum_mv * 1000u))
    {
        return FI_MP2888B_VID_RANGE;
    }
    *actual_uv = voltage_uv;
    return FI_MP2888B_VID_OK;
}

enum fi_mp2888b_vid_status fi_mp2888b_vid_check_step(const struct fi_mp2888b_vid_profile *profile,
                                                     uint16_t from_code, uint16_t to_code)
{
    uint32_t from_uv;
    uint32_t to_uv;
    uint32_t distance_uv;

    if (profile == NULL)
    {
        return FI_MP2888B_VID_NULL;
    }
    if (fi_mp2888b_vid_validate(profile) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_PROFILE;
    }
    if ((fi_mp2888b_vid_to_uv(profile, from_code, &from_uv) != FI_MP2888B_VID_OK) ||
        (fi_mp2888b_vid_to_uv(profile, to_code, &to_uv) != FI_MP2888B_VID_OK))
    {
        return FI_MP2888B_VID_RANGE;
    }
    distance_uv = (from_uv > to_uv) ? (from_uv - to_uv) : (to_uv - from_uv);
    if (distance_uv > (profile->maximum_step_mv * 1000u))
    {
        return FI_MP2888B_VID_RANGE;
    }
    return FI_MP2888B_VID_OK;
}

enum fi_mp2888b_vid_status
fi_mp2888b_vid_write_command(const struct fi_mp2888b_vid_profile *profile, uint16_t code,
                             uint8_t bytes[4], uint32_t *length)
{
    uint8_t pec_input[4];
    uint32_t actual_uv;

    if ((profile == NULL) || (bytes == NULL) || (length == NULL))
    {
        return FI_MP2888B_VID_NULL;
    }
    if (fi_mp2888b_vid_validate(profile) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_PROFILE;
    }
    if (fi_mp2888b_vid_to_uv(profile, code, &actual_uv) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_RANGE;
    }
    bytes[0] = (uint8_t)FI_MP2888B_VOUT_COMMAND;
    bytes[1] = (uint8_t)(((uint32_t)code) & 0xFFu);
    bytes[2] = (uint8_t)(((uint32_t)code) >> 8u);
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
    (void)actual_uv;
    return FI_MP2888B_VID_OK;
}

enum fi_mp2888b_vid_status
fi_mp2888b_vid_check_command_read(const struct fi_mp2888b_vid_profile *profile,
                                  const uint8_t *bytes, uint32_t length, uint16_t *code,
                                  uint32_t *actual_uv)
{
    uint8_t pec_input[5];
    uint16_t decoded;
    uint32_t required_length;

    if ((profile == NULL) || (bytes == NULL) || (code == NULL) || (actual_uv == NULL))
    {
        return FI_MP2888B_VID_NULL;
    }
    if (fi_mp2888b_vid_validate(profile) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_PROFILE;
    }
    required_length = (profile->use_pec != 0u) ? 3u : 2u;
    if (length != required_length)
    {
        return FI_MP2888B_VID_RANGE;
    }
    if (profile->use_pec != 0u)
    {
        pec_input[0] = (uint8_t)(profile->address_7bit << 1u);
        pec_input[1] = (uint8_t)FI_MP2888B_VOUT_COMMAND;
        pec_input[2] = (uint8_t)((profile->address_7bit << 1u) | 1u);
        pec_input[3] = bytes[0];
        pec_input[4] = bytes[1];
        if (fi_pmbus_pec(pec_input, 5u) != bytes[2])
        {
            return FI_MP2888B_VID_PEC;
        }
    }
    decoded = (uint16_t)(((uint32_t)bytes[0]) | (((uint32_t)bytes[1]) << 8u));
    if (fi_mp2888b_vid_to_uv(profile, decoded, actual_uv) != FI_MP2888B_VID_OK)
    {
        return FI_MP2888B_VID_RANGE;
    }
    *code = decoded;
    return FI_MP2888B_VID_OK;
}
