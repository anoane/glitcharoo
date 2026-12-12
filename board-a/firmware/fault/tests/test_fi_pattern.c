#include "fi_pattern.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static enum fi_pattern_status feed(struct fi_pattern_matcher *matcher, uint64_t timestamp_ns,
                                   uint32_t bits)
{
    struct fi_pattern_event event;

    event.timestamp_ns = timestamp_ns;
    event.bits = bits;
    return fi_pattern_feed(matcher, &event);
}

static struct fi_pattern_spec two_edge_pattern(void)
{
    struct fi_pattern_spec spec;

    (void)memset(&spec, 0, sizeof(spec));
    spec.count = 2u;
    spec.steps[0].mask = 3u;
    spec.steps[0].value = 1u;
    spec.steps[1].mask = 3u;
    spec.steps[1].value = 2u;
    spec.steps[1].min_gap_ns = 100u;
    spec.steps[1].max_gap_ns = 200u;
    return spec;
}

static void timing_and_overlap(void)
{
    struct fi_pattern_spec spec;
    struct fi_pattern_matcher matcher;

    spec = two_edge_pattern();
    assert(fi_pattern_init(&matcher, &spec) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1000u, 1u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1100u, 1u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1250u, 2u) == FI_PATTERN_MATCH);
    assert(feed(&matcher, 1300u, 2u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1400u, 1u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1450u, 2u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1500u, 1u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1750u, 2u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1800u, 1u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 1900u, 2u) == FI_PATTERN_MATCH);
}

static void invalid_and_lost(void)
{
    struct fi_pattern_spec spec;
    struct fi_pattern_matcher matcher;

    spec = two_edge_pattern();
    spec.steps[1].min_gap_ns = 201u;
    assert(fi_pattern_init(&matcher, &spec) == FI_PATTERN_INVALID);
    spec = two_edge_pattern();
    assert(fi_pattern_init(&matcher, &spec) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 100u, 1u) == FI_PATTERN_NO_MATCH);
    fi_pattern_lost(&matcher);
    assert(feed(&matcher, 200u, 2u) == FI_PATTERN_OVERRUN);
    fi_pattern_clear(&matcher);
    assert(feed(&matcher, 500u, 1u) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, 499u, 2u) == FI_PATTERN_OVERRUN);
    fi_pattern_clear(&matcher);
    spec.count = 1u;
    assert(fi_pattern_init(&matcher, &spec) == FI_PATTERN_NO_MATCH);
    assert(feed(&matcher, ~(uint64_t)0, 1u) == FI_PATTERN_MATCH);
}

int main(void)
{
    timing_and_overlap();
    invalid_and_lost();
    (void)puts("fi_pattern C89 tests passed");
    return 0;
}
