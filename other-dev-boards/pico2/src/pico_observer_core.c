#include "pico_observer_core.h"
#include <limits.h>
#include <stddef.h>

uint8_t pico_observer_sample_level(const uint32_t *words, uint32_t sample)
{
    uint32_t word = words[sample / PICO_OBSERVER_SAMPLES_PER_WORD];
    uint32_t shift = (sample % PICO_OBSERVER_SAMPLES_PER_WORD) * 2u;
    return (uint8_t)((word >> shift) & 3u);
}

uint32_t pico_observer_words_for_duration(uint32_t rate_mhz, uint32_t duration_us)
{
    uint64_t samples;
    uint64_t words;
    if (((rate_mhz != 75u) && (rate_mhz != 150u)) || (duration_us == 0u))
    {
        return 0u;
    }
    samples = (uint64_t)rate_mhz * (uint64_t)duration_us;
    words = (samples + (uint64_t)PICO_OBSERVER_SAMPLES_PER_WORD - (uint64_t)1u) /
            (uint64_t)PICO_OBSERVER_SAMPLES_PER_WORD;
    if (words > (uint64_t)PICO_OBSERVER_MAX_WORDS)
    {
        return 0u;
    }
    return (uint32_t)words;
}

int pico_observer_analyze(const uint32_t *words, uint32_t word_count,
                          struct pico_observer_summary *summary)
{
    struct pico_observer_analyzer analyzer;
    if ((summary == NULL) || !pico_observer_analyzer_init(words, word_count, &analyzer))
    {
        return 0;
    }
    (void)pico_observer_analyzer_step(words, &analyzer, UINT32_MAX, NULL, 0u);
    *summary = analyzer.summary;
    return pico_observer_analyzer_done(&analyzer);
}

int pico_observer_analyzer_init(const uint32_t *words, uint32_t word_count,
                                struct pico_observer_analyzer *analyzer)
{
    if ((words == NULL) || (analyzer == NULL) || (word_count == 0u) ||
        (word_count > PICO_OBSERVER_MAX_WORDS))
    {
        return 0;
    }
    analyzer->summary.samples = word_count * PICO_OBSERVER_SAMPLES_PER_WORD;
    analyzer->summary.transitions = 0u;
    analyzer->summary.gate_edges = 0u;
    analyzer->summary.line_edges = 0u;
    analyzer->summary.first_gate_edge = UINT32_MAX;
    analyzer->summary.first_line_edge = UINT32_MAX;
    analyzer->prior_level = pico_observer_sample_level(words, 0u);
    analyzer->summary.first_level = analyzer->prior_level;
    analyzer->summary.last_level = analyzer->prior_level;
    analyzer->next_sample = 1u;
    analyzer->indexed_edges = 0u;
    analyzer->index_truncated = 0u;
    return 1;
}

uint32_t pico_observer_analyzer_step(const uint32_t *words, struct pico_observer_analyzer *analyzer,
                                     uint32_t budget_samples, uint32_t *edge_index,
                                     uint32_t edge_capacity)
{
    uint32_t available;
    uint32_t processed;
    uint32_t sample;
    uint32_t end;
    if ((words == NULL) || (analyzer == NULL) || (budget_samples == 0u) ||
        (analyzer->next_sample > analyzer->summary.samples))
    {
        return 0u;
    }
    available = analyzer->summary.samples - analyzer->next_sample;
    processed = budget_samples < available ? budget_samples : available;
    end = analyzer->next_sample + processed;
    for (sample = analyzer->next_sample; sample < end; ++sample)
    {
        uint8_t current = pico_observer_sample_level(words, sample);
        uint8_t changed = (uint8_t)(current ^ analyzer->prior_level);
        if (changed != 0u)
        {
            ++analyzer->summary.transitions;
            if (edge_index != NULL)
            {
                if (analyzer->indexed_edges < edge_capacity)
                {
                    edge_index[analyzer->indexed_edges] = sample;
                    ++analyzer->indexed_edges;
                }
                else
                {
                    analyzer->index_truncated = 1u;
                }
            }
            if ((changed & 1u) != 0u)
            {
                ++analyzer->summary.gate_edges;
                if (analyzer->summary.first_gate_edge == UINT32_MAX)
                {
                    analyzer->summary.first_gate_edge = sample;
                }
            }
            if ((changed & 2u) != 0u)
            {
                ++analyzer->summary.line_edges;
                if (analyzer->summary.first_line_edge == UINT32_MAX)
                {
                    analyzer->summary.first_line_edge = sample;
                }
            }
        }
        analyzer->prior_level = current;
    }
    analyzer->next_sample = end;
    analyzer->summary.last_level = analyzer->prior_level;
    return processed;
}

int pico_observer_analyzer_done(const struct pico_observer_analyzer *analyzer)
{
    return (analyzer != NULL) && (analyzer->next_sample == analyzer->summary.samples);
}

int pico_observer_edge_page(const uint32_t *words, uint32_t word_count, uint32_t offset,
                            uint32_t requested, struct pico_observer_edge *edges,
                            uint32_t *returned)
{
    uint32_t samples;
    uint32_t sample;
    uint32_t ordinal = 0u;
    uint32_t count = 0u;
    uint8_t prior;
    if ((words == NULL) || (edges == NULL) || (returned == NULL) || (word_count == 0u) ||
        (word_count > PICO_OBSERVER_MAX_WORDS) || (requested == 0u) ||
        (requested > PICO_OBSERVER_EDGE_PAGE_MAX))
    {
        return 0;
    }
    samples = word_count * PICO_OBSERVER_SAMPLES_PER_WORD;
    prior = pico_observer_sample_level(words, 0u);
    for (sample = 1u; sample < samples; ++sample)
    {
        uint8_t current = pico_observer_sample_level(words, sample);
        if (current != prior)
        {
            if (ordinal >= offset)
            {
                edges[count].sample = sample;
                edges[count].level = current;
                ++count;
                if (count == requested)
                {
                    break;
                }
            }
            ++ordinal;
        }
        prior = current;
    }
    *returned = count;
    return 1;
}
