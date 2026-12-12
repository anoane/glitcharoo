#include "fi_shape_compile.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define DRIVER_INPUT_FIELDS 30u

static int parse_fields(char *line, long *values)
{
    char *cursor;
    char *end;
    uint32_t index;

    cursor = line;
    for (index = 0u; index < DRIVER_INPUT_FIELDS; ++index)
    {
        errno = 0;
        values[index] = strtol(cursor, &end, 10);
        if (end == cursor || errno == ERANGE || values[index] < INT32_MIN ||
            values[index] > INT32_MAX)
        {
            return 0;
        }
        cursor = end;
    }
    while (*cursor != '\0' && isspace((unsigned char)*cursor) != 0)
    {
        ++cursor;
    }
    return *cursor == '\0';
}

static struct fi_capability capability(void)
{
    struct fi_capability profile = {0};

    profile.mode = (uint32_t)FI_MODE_PWM_DUTY;
    profile.quantum_ns = 1000u;
    profile.min_dwell_ns = 20000u;
    profile.max_delay_ns = 58000000u;
    profile.max_period_ns = 59000000u;
    profile.max_count = 8u;
    profile.max_total_ns = 59000000u;
    profile.value_min = 1;
    profile.value_max = 4094;
    profile.allow_negative_offset = 1u;
    return profile;
}

static void fill_spec(struct fi_shape_spec *spec, const long *values)
{
    uint32_t index;

    spec->kind = (uint32_t)values[0];
    spec->trigger = (uint32_t)FI_TRIGGER_RULE;
    spec->baseline_code = (int32_t)values[1];
    spec->delta_code = (int32_t)values[2];
    spec->delay_us = (uint32_t)values[3];
    spec->offset_us = (int32_t)values[4];
    spec->width_us = (uint32_t)values[5];
    spec->gap_us = (uint32_t)values[6];
    spec->pulse_count = (uint32_t)values[7];
    spec->interval_us = (uint32_t)values[8];
    spec->burst_count = (uint32_t)values[9];
    spec->lease_ms = (uint32_t)values[10];
    spec->max_lateness_us = (uint32_t)values[11];
    spec->steps = (uint32_t)values[12];
    spec->anchor_count = (uint32_t)values[13];
    for (index = 0u; index < FI_SHAPE_MAX_ANCHORS; ++index)
    {
        spec->anchors[index].at_us = (uint32_t)values[14u + (2u * index)];
        spec->anchors[index].delta_code = (int32_t)values[15u + (2u * index)];
    }
}

static int emit(const struct fi_plan *plan, uint32_t expected_count)
{
    struct fi_cursor cursor;
    struct fi_capability profile;
    struct fi_event events[FI_SHAPE_MAX_EVENTS];
    uint32_t index;
    int step;

    profile = capability();
    if (expected_count > FI_SHAPE_MAX_EVENTS || fi_cursor_init(&cursor, plan, &profile) != FI_OK)
    {
        return 0;
    }
    for (index = 0u; index < expected_count; ++index)
    {
        step = fi_cursor_next(&cursor, &events[index]);
        if (step != 1)
        {
            return 0;
        }
    }
    if (fi_cursor_next(&cursor, &events[0]) != 0)
    {
        return 0;
    }
    printf("O %u %u %u", (unsigned)expected_count, (unsigned)plan->point_count,
           (unsigned)plan->count);
    for (index = 0u; index < expected_count; ++index)
    {
        printf(" %u %d %u", (unsigned)(events[index].at_ns / 1000u), (int)events[index].value,
               (unsigned)events[index].kind);
    }
    putchar('\n');
    return 1;
}

int main(void)
{
    char line[1024];
    long values[DRIVER_INPUT_FIELDS];
    struct fi_shape_spec spec;
    struct fi_shape_spec empty = {0};
    struct fi_capability profile;
    struct fi_plan plan;
    enum fi_result result;
    uint32_t count;

    profile = capability();
    while (fgets(line, sizeof line, stdin) != NULL)
    {
        if (parse_fields(line, values) == 0)
        {
            puts("P");
            continue;
        }
        spec = empty;
        fill_spec(&spec, values);
        result = fi_shape_compile(&spec, &profile, &plan, &count);
        if (result != FI_OK)
        {
            printf("E %d\n", (int)result);
        }
        else if (emit(&plan, count) == 0)
        {
            puts("X");
        }
    }
    return ferror(stdin) != 0 ? 1 : 0;
}
