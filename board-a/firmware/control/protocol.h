#ifndef CONNECTED_V61_PROTOCOL_H
#define CONNECTED_V61_PROTOCOL_H

#include "../include/compat_bool.h"
#include <stddef.h>
#include <stdint.h>

bool connected_parse_u32(const char *text, uint32_t *value);
bool connected_parse_args(char *const *args, int count, int first, uint32_t *values, int wanted);
bool connected_parse_unwired_args(char *const *args, int count, int first, uint32_t *values,
                                  int payload_count);
size_t connected_format_u32(uint32_t value, char output[11]);

#endif
