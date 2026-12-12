#include "fi_mp2888b_vid.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_mp2888b_vid_profile fixture_profile(void)
{
    struct fi_mp2888b_vid_profile profile;

    (void)memset(&profile, 0, sizeof(profile));
    profile.address_7bit = FI_MP2888B_REFERENCE_ADDRESS_7BIT;
    profile.minimum_mv = 300u;
    profile.nominal_mv = 750u;
    profile.maximum_mv = 900u;
    profile.maximum_step_mv = 500u;
    profile.maximum_quantization_error_uv = 3000u;
    profile.use_pec = 1u;
    return profile;
}

static void checked_code_and_wire_frames(void)
{
    struct fi_mp2888b_vid_profile profile;
    uint8_t bytes[4];
    uint8_t read_bytes[3];
    uint16_t code;
    uint16_t decoded;
    uint32_t actual_uv;
    uint32_t length;

    profile = fixture_profile();
    assert(fi_mp2888b_vid_validate(&profile) == FI_MP2888B_VID_OK);
    assert(fi_mp2888b_vid_from_mv(&profile, 331u, &code, &actual_uv) == FI_MP2888B_VID_OK);
    assert(code == 53u);
    assert(actual_uv == 331250u);
    assert(fi_mp2888b_vid_check_step(&profile, 120u, code) == FI_MP2888B_VID_OK);
    assert(fi_mp2888b_vid_write_command(&profile, code, bytes, &length) == FI_MP2888B_VID_OK);
    assert(length == 4u);
    assert(bytes[0] == 0x21u);
    assert(bytes[1] == 0x35u);
    assert(bytes[2] == 0x00u);
    assert(bytes[3] == 0x97u);

    read_bytes[0] = 0x35u;
    read_bytes[1] = 0x00u;
    read_bytes[2] = 0x1Fu;
    assert(fi_mp2888b_vid_check_command_read(&profile, read_bytes, 3u, &decoded, &actual_uv) ==
           FI_MP2888B_VID_OK);
    assert(decoded == 53u);
    assert(actual_uv == 331250u);
    read_bytes[2] ^= 1u;
    assert(fi_mp2888b_vid_check_command_read(&profile, read_bytes, 3u, &decoded, &actual_uv) ==
           FI_MP2888B_VID_PEC);

    profile.use_pec = 0u;
    assert(fi_mp2888b_vid_write_command(&profile, code, bytes, &length) == FI_MP2888B_VID_OK);
    assert(length == 3u);
    assert(fi_mp2888b_vid_check_command_read(&profile, read_bytes, 2u, &decoded, &actual_uv) ==
           FI_MP2888B_VID_OK);
}

static void bounded_profile_rejects_bad_values(void)
{
    struct fi_mp2888b_vid_profile profile;
    uint16_t code;
    uint32_t actual_uv;
    uint8_t bytes[4];
    uint32_t length;

    profile = fixture_profile();
    assert(fi_mp2888b_vid_from_mv(&profile, 299u, &code, &actual_uv) == FI_MP2888B_VID_RANGE);
    assert(fi_mp2888b_vid_from_mv(&profile, 901u, &code, &actual_uv) == FI_MP2888B_VID_RANGE);
    assert(fi_mp2888b_vid_to_uv(&profile, 0u, &actual_uv) == FI_MP2888B_VID_RANGE);
    profile.maximum_quantization_error_uv = 100u;
    assert(fi_mp2888b_vid_from_mv(&profile, 331u, &code, &actual_uv) ==
           FI_MP2888B_VID_QUANTIZATION);
    profile = fixture_profile();
    profile.maximum_step_mv = 300u;
    assert(fi_mp2888b_vid_check_step(&profile, 120u, 53u) == FI_MP2888B_VID_RANGE);
    profile = fixture_profile();
    profile.maximum_mv = 700u;
    assert(fi_mp2888b_vid_validate(&profile) == FI_MP2888B_VID_PROFILE);
    assert(fi_mp2888b_vid_write_command(&profile, 53u, bytes, &length) == FI_MP2888B_VID_PROFILE);
    profile = fixture_profile();
    profile.minimum_mv = 1u;
    profile.nominal_mv = 1u;
    profile.maximum_mv = 1u;
    assert(fi_mp2888b_vid_validate(&profile) == FI_MP2888B_VID_PROFILE);
    profile = fixture_profile();
    profile.use_pec = 2u;
    assert(fi_mp2888b_vid_validate(&profile) == FI_MP2888B_VID_PROFILE);
    assert(fi_mp2888b_vid_validate(NULL) == FI_MP2888B_VID_NULL);
}

int main(void)
{
    checked_code_and_wire_frames();
    bounded_profile_rejects_bad_values();
    (void)puts("fi_mp2888b_vid C89 tests passed");
    return 0;
}
