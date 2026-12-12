#include "pico_observer_core.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void set_sample(uint32_t *words, uint32_t sample, uint32_t level)
{
    uint32_t index = sample / PICO_OBSERVER_SAMPLES_PER_WORD;
    uint32_t shift = (sample % PICO_OBSERVER_SAMPLES_PER_WORD) * 2u;
    words[index] &= ~(3u << shift);
    words[index] |= (level & 3u) << shift;
}

static void test_duration_bounds(void)
{
    assert(pico_observer_words_for_duration(150u, 1u) == 10u);
    assert(pico_observer_words_for_duration(75u, 1u) == 5u);
    assert(pico_observer_words_for_duration(150u, 6990u) <= PICO_OBSERVER_MAX_WORDS);
    assert(pico_observer_words_for_duration(150u, 6991u) == 0u);
    assert(pico_observer_words_for_duration(75u, 13981u) == PICO_OBSERVER_MAX_WORDS);
    assert(pico_observer_words_for_duration(75u, 13982u) == 0u);
    assert(pico_observer_words_for_duration(100u, 100u) == 0u);
    assert(pico_observer_words_for_duration(75u, 0u) == 0u);
}

static void test_decode_and_pages(void)
{
    uint32_t words[3];
    struct pico_observer_summary summary;
    struct pico_observer_edge edges[PICO_OBSERVER_EDGE_PAGE_MAX];
    uint32_t returned;
    uint32_t sample;
    memset(words, 0, sizeof words);
    for (sample = 0u; sample < 48u; ++sample)
    {
        set_sample(words, sample, 1u);
    }
    /* A LINE rise across the 16-sample word boundary, a shared transition,
       and a final LINE fall exercise both input lanes and packing order. */
    set_sample(words, 16u, 3u);
    for (sample = 17u; sample < 31u; ++sample)
    {
        set_sample(words, sample, 3u);
    }
    for (sample = 31u; sample < 40u; ++sample)
    {
        set_sample(words, sample, 2u);
    }
    assert(pico_observer_analyze(words, 3u, &summary));
    assert(summary.samples == 48u);
    assert(summary.first_level == 1u && summary.last_level == 1u);
    assert(summary.transitions == 3u);
    assert(summary.gate_edges == 2u && summary.line_edges == 2u);
    assert(summary.first_gate_edge == 31u);
    assert(summary.first_line_edge == 16u);
    assert(pico_observer_edge_page(words, 3u, 0u, 2u, edges, &returned));
    assert(returned == 2u);
    assert(edges[0].sample == 16u && edges[0].level == 3u);
    assert(edges[1].sample == 31u && edges[1].level == 2u);
    assert(pico_observer_edge_page(words, 3u, 2u, 2u, edges, &returned));
    assert(returned == 1u && edges[0].sample == 40u && edges[0].level == 1u);
    assert(pico_observer_edge_page(words, 3u, 3u, 2u, edges, &returned));
    assert(returned == 0u);
}

static void test_idle_and_invalid(void)
{
    const uint32_t words[1] = {UINT32_MAX};
    struct pico_observer_summary summary;
    struct pico_observer_edge edges[PICO_OBSERVER_EDGE_PAGE_MAX];
    uint32_t returned = UINT32_MAX;
    assert(pico_observer_analyze(words, 1u, &summary));
    assert(summary.transitions == 0u);
    assert(summary.first_gate_edge == UINT32_MAX);
    assert(summary.first_line_edge == UINT32_MAX);
    assert(pico_observer_edge_page(words, 1u, 0u, 1u, edges, &returned));
    assert(returned == 0u);
    assert(!pico_observer_analyze(NULL, 1u, &summary));
    assert(!pico_observer_analyze(words, 0u, &summary));
    assert(!pico_observer_analyze(words, PICO_OBSERVER_MAX_WORDS + 1u, &summary));
    assert(!pico_observer_edge_page(words, 1u, 0u, 0u, edges, &returned));
    assert(!pico_observer_edge_page(words, 1u, 0u, PICO_OBSERVER_EDGE_PAGE_MAX + 1u, edges,
                                    &returned));
}

static void test_incremental_dense_capture(void)
{
    static uint32_t words[PICO_OBSERVER_MAX_WORDS];
    static uint32_t edge_index[PICO_OBSERVER_EDGE_INDEX_MAX];
    struct pico_observer_analyzer analyzer;
    uint32_t word;
    uint32_t passes = 0u;
    for (word = 0u; word < PICO_OBSERVER_MAX_WORDS; ++word)
    {
        words[word] = UINT32_C(0xcccccccc);
    }
    assert(pico_observer_analyzer_init(words, PICO_OBSERVER_MAX_WORDS, &analyzer));
    while (!pico_observer_analyzer_done(&analyzer))
    {
        uint32_t processed = pico_observer_analyzer_step(words, &analyzer, 4096u, edge_index,
                                                         PICO_OBSERVER_EDGE_INDEX_MAX);
        assert(processed > 0u && processed <= 4096u);
        ++passes;
    }
    assert(passes == 256u);
    assert(analyzer.summary.samples == 1048576u);
    assert(analyzer.summary.transitions == 1048575u);
    assert(analyzer.summary.gate_edges == 1048575u);
    assert(analyzer.summary.line_edges == 1048575u);
    assert(analyzer.summary.first_line_edge == 1u);
    assert(analyzer.indexed_edges == PICO_OBSERVER_EDGE_INDEX_MAX);
    assert(analyzer.index_truncated);
    assert(edge_index[0] == 1u);
    assert(edge_index[PICO_OBSERVER_EDGE_INDEX_MAX - 1u] == PICO_OBSERVER_EDGE_INDEX_MAX);
    assert(pico_observer_sample_level(words, edge_index[0]) == 3u);
}

int main(void)
{
    test_duration_bounds();
    test_decode_and_pages();
    test_idle_and_invalid();
    test_incremental_dense_capture();
    puts("Pico observer core: pass");
    return 0;
}
