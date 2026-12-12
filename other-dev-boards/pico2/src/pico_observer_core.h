#ifndef GLITCHAROO_PICO_OBSERVER_CORE_H
#define GLITCHAROO_PICO_OBSERVER_CORE_H

#include <stdint.h>

#define PICO_OBSERVER_MAX_WORDS 65536u
#define PICO_OBSERVER_SAMPLES_PER_WORD 16u
#define PICO_OBSERVER_RAW_PAGE_MAX 16u
#define PICO_OBSERVER_EDGE_PAGE_MAX 8u
#define PICO_OBSERVER_EDGE_INDEX_MAX 16384u

struct pico_observer_summary
{
    uint32_t samples;
    uint32_t transitions;
    uint32_t gate_edges;
    uint32_t line_edges;
    uint32_t first_gate_edge;
    uint32_t first_line_edge;
    uint8_t first_level;
    uint8_t last_level;
};

struct pico_observer_edge
{
    uint32_t sample;
    uint8_t level;
};

struct pico_observer_analyzer
{
    struct pico_observer_summary summary;
    uint32_t next_sample;
    uint32_t indexed_edges;
    uint8_t prior_level;
    uint8_t index_truncated;
};

uint32_t pico_observer_words_for_duration(uint32_t rate_mhz, uint32_t duration_us);
uint8_t pico_observer_sample_level(const uint32_t *words, uint32_t sample);
int pico_observer_analyzer_init(const uint32_t *words, uint32_t word_count,
                                struct pico_observer_analyzer *analyzer);
uint32_t pico_observer_analyzer_step(const uint32_t *words, struct pico_observer_analyzer *analyzer,
                                     uint32_t budget_samples, uint32_t *edge_index,
                                     uint32_t edge_capacity);
int pico_observer_analyzer_done(const struct pico_observer_analyzer *analyzer);
int pico_observer_analyze(const uint32_t *words, uint32_t word_count,
                          struct pico_observer_summary *summary);
int pico_observer_edge_page(const uint32_t *words, uint32_t word_count, uint32_t offset,
                            uint32_t requested, struct pico_observer_edge *edges,
                            uint32_t *returned);

#endif
