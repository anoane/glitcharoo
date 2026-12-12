#ifndef DEMOTEST_BRIDGE_H
#define DEMOTEST_BRIDGE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define BRIDGE_PROTOCOL_VERSION 1u
#define BRIDGE_HEADER_SIZE 20u
#define BRIDGE_MAX_PAYLOAD 2048u
#define BRIDGE_FRAME_MAX (BRIDGE_HEADER_SIZE + BRIDGE_MAX_PAYLOAD + 4u)
#define BRIDGE_LINE_MAX 768u
#define BRIDGE_QUEUE_SIZE 32u
#define BRIDGE_TIMEOUT_US UINT64_C(2000000)
#define BRIDGE_FRAME_TIMEOUT_US UINT64_C(1000000)
#define BRIDGE_LEASE_US UINT64_C(5000000)
#if defined(PICO_V61_CONNECTED_V61_A)
#define BRIDGE_A_STATUS_FRESH_US UINT64_C(500000)
#endif
#define BRIDGE_MAX_SESSION_REQUESTS 1000000u
#define BRIDGE_MAX_SESSIONS_PER_BOOT 128u
#define BRIDGE_A 0u
#define BRIDGE_B 1u
#define BRIDGE_REQUEST 1u
#define BRIDGE_RESPONSE 2u
#define BRIDGE_MEASUREMENT 3u
#define BRIDGE_ERROR 4u
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#define BRIDGE_A_PWM_PATTERN_MAX_STEPS 16u
#define BRIDGE_A_US_AXIS_MAX 8u
#if BRIDGE_A_PWM_PATTERN_MAX_STEPS > 16u
#error PWM pattern masks support at most 16 steps
#endif
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
#define BRIDGE_LOCAL_GPIO 1u
#define BRIDGE_LOCAL_ADC_DUMMY 2u
#define BRIDGE_LOCAL_ADC_LINE 3u
#define BRIDGE_LOCAL_ADC_CTRL 4u
#define BRIDGE_LOCAL_PWM_OFF 5u
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
#define BRIDGE_LOCAL_B_BAUD 6u
#define BRIDGE_LOCAL_OBSERVER_ARM 7u
#define BRIDGE_LOCAL_OBSERVER_STATUS 8u
#define BRIDGE_LOCAL_OBSERVER_CANCEL 9u
#define BRIDGE_LOCAL_OBSERVER_RAW_PAGE 10u
#define BRIDGE_LOCAL_OBSERVER_EDGE_PAGE 11u
#define BRIDGE_LOCAL_OBSERVER_SNAPSHOT 12u
#define BRIDGE_B_LOADER_APP_MAX 0x0003c000u
#define BRIDGE_B_LOADER_CHUNK_MAX 48u
#endif
#endif
struct bridge_packet
{
    uint8_t bytes[BRIDGE_FRAME_MAX];
    size_t size;
};
#if defined(PICO_V61_CONNECTED_V61_A)
struct connected_a_segment
{
    uint32_t bank, period_ms, low_code, high_code, phase, interpolation, repetitions, duration_ms;
};
#endif
struct bridge_device
{
    uint32_t session, next_request, data_sequence, pending_sequence;
    uint64_t deadline_us, last_request_us, last_rx_us;
    bool opened, verified, pending, opening, pending_start, running, discard_line;
    char line[BRIDGE_LINE_MAX + 1u];
    size_t line_size;
    uint64_t rx_bytes, lines, malformed_lines, line_overflows;
#if defined(PICO_V61_CONNECTED_V61_A)
    uint32_t a_period_counts, a_min_counts, a_max_counts;
    uint32_t a_table_length[4], a_table_crc[4], a_table_committed_mask;
    uint64_t a_table_written[4];
    uint16_t a_table_values[4][64];
    uint32_t a_segment_count, a_segment_written_mask;
    struct connected_a_segment a_segments[8];
    uint32_t a_program_duration_ms, a_program_crc, a_pending_value, a_pending_lease_ms;
    uint32_t a_train_delay_ms, a_train_width_ms, a_train_interval_ms, a_train_count;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    uint32_t a_period_step_count, a_period_steps_staged, a_period_last_end;
    uint32_t a_period_lease_periods, a_period_minimum_code, a_period_maximum_code;
    uint32_t a_period_pending_end;
    bool a_period_ready;
    uint32_t a_follow_pending[7];
    uint32_t a_diag_id, a_diag_interval_ms, a_diag_expected;
    uint32_t a_diag_low_code, a_diag_high_code, a_diag_count, a_diag_crc;
    uint32_t a_diag_below, a_diag_above, a_diag_pending_page, a_diag_next_page;
    uint16_t a_diag_code[32];
    uint32_t a_diag_tick_ms[32];
    uint8_t a_diag_state;
    bool a_diag_configured, a_diag_running, a_diag_terminal, a_diag_counts_valid;
    uint32_t a_pwm_pattern_count;
    uint32_t a_pwm_pattern_high_min[BRIDGE_A_PWM_PATTERN_MAX_STEPS];
    uint32_t a_pwm_pattern_high_max[BRIDGE_A_PWM_PATTERN_MAX_STEPS];
    uint32_t a_pwm_pattern_period_min[BRIDGE_A_PWM_PATTERN_MAX_STEPS];
    uint32_t a_pwm_pattern_period_max[BRIDGE_A_PWM_PATTERN_MAX_STEPS];
    uint32_t a_pwm_pending_min, a_pwm_pending_max;
    uint16_t a_pwm_pattern_high_mask, a_pwm_pattern_period_mask, a_pwm_pattern_readback_mask;
    uint32_t a_rule_nodes[32][6], a_rule_stages[8][4], a_rule_pending[6];
    uint32_t a_response_nodes[32][5], a_response_node_pending[5];
    uint32_t a_response_config[6], a_response_config_pending[6];
    uint32_t a_response_node_count, a_response_node_mask, a_response_readback_mask;
    uint32_t a_predicate_mode_values[5], a_predicate_mode_pending[5];
    uint32_t a_rule_node_count, a_rule_stage_count, a_rule_timeout_ms;
    uint32_t a_rule_node_mask, a_rule_node_readback_mask;
    uint8_t a_rule_stage_mask, a_rule_stage_readback_mask;
    bool a_rule_summary_verified;
    bool a_response_active, a_response_summary_verified;
    bool a_predicate_mode_active, a_predicate_mode_verified;
    uint32_t a_campaign_ram_flash_used;
    bool a_campaign_plan_seen, a_campaign_active;
    uint32_t a_campaign_us_baseline_code, a_campaign_us_delay_us, a_campaign_us_width_us;
    uint32_t a_campaign_us_gap_us, a_campaign_us_count, a_campaign_us_lease_ms;
    int32_t a_campaign_us_axis_first[BRIDGE_A_US_AXIS_MAX];
    int32_t a_campaign_us_axis_step[BRIDGE_A_US_AXIS_MAX];
    uint32_t a_campaign_us_axis_choices[BRIDGE_A_US_AXIS_MAX];
    uint8_t a_campaign_us_axis_field[BRIDGE_A_US_AXIS_MAX];
    uint8_t a_campaign_us_axis_count, a_campaign_us_axis_readback_mask;
    int32_t a_campaign_us_delta_code, a_campaign_us_offset_us;
    bool a_campaign_us_plan, a_campaign_us_plan_verified;
#if defined(PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A)
    uint32_t a_shape_kind, a_shape_steps, a_shape_baseline_code, a_shape_delay_us;
    uint32_t a_shape_width_us, a_shape_gap_us, a_shape_pulse_count;
    uint32_t a_shape_interval_us, a_shape_burst_count, a_shape_lease_ms;
    uint32_t a_shape_max_lateness_us, a_shape_anchor_count, a_shape_events;
    uint32_t a_shape_anchor_at_us[8];
    int32_t a_shape_anchor_delta_code[8];
    int32_t a_shape_delta_code, a_shape_offset_us;
    uint8_t a_shape_anchor_readback_mask, a_shape_anchor_config_mask;
    bool a_shape_staged, a_shape_compiled, a_shape_plan_verified;
    uint8_t a_shape_sweep_axis_count, a_shape_sweep_axis_readback_mask;
    uint8_t a_shape_sweep_axis_field[8], a_shape_sweep_axis_anchor[8];
    uint8_t a_shape_sweep_axis_choices[8];
    int32_t a_shape_sweep_axis_first[8], a_shape_sweep_axis_step[8];
    uint32_t a_shape_sweep_total;
    bool a_shape_sweep_grid_verified;
#endif
    bool a_campaign_ram_mode, a_campaign_ram_committed, a_campaign_ram_log_volatile;
    uint64_t a_campaign_running_checked_us;
    uint32_t a_us_count, a_us_applied, a_us_terminal;
    bool a_us_supported, a_us_active;
#endif
    uint32_t a_preset_code;
    uint64_t a_status_checked_us;
    uint32_t b_interval_ms, b_mask, b_samples;
    uint32_t b_pending_interval_ms, b_pending_mask, b_pending_samples;
    uint32_t b_pending_duration_ms, b_pending_frames;
    uint8_t a_pending_kind, a_output_mode, a_preset_mode;
    bool a_status_safe, a_status_fresh, a_pa10_high, a_output_unwired;
    bool a_pending_delta_down;
    bool a_program_ready, a_program_readback, a_preset_confirmed, a_preset_readback;
    bool b_streaming, b_pending_stream;
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
    uint64_t b_source_lease_until_us;
    uint64_t b_status_checked_us;
    uint32_t b_source_lease_pending_ms;
    uint32_t b_dac_pending_value, b_dac_pending_lease_ms;
    uint32_t b_dac_pending_bank, b_dac_pending_index;
    uint32_t b_v2_pending_count, b_v2_scope_samples, b_v2_capture_samples;
    uint32_t b_v2_log_total, b_v2_log_got, b_v2_log_interval_ms;
    uint8_t b_dac_pending_kind;
    uint8_t b_v2_pending_kind;
    bool b_source_lease_active, b_source_lease_pending, b_source_safe;
    bool b_gpu_on;
    uint64_t b_gpu_checked_us;
    bool b_dac_program_ready, b_dac_program_readback, b_dac_program_running;
#if defined(PICO_WEACT_FI_DEV_CONNECTED_A)
    uint64_t b_v2_watch_deadline_us;
    uint32_t b_v2_watch_timeout_ms;
    bool b_v2_watch_active;
    uint32_t b_target_sim_baseline_mv, b_target_sim_pending_lease_ms;
    uint32_t b_target_sim_pending_index;
    uint8_t b_target_sim_pending_kind;
    bool b_target_sim_configured, b_target_sim_active;
    uint64_t b_loader_delay_until_us;
    uint32_t b_loader_image_size, b_loader_next_offset, b_loader_page_size;
    uint32_t b_loader_crc_full, b_loader_crc_payload, b_loader_pending_crc;
    uint32_t b_loader_pending_offset, b_loader_pending_size;
    uint8_t b_loader_pending_data[BRIDGE_B_LOADER_CHUNK_MAX], b_loader_footer[8];
    uint8_t b_loader_mode, b_loader_pending_kind;
    bool b_loader_probe_115200, b_loader_crc_verified;
#endif
#endif
};
struct bridge
{
    struct bridge_device devices[2];
    struct bridge_packet queue[BRIDGE_QUEUE_SIZE];
    unsigned q_head, q_count;
    uint32_t used_sessions[BRIDGE_MAX_SESSIONS_PER_BOOT];
    unsigned used_count;
    uint8_t incoming[BRIDGE_FRAME_MAX];
    size_t incoming_size;
    uint32_t control_next;
    uint64_t boot_id, usb_rx_bytes, usb_tx_bytes, crc_errors, framing_errors;
    uint64_t dropped_packets, uart_errors, uart_crc_errors, usb_disconnects, request_errors;
    uint64_t start_us, last_usb_us;
    bool connected;
#if defined(PICO_V61_CONNECTED_V61_A)
    uint64_t b_last_good_us, b_drop_baseline, b_crc_baseline;
    uint32_t b_capture_id, b_expected_seq;
    bool b_good_since_start, b_start_confirmed, b_interlock_failed;
#endif
#if defined(PICO_V61_CONNECTED_DUAL_B)
    bool (*local_op)(void *, unsigned, uint32_t, uint32_t, char *, size_t);
    void *local_context;
#endif
    void (*uart_send)(void *, unsigned, const char *, size_t);
    void *context;
};
uint32_t bridge_crc32(const void *, size_t);
size_t bridge_encode(uint8_t *, size_t, uint8_t, uint32_t, uint32_t, const char *);
void bridge_init(struct bridge *, uint64_t boot_id, uint64_t now_us,
                 void (*uart_send)(void *, unsigned, const char *, size_t), void *context);
void bridge_usb_feed(struct bridge *, const uint8_t *, size_t, uint64_t now_us);
void bridge_uart_feed(struct bridge *, unsigned, const uint8_t *, size_t, uint64_t now_us);
void bridge_tick(struct bridge *, uint64_t now_us);
void bridge_connect(struct bridge *, bool, uint64_t now_us);
void bridge_uart_error(struct bridge *, unsigned, uint64_t now_us);
const struct bridge_packet *bridge_peek(const struct bridge *);
void bridge_pop(struct bridge *);
#if defined(PICO_V61_CONNECTED_DUAL_B)
void bridge_set_local(struct bridge *,
                      bool (*)(void *, unsigned, uint32_t, uint32_t, char *, size_t), void *);
#endif
#endif
