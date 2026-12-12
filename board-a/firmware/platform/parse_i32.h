#ifndef COMMON_PARSE_I32_H
#define COMMON_PARSE_I32_H

#include <stddef.h>
#include <stdint.h>

/* Header-local so every existing firmware that links common/uart.c receives
   the same bounded parser without changing its source list. */
static int parse_i32_decimal(const char *text, int32_t *result)
{
    uint32_t magnitude;
    uint32_t limit;
    uint32_t digit;
    int negative;

    if ((text == NULL) || (result == NULL))
    {
        return 0;
    }
    negative = *text == '-';
    if (negative != 0)
    {
        ++text;
    }
    if (*text == '\0')
    {
        return 0;
    }
    magnitude = 0u;
    limit = negative != 0 ? 2147483648u : 2147483647u;
    while (*text != '\0')
    {
        if ((*text < '0') || (*text > '9'))
        {
            return 0;
        }
        digit = (uint32_t)(*text - '0');
        if (magnitude > ((limit - digit) / 10u))
        {
            return 0;
        }
        magnitude = magnitude * 10u + digit;
        ++text;
    }
    if (negative != 0)
    {
        *result = magnitude == 2147483648u ? (-2147483647 - 1) : -(int32_t)magnitude;
    }
    else
    {
        *result = (int32_t)magnitude;
    }
    return 1;
}

#endif
