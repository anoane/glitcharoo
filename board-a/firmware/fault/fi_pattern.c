#include "fi_pattern.h"

#include <stddef.h>
#include <stdint.h>

static int fi_step_matches(const struct fi_pattern_step *step, uint32_t bits)
{
    return (bits & step->mask) == (step->value & step->mask);
}

void fi_pattern_clear(struct fi_pattern_matcher *matcher)
{
    if (matcher != NULL)
    {
        matcher->candidate_count = 0u;
        matcher->overrun = 0u;
        matcher->has_timestamp = 0u;
        matcher->last_timestamp_ns = 0u;
    }
}

void fi_pattern_lost(struct fi_pattern_matcher *matcher)
{
    if (matcher != NULL)
    {
        matcher->candidate_count = 0u;
        matcher->overrun = 1u;
    }
}

enum fi_pattern_status fi_pattern_init(struct fi_pattern_matcher *matcher,
                                       const struct fi_pattern_spec *spec)
{
    uint32_t index;

    if ((matcher == NULL) || (spec == NULL) || (spec->count == 0u) ||
        (spec->count > FI_PATTERN_MAX_STEPS))
    {
        return FI_PATTERN_INVALID;
    }
    for (index = 0u; index < spec->count; ++index)
    {
        if ((spec->steps[index].mask == 0u) ||
            ((index == 0u) &&
             ((spec->steps[index].min_gap_ns != 0u) || (spec->steps[index].max_gap_ns != 0u))) ||
            ((index != 0u) && ((spec->steps[index].min_gap_ns > spec->steps[index].max_gap_ns) ||
                               (spec->steps[index].max_gap_ns > FI_PATTERN_MAX_GAP_NS))))
        {
            return FI_PATTERN_INVALID;
        }
    }
    matcher->spec = *spec;
    fi_pattern_clear(matcher);
    return FI_PATTERN_NO_MATCH;
}

enum fi_pattern_status fi_pattern_feed(struct fi_pattern_matcher *matcher,
                                       const struct fi_pattern_event *event)
{
    uint32_t index;
    uint32_t next;
    uint64_t gap;
    const struct fi_pattern_step *step;

    if ((matcher == NULL) || (event == NULL) || (matcher->spec.count == 0u) ||
        (matcher->spec.count > FI_PATTERN_MAX_STEPS))
    {
        return FI_PATTERN_INVALID;
    }
    if (matcher->overrun != 0u)
    {
        return FI_PATTERN_OVERRUN;
    }
    if ((matcher->has_timestamp != 0u) && (event->timestamp_ns < matcher->last_timestamp_ns))
    {
        fi_pattern_lost(matcher);
        return FI_PATTERN_OVERRUN;
    }
    matcher->has_timestamp = 1u;
    matcher->last_timestamp_ns = event->timestamp_ns;
    index = 0u;
    while (index < matcher->candidate_count)
    {
        next = matcher->candidates[index].next_step;
        if (next >= matcher->spec.count)
        {
            fi_pattern_lost(matcher);
            return FI_PATTERN_OVERRUN;
        }
        step = &matcher->spec.steps[next];
        gap = event->timestamp_ns - matcher->candidates[index].previous_ns;
        if ((gap >= step->min_gap_ns) && (gap <= step->max_gap_ns) &&
            (fi_step_matches(step, event->bits) != 0))
        {
            if ((next + 1u) == matcher->spec.count)
            {
                matcher->candidate_count = 0u;
                return FI_PATTERN_MATCH;
            }
            matcher->candidates[index].next_step = next + 1u;
            matcher->candidates[index].previous_ns = event->timestamp_ns;
            index += 1u;
        }
        else
        {
            matcher->candidate_count -= 1u;
            matcher->candidates[index] = matcher->candidates[matcher->candidate_count];
        }
    }
    if (fi_step_matches(&matcher->spec.steps[0], event->bits) != 0)
    {
        if (matcher->spec.count == 1u)
        {
            return FI_PATTERN_MATCH;
        }
        if (matcher->candidate_count >= FI_PATTERN_MAX_CANDIDATES)
        {
            fi_pattern_lost(matcher);
            return FI_PATTERN_OVERRUN;
        }
        matcher->candidates[matcher->candidate_count].next_step = 1u;
        matcher->candidates[matcher->candidate_count].previous_ns = event->timestamp_ns;
        matcher->candidate_count += 1u;
    }
    return FI_PATTERN_NO_MATCH;
}
