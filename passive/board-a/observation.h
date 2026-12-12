#ifndef PASSIVE_OBSERVATION_H
#define PASSIVE_OBSERVATION_H

#include <limits.h>

#if (CHAR_BIT != 8) || (UINT_MAX != 4294967295U)
#error "P1 needs eight-bit bytes and 32-bit unsigned int"
#endif

#define OBS_CAPACITY 64U
#define OBS_MAX_BYTES (16U + (8U * OBS_CAPACITY))

typedef enum
{
    OBS_EMPTY = 0,
    OBS_COMPLETE = 1,
    OBS_DISCONNECTED = 2,
    OBS_UNAVAILABLE = 3,
    OBS_STALE = 4,
    OBS_FULL = 5,
    OBS_OPEN = 6
} obs_state;

typedef struct
{
    unsigned char bytes[OBS_MAX_BYTES];
    unsigned int length;
    unsigned int count;
    unsigned int last_ms;
    obs_state state;
} obs_record;

typedef struct
{
    unsigned int tick_ms;
    unsigned int code;
} obs_sample;

/* One owner. Initialize before use. Only read bytes[0..length) after closing. */
obs_state obs_begin(obs_record *record, unsigned int id);
obs_state obs_append(obs_record *record, obs_sample sample);
obs_state obs_end(obs_record *record, obs_state reason);

#endif
