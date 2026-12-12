#ifndef CONNECTED_B_V61_OUTPUT_H
#define CONNECTED_B_V61_OUTPUT_H

#include <stdint.h>

/* Minimal register cut used by both firmware and native register-model tests. */
void b_output_cut(volatile uint32_t *hrtim_disable, volatile uint32_t *dac_control,
                  volatile uint32_t *gpio_mode, uint32_t hrtim_mask, uint32_t dac_enable_mask);

#endif
