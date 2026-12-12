#include "tusb.h"
#include "pico/unique_id.h"
#include <string.h>
static tusb_desc_device_t const device_descriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    /* Raspberry Pi SDK's development CDC identifier; no certification implied. */
    .idVendor = 0x2e8a,
    .idProduct = 0x000a,
    .bcdDevice = 0x0061,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1};
uint8_t const *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&device_descriptor;
}
enum
{
    itf_cdc = 0,
    itf_cdc_data = 1,
    itf_count = 2
};
#define CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
static uint8_t const configuration[] = {
    // NOLINTNEXTLINE(bugprone-signed-bitwise): TinyUSB macro uses signed literals internally.
    TUD_CONFIG_DESCRIPTOR(1, itf_count, 0, CONFIG_LENGTH, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    // NOLINTNEXTLINE(bugprone-signed-bitwise): TinyUSB macro uses signed literals internally.
    TUD_CDC_DESCRIPTOR(itf_cdc, 0, 0x81, 8, 0x02, 0x82, 64)};
uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return configuration;
}
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t language)
{
    (void)language;
    static uint16_t desc[64];
    char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    const char *s;
    if (index == 0)
    {
        desc[1] = 0x0409;
        desc[0] = (uint16_t)(((uint32_t)TUSB_DESC_STRING << 8u) | 4u);
        return desc;
    }
    if (index == 1)
    {
        s = "DemoTest laboratory";
    }
    else if (index == 2)
    {
#if defined(PICO_V61_CONNECTED_LEGACY_A)
        s = "DemoTest V6.1 connected legacy A";
#elif defined(PICO_V61_CONNECTED_V61_A)
        s = "DemoTest V6.1 connected HRTIM A";
#else
        s = "DemoTest V6.1 measurement collector";
#endif
    }
    else if (index == 3)
    {
        pico_get_unique_board_id_string(serial, sizeof serial);
        s = serial;
    }
    else
    {
        return NULL;
    }
    size_t n = strlen(s);
    if (n > 63)
    {
        n = 63;
    }
    for (size_t i = 0; i < n; ++i)
    {
        desc[i + 1] = (uint8_t)s[i];
    }
    desc[0] = (uint16_t)(((uint32_t)TUSB_DESC_STRING << 8u) | (uint32_t)(2u * n + 2u));
    return desc;
}
