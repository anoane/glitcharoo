#include "protocol.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint32_t value = 77u;
    uint32_t parsed[9] = {0u};
    char text[11];
    char command[] = "PROGRAM_SEG";
    char v0[] = "0";
    char v1[] = "1";
    char v2[] = "40";
    char v3[] = "128";
    char v4[] = "3967";
    char v5[] = "0";
    char v6[] = "1";
    char v7[] = "1";
    char v8[] = "40";
    char overflow[] = "4294967296";
    char ack[] = "1";
    char no_ack[] = "0";
    char wrong_ack[] = "2";
    char *args[10] = {command, v0, v1, v2, v3, v4, v5, v6, v7, v8};
    char *run_unwired[4] = {command, v3, v2, ack};

    assert(connected_parse_u32("0", &value) && value == 0u);
    assert(connected_parse_u32("2147483648", &value) && value == 2147483648u);
    assert(connected_parse_u32("4294967295", &value) && value == UINT32_MAX);
    assert(!connected_parse_u32("4294967296", &value) && value == UINT32_MAX);
    assert(!connected_parse_u32("", &value));
    assert(!connected_parse_u32("-1", &value));
    assert(!connected_parse_u32("+1", &value));
    assert(!connected_parse_u32("12x", &value));
    assert(!connected_parse_u32(NULL, &value));
    assert(!connected_parse_u32("1", NULL));

    assert(connected_parse_args(args, 10, 1, parsed, 9));
    assert(parsed[0] == 0u && parsed[4] == 3967u && parsed[8] == 40u);
    assert(!connected_parse_args(args, 9, 1, parsed, 9));
    assert(!connected_parse_args(NULL, 10, 1, parsed, 9));
    assert(!connected_parse_args(args, 10, 1, NULL, 9));
    args[9] = NULL;
    assert(!connected_parse_args(args, 10, 1, parsed, 9));
    args[9] = v8;
    args[5] = overflow;
    assert(!connected_parse_args(args, 10, 1, parsed, 9));

    assert(connected_parse_unwired_args(run_unwired, 4, 1, parsed, 2));
    assert(parsed[0] == 128u && parsed[1] == 40u);
    assert(!connected_parse_unwired_args(run_unwired, 3, 1, parsed, 2));
    run_unwired[3] = no_ack;
    assert(!connected_parse_unwired_args(run_unwired, 4, 1, parsed, 2));
    run_unwired[3] = wrong_ack;
    assert(!connected_parse_unwired_args(run_unwired, 4, 1, parsed, 2));
    run_unwired[3] = overflow;
    assert(!connected_parse_unwired_args(run_unwired, 4, 1, parsed, 2));
    assert(!connected_parse_unwired_args(run_unwired, 4, 1, parsed, 0));

    assert(connected_format_u32(0u, text) == 1u && strcmp(text, "0") == 0);
    assert(connected_format_u32(2147483648u, text) == 10u && strcmp(text, "2147483648") == 0);
    assert(connected_format_u32(UINT32_MAX, text) == 10u && strcmp(text, "4294967295") == 0);
    assert(connected_format_u32(1u, NULL) == 0u);
    puts("connected V6.1 unsigned protocol tests passed");
    return 0;
}
