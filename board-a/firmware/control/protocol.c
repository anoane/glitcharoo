#include "protocol.h"

bool connected_parse_u32(const char *text, uint32_t *value)
{
    uint32_t parsed = 0u;

    if (text == NULL || value == NULL || *text == '\0')
    {
        return false;
    }
    while (*text != '\0')
    {
        uint32_t digit;

        if (*text < '0' || *text > '9')
        {
            return false;
        }
        digit = (uint32_t)(*text - '0');
        if (parsed > (UINT32_MAX - digit) / 10u)
        {
            return false;
        }
        parsed = parsed * 10u + digit;
        text++;
    }
    *value = parsed;
    return true;
}

bool connected_parse_args(char *const *args, int count, int first, uint32_t *values, int wanted)
{
    int index;

    if (args == NULL || values == NULL || first < 0 || wanted < 0 || count != first + wanted)
    {
        return false;
    }
    for (index = 0; index < wanted; index++)
    {
        if (!connected_parse_u32(args[first + index], &values[index]))
        {
            return false;
        }
    }
    return true;
}

bool connected_parse_unwired_args(char *const *args, int count, int first, uint32_t *values,
                                  int payload_count)
{
    return (payload_count >= 1) && (payload_count <= 8) &&
           connected_parse_args(args, count, first, values, payload_count + 1) &&
           (values[payload_count] == 1u);
}

size_t connected_format_u32(uint32_t value, char output[11])
{
    char reversed[10];
    size_t length = 0u;
    size_t index;

    if (output == NULL)
    {
        return 0u;
    }
    do
    {
        reversed[length++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    for (index = 0u; index < length; index++)
    {
        output[index] = reversed[length - 1u - index];
    }
    output[length] = '\0';
    return length;
}
