#ifndef DEMOTEST_PICO_OPS_H
#define DEMOTEST_PICO_OPS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void pico_ops_init(void);
void pico_ops_poll(void);
bool pico_ops_dispatch(void *context, unsigned action, uint32_t a, uint32_t b, char *answer,
                       size_t capacity);

#endif
