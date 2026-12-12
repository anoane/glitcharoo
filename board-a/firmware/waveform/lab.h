#ifndef LAB_H
#define LAB_H
#include "../include/compat_bool.h"
#include <stdint.h>
#define LAB_ADC_MAX 4095u
#define LAB_DAC_MIN 128u
#define LAB_DAC_MAX 3967u
#define LAB_TABLE_MAX 64u
#define LAB_SAMPLE_MAX 4096u
#define LAB_EDGE_MAX 512u
#define LAB_MAX_RUN_MS 30000u
#define LAB_PWM_TICK_HZ 100000u
#define LAB_ADC_TICK_HZ 1000000u
#define LAB_DAC_MIN_PERIOD_MS 20u
#define LAB_DAC_MAX_PERIOD_MS 10000u
#define LAB_MIN_RUN_MS 100u
#define LAB_MIN_RATE 10u
#define LAB_MAX_RATE 1000u
#define LAB_OUTPUT_MIN_RATE 100u
#define LAB_WINDOW_MIN 16u
#define LAB_MONITOR_BLOCK 8u

enum lab_shape
{
    LAB_SINE,
    LAB_TRIANGLE,
    LAB_SAW,
    LAB_REVERSE,
    LAB_SQUARE,
    LAB_TRAPEZOID,
    LAB_DC,
    LAB_TABLE,
    LAB_SHAPE_COUNT
};
enum lab_fault
{
    LAB_NO_FAULT,
    LAB_VOLTAGE,
    LAB_DMA,
    LAB_MONITOR,
    LAB_ADC,
    LAB_SERIAL,
    LAB_CPU,
    LAB_INIT
};
enum lab_mode
{
    LAB_IDLE,
    LAB_PWM,
    LAB_DAC
};
struct lab_table
{
    uint16_t values[LAB_TABLE_MAX];
    bool written[LAB_TABLE_MAX];
    uint32_t length;
};
struct lab_pwm
{
    uint32_t period_ticks, high_ticks;
};
struct lab_dac
{
    enum lab_shape shape;
    uint32_t period_ms, low, high, phase;
};
struct lab_gate
{
    enum lab_mode mode;
    enum lab_fault fault;
    bool armed, limits_set;
    uint32_t deadline, last_sample, rate, lo, hi, good;
};
const char *lab_shape_name(enum lab_shape s);
int lab_shape_parse(const char *s);
bool lab_u32(const char *s, uint32_t *v);
int lab_split(char *s, char **args, unsigned max);
bool lab_pwm_plan(uint32_t hz, uint32_t permille, struct lab_pwm *p);
bool lab_dac_valid(const struct lab_dac *p, const struct lab_table *t);
bool lab_table_begin(struct lab_table *t, uint32_t n);
bool lab_table_set(struct lab_table *t, uint32_t i, uint32_t v);
bool lab_table_ready(const struct lab_table *t);
uint32_t lab_shape_value(enum lab_shape s, uint32_t phase, const struct lab_table *t);
uint16_t lab_dac_value(const struct lab_dac *p, uint32_t elapsed, const struct lab_table *t);
bool lab_elapsed(uint32_t now, uint32_t deadline);
void lab_gate_init(struct lab_gate *g);
void lab_gate_stop(struct lab_gate *g);
void lab_gate_trip(struct lab_gate *g, enum lab_fault f);
bool lab_gate_limits(struct lab_gate *g, uint32_t lo, uint32_t hi);
void lab_gate_sample(struct lab_gate *g, uint32_t sample, uint32_t now);
bool lab_gate_clear(struct lab_gate *g, uint32_t now);
bool lab_gate_arm(struct lab_gate *g, uint32_t duration, uint32_t now);
bool lab_gate_start(struct lab_gate *g, enum lab_mode mode, uint32_t now);
bool lab_gate_tick(struct lab_gate *g, uint32_t now);
#endif
