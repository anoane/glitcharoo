#ifndef BOARD_A_FAULT_FI_SHAPE_CAMPAIGN_H
#define BOARD_A_FAULT_FI_SHAPE_CAMPAIGN_H

#include "fi_shape_compile.h"
#include "fi_sweep.h"
#include "fi_us_schedule.h"

#include <stdint.h>

struct fi_shape_campaign_compares
{
    uint32_t baseline;
    uint32_t points[FI_MAX_POINTS];
    uint32_t point_count;
    uint32_t event_count;
};

typedef int (*fi_shape_campaign_compare_fn)(void *context, uint32_t duty_code, uint32_t *compare);

/* Check the complete TIM3 schedule and every HRTIM compare before output can
   be armed. The result is untouched on failure. */
enum fi_result
fi_shape_campaign_candidate_check(struct fi_us_schedule *scratch, const struct fi_plan *plan,
                                  const struct fi_capability *capability, uint32_t max_lateness_ns,
                                  fi_shape_campaign_compare_fn convert, void *context,
                                  struct fi_shape_campaign_compares *out);

/* Lightweight action-time conversion. Commit already checks each full
   schedule; the executor prepares it once more before the output handoff. */
enum fi_result fi_shape_campaign_compare_table(const struct fi_plan *plan,
                                               fi_shape_campaign_compare_fn convert, void *context,
                                               struct fi_shape_campaign_compares *out);

/* Existing fi_sweep axes alter a compiled plan. Only fields that preserve the
   shape compiler's pulse geometry are admitted here. */
int fi_shape_campaign_axis_supported(const struct fi_shape_spec *spec,
                                     const struct fi_sweep_axis *axis);

/* Recompile each swept candidate from its shape specification, then compare
   every point. This catches combinations that pass generic plan validation
   but no longer represent the requested pulse/gap/burst geometry. */
enum fi_result fi_shape_campaign_matches_spec(const struct fi_shape_spec *base_spec,
                                              const struct fi_capability *capability,
                                              const struct fi_plan *candidate);

/* The RAM journal needs one campaign and one terminal record, plus two
   records per attempt. The caller separately counts every config record. */
int fi_shape_campaign_ram_admit(uint32_t capacity, uint32_t used, uint32_t config_records,
                                uint32_t attempts);

#endif
