#ifndef CONNECTED_V61_DUTY_H
#define CONNECTED_V61_DUTY_H

#include "../include/compat_bool.h"
#include <stdint.h>

struct playback_program;

/* A 12-bit code denotes HRTIM duty. It never denotes a DAC voltage. */
bool connected_duty_compare(uint32_t code, uint32_t period, uint32_t limit_low, uint32_t limit_high,
                            uint32_t *compare);
bool connected_program_limits(const struct playback_program *program, uint32_t period,
                              uint32_t limit_low, uint32_t limit_high);

#endif
