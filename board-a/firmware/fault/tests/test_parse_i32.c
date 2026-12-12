#include "../../platform/parse_i32.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void accepts_boundaries(void)
{
    int32_t value;

    assert(parse_i32_decimal("0", &value) == 1 && value == 0);
    assert(parse_i32_decimal("-0", &value) == 1 && value == 0);
    assert(parse_i32_decimal("00042", &value) == 1 && value == 42);
    assert(parse_i32_decimal("2147483647", &value) == 1 && value == 2147483647);
    assert(parse_i32_decimal("-2147483648", &value) == 1 && value == (-2147483647 - 1));
}

static void rejects_invalid_and_preserves_output(void)
{
    const char *invalid[] = {"",
                             "-",
                             "+1",
                             " 1",
                             "1 ",
                             "12x",
                             "--1",
                             "2147483648",
                             "-2147483649",
                             "4294967296",
                             "999999999999999999999999999999999999"};
    uint32_t index;
    int32_t value;

    for (index = 0u; index < sizeof(invalid) / sizeof(invalid[0]); ++index)
    {
        value = 123;
        assert(parse_i32_decimal(invalid[index], &value) == 0);
        assert(value == 123);
    }
    value = 123;
    assert(parse_i32_decimal(NULL, &value) == 0 && value == 123);
    assert(parse_i32_decimal("1", NULL) == 0);
}

int main(void)
{
    accepts_boundaries();
    rejects_invalid_and_preserves_output();
    (void)puts("parse_i32 C89 tests passed");
    return 0;
}
