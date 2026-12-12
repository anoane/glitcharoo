#ifndef CONNECTED_B_V61_ACQ_BRIDGE_H
#define CONNECTED_B_V61_ACQ_BRIDGE_H

#include "b_mode.h"

void b_acq_init(void);
void b_acq_feed(void);
int b_acq_busy(void);
int b_acq_command(char **args, int count, const struct b_source_state *source);
void b_acq_poll(const struct b_source_state *source);
void b_acq_status_suffix(const struct b_source_state *source);

#endif
