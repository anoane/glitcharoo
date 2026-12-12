#ifndef GLITCHAROO_PICO_OBSERVER_H
#define GLITCHAROO_PICO_OBSERVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void pico_observer_init(void);
void pico_observer_poll(void);
bool pico_observer_arm(uint32_t rate_mhz, uint32_t duration_us);
bool pico_observer_snapshot(uint32_t rate_mhz, uint32_t duration_us);
void pico_observer_cancel(void);
bool pico_observer_status_json(char *answer, size_t capacity);
bool pico_observer_raw_page_json(uint32_t offset, uint32_t count, char *answer, size_t capacity);
bool pico_observer_edge_page_json(uint32_t offset, uint32_t count, char *answer, size_t capacity);

#endif
