#ifndef MONITOR_V61_ACQUISITION_H
#define MONITOR_V61_ACQUISITION_H
#include "../../../board-a/firmware/include/compat_bool.h"
#include <stddef.h>
#include <stdint.h>

#define ACQ_CHANNELS 3u
#define ACQ_RING_RECORDS 64u
#define ACQ_MAX_SAMPLES 16u
#define ACQ_MIN_INTERVAL_MS 10u
#define ACQ_MAX_INTERVAL_MS 10000u
#define ACQ_MAX_DURATION_MS 120000u
#define ACQ_MAX_FRAMES 100000u
#define ACQ_UART_BAUD 921600u
#define ACQ_WIRE_BYTES_PER_SECOND 55296u /* 60% of 8N1 payload capacity */
#define ACQ_RECORD_LINE_CAPACITY 768u
#define ACQ_ADC_MAX 4095u
#define ACQ_MIN_VDDA_MV 3000u
#define ACQ_MAX_VDDA_MV 3600u
#define ACQ_MAX_INPUT_MV 3300u
#define ACQ_CALIBRATION_MV 3000u

enum acquisition_state
{
    acq_idle,
    acq_running,
    acq_complete,
    acq_cancelled,
    acq_error
};
enum acquisition_mode
{
    acq_finite,
    acq_stream
};
enum acquisition_reason
{
    reason_none,
    reason_count,
    reason_duration,
    reason_cancel,
    reason_adc,
    reason_passive,
    reason_serial,
    reason_deadline,
    reason_voltage
};
struct channel_settings
{
    uint16_t low_mv, high_mv;
};
struct acquisition_config
{
    uint32_t mask, interval_ms, samples;
    struct channel_settings channel[ACQ_CHANNELS];
};
struct acquisition_plan
{
    enum acquisition_mode mode;
    uint32_t frames, duration_ms;
};
struct acquisition_record
{
    uint32_t capture, sequence, frame, channel;
    uint32_t tick_us, late_us, duration_us;
    uint16_t raw[ACQ_MAX_SAMPLES], reference[ACQ_MAX_SAMPLES];
    uint16_t calibration, count, raw_mean, reference_mean, vdda_mv, mv;
    uint8_t logic; /* 0 below low, 1 above high, 2 unknown. Analog-derived only. */
};
struct acquisition
{
    struct acquisition_config config;
    struct acquisition_plan plan;
    enum acquisition_state state;
    enum acquisition_reason reason;
    uint32_t generation, started_us, finished_us, next_due_us;
    uint32_t next_frame, frames_acquired, attempted, emitted, dropped, missed_frames;
    uint32_t maximum_late_us, maximum_aperture_us;
    uint32_t head, tail, occupancy, high_water;
    struct acquisition_record ring[ACQ_RING_RECORDS];
};
void acquisition_init(struct acquisition *a);
bool acquisition_config_valid(const struct acquisition_config *c);
uint32_t acquisition_wire_bytes(const struct acquisition_config *c);
bool acquisition_plan_valid(const struct acquisition_config *c, const struct acquisition_plan *p);
bool acquisition_configure(struct acquisition *a, const struct acquisition_config *c);
bool acquisition_start(struct acquisition *a, const struct acquisition_plan *p, uint32_t now_us);
bool acquisition_due(struct acquisition *a, uint32_t now_us, uint32_t *frame, uint32_t *due_us);
void acquisition_finish_frame(struct acquisition *a, uint32_t now_us);
void acquisition_stop(struct acquisition *a, uint32_t now_us, enum acquisition_reason reason);
bool acquisition_record_validate(struct acquisition_record *r, const struct acquisition_config *c);
bool acquisition_push(struct acquisition *a, struct acquisition_record *r);
const struct acquisition_record *acquisition_peek(const struct acquisition *a);
void acquisition_pop(struct acquisition *a);
bool acquisition_is_complete(const struct acquisition *a);
uint32_t acquisition_elapsed_us(const struct acquisition *a, uint32_t now_us);
uint32_t acquisition_crc32(const void *data, size_t length);
size_t acquisition_format_record(const struct acquisition_record *r, char *out, size_t capacity);
bool acquisition_parse_u32(const char *text, uint32_t *out);
const char *acquisition_reason_name(enum acquisition_reason reason);
const char *acquisition_state_name(enum acquisition_state state);
#endif
