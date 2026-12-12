# Pico USB bridge protocol

The current `weact-fi-dev-dual` image with `PICO_WEACT_FI_SHAPE_DEV=ON` was
installed and `picotool` verified on the identified Pico 2 on 2026-12-12.
It retained the shape bridge and added no-output period/PMBus previews. The
[current Board A/Pico check](../../qualification/development-20261212/physical-live-port-preview-only.json)
passed two period-plan COMMITs and a synthetic PMBus dry run; the
[four-candidate shape-grid check](../../qualification/development-20261212/physical-shape-grid-after-live-port.json)
also passed with output off. Board B's simulator image is installed but its
UART is currently silent, so these checks do not qualify a LINE waveform.

## USB binary frame

All integer fields are little endian. The fixed header is equivalent to Python `struct.Struct('<4sBBHIIHH')` (20 bytes):

| Field | Type | Required value or meaning |
|---|---|---|
| magic | 4 bytes | `D61!` |
| version | u8 | 1 |
| type | u8 | request 1, response 2, measurement 3, error 4 |
| flags | u16 | 0 |
| session | u32 | 0 for control, nonzero unique per device session |
| sequence | u32 | Request sequence, echoed response/error sequence; independent measurement sequence |
| payload length | u16 | 0–2048 |
| reserved | u16 | 0 |

The payload is UTF-8 JSON. Requests deliberately use a strict flat ASCII subset: strings without escapes, no duplicates/nesting/unknown parameters, and nonnegative integer values except the development profile's numeric `delta_code` and `offset_us` in `a_us_run_unwired`. Negative zero is rejected. The final u32 is standard IEEE CRC32 of the entire header and payload. The frame parser handles fragmentation and concatenation and abandons incomplete frames after one second without new bytes. The CDC line rate field does not change either hardware UART rate. There is no USB remote-reset command.

## Requests

`session=0` starts at sequence 0 after initial connect/reconnect and provides `hello` and `diagnostics` only. Device session creation uses a new nonzero session identifier and sequence 0. Every accepted request thereafter increments that session's expected sequence, including operation errors. Invalid JSON and bad transport CRC are rejected before dispatch and do not consume a device sequence. A failed exchange should terminate the host capture; do not silently retry or infer a successful operation.

| JSON payload | Meaning |
|---|---|
| `{"op":"hello"}` | Collector identity and fixed limits |
| `{"op":"diagnostics"}` | Global byte/error/drop/occupancy counters |
| `{"op":"open","device":"A"}` | Query/verify the selected A profile on UART0 GP0/GP1 |
| `{"op":"open","device":"B"}` | Query/verify monitor_v61 on fixed B UART |
| `{"op":"query","query":"identity"}` | `ID?` |
| `{"op":"query","query":"status"}` | `ST?` |
| `{"op":"query","query":"capabilities"}` | `CAPS?` |
| `{"op":"query","query":"health"}` | B `HEALTH?` |
| `{"op":"query","query":"acq_status"}` | B `ACQ STATUS?` |
| `{"op":"configure","mask":7,"interval_ms":100,"oversample":4}` | B `ACQ CONFIG 7 100 4` |
| `{"op":"channel","channel":0,"low_mv":500,"high_mv":2500}` | B threshold metadata configuration |
| `{"op":"channel_config","channel":0}` | B `ACQ CHANNEL? 0` readback |
| `{"op":"start","mode":"finite","frames":4,"duration_ms":1000}` | B finite acquisition |
| `{"op":"start","mode":"stream","frames":0,"duration_ms":10000}` | B continuous production until time limit/cancel |
| `{"op":"stop"}` | B acquisition cancellation; preserve buffered records/terminal summary |
| `{"op":"keepalive"}` | Renew this device's 5-second session lease |
| `{"op":"close"}` | Cancel B if running and release this device session |

Ranges: mask 1–7; interval 10–10000 ms; oversample 1–16; channel 0–2; low/high 0–3300 mV with low < high; finite frames 1–100000; stream frames exactly 0; duration 10–120000 ms. Firmware may reject combinations that fail its more detailed resource/rate/bounds validation. Capabilities and channel readback should be saved in the host experiment before starting.

A query is the only A operation in the default `standalone` and optional `connected-legacy` builds. The optional `connected-v61` build adds the typed A operations below. No frame can carry an arbitrary UART command. Sessions cannot share an open device or reuse a previous nonzero session ID during the same Pico boot.

The default `standalone` build requires A `fw=lab_v61 ver=61` at 115200 baud. The optional `connected-legacy` build requires `fw=dutbus ver=3` at 921600 baud. The optional `connected-v61` and `connected-v61-dual` builds require all four exact tokens `fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim` at 921600 baud, so a V2 A image cannot be mistaken for the connected V6.1 extension. The first three profiles require B `fw=monitor_v61 ver=61`; the dual profile requires `fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1`, always at 921600 baud. `hello` advertises the selected profiles and expected identity. The profile is fixed at build time; a request cannot change it.

For `connected-v61-dual` only, setting the Pico USB CDC baud to 1200 requests
RP2350 ROM UF2 boot mode. The main loop first closes the bridge sessions and
stops managed outputs, then reboots into the ROM bootloader. This path was
exercised on the Pico 2 bench on 10 December 2026; it supports remote UF2
recovery but does not replace BOOTSEL if USB CDC itself fails to enumerate.

### Connected V6.1 A control

Only `pico_v61_connected_a` accepts this allowlist. Each object has exactly the displayed keys; unknown fields, raw UART text and duplicate keys are rejected. The output unit is a 12-bit HRTIM duty code, not a DAC voltage code. These are command examples on the USB frame, never text sent directly to the UART by the host.

| USB request JSON | A UART line |
|---|---|
| `{"op":"set_period","period_counts":8059}` | `PER 8059` |
| `{"op":"set_limits","min_counts":96,"max_counts":7963}` | `LIM 96 7963` |
| `{"op":"table_begin","bank":0,"length":2}` | `WAVE_TABLE_BEGIN 0 2` |
| `{"op":"table_set","bank":0,"index":0,"value":2048}` | `WAVE_TABLE_SET 0 0 2048` |
| `{"op":"table_commit","bank":0,"crc":714041679}` | `WAVE_TABLE_COMMIT 0 714041679` |
| `{"op":"program_begin","segments":1}` | `PROGRAM_BEGIN 1` |
| `{"op":"program_segment","index":0,"bank":0,"period_ms":200,"low_code":128,"high_code":3967,"phase":0,"interpolation":1,"repetitions":2,"duration_ms":400}` | `PROGRAM_SEG 0 0 200 128 3967 0 1 2 400` |
| `{"op":"program_commit"}` | `PROGRAM_COMMIT` |
| `{"op":"program_status"}` | `PROGRAM?` |
| `{"op":"preset_hrpwm","duty_code":2048}` | `PRESET HRPWM 2048` |
| `{"op":"preset_program"}` | `PRESET PROGRAM` |
| `{"op":"profile_status"}` | `PROFILE?` |
| `{"op":"profile_clear"}` | `PROFILE_CLEAR` |
| `{"op":"play_unwired","lease_ms":1000,"ack_reduced_protection":1}` | `PLAY_UNWIRED 1000 1` |
| `{"op":"run_program","lease_ms":1000,"program_crc":4209850272}` | `RUN_PROGRAM 1000` |
| `{"op":"run_program_unwired","lease_ms":1000,"program_crc":4209850272,"ack_reduced_protection":1}` | `RUN_PROGRAM_UNWIRED 1000 1` |
| `{"op":"run_hrpwm","duty_code":2048,"lease_ms":1000}` | `RUN_HRPWM 2048 1000` |
| `{"op":"run_hrpwm_unwired","duty_code":2048,"lease_ms":1000,"ack_reduced_protection":1}` | `RUN_HRPWM_UNWIRED 2048 1000 1` |
| `{"op":"stop"}` | `STOP` |

Before configuration, query A `status` and require `armed=0 out=0 flt=0 pa9=1 prot_state=1 unwired=0` and a definite `pa10` value. After `program_commit`, query `program_status` and then a fresh `status` before either program run. After period/limits configuration, query a fresh `status` before either manual carrier run. The Pico accepts a run only within 500 ms of its safe A status reply. Normal wired runs require `pa10=0`; explicitly acknowledged unwired runs require `pa10=1`. The unwired commands are for the exact connected V2 bench where PA10 has no wire. They bypass only that input during the Board A firmware's managed finite output lease; global `prot_state=1` remains in effect, and `unwired=0` after disarm. The USB request must contain numeric `ack_reduced_protection=1` exactly. This is reduced protection, not equivalent to a wired interlock. Pico never drives GP9 and never sends `PROT STATE 0`.

The Pico stores all table points and segments in fixed arrays, checks table completeness and CRC32 before table commit, computes the program CRC32, and requires the firmware's `PROGRAM_COMMIT`/`PROGRAM?` readback to match the local CRC and duration. Table CRC covers little-endian uint32 length then little-endian uint16 values; program CRC covers little-endian uint32 count then each segment's eight uint32 values plus the referenced table CRC. A program run request must carry that exact program CRC. Duty code to HRTIM compare uses `(code * period_counts + 2047) / 4095` with integer division; endpoints must remain inside `LIM`.

A preset is a saved selection of HRPWM duty or committed program. `preset_hrpwm` requires a valid local period/limits and `preset_program` requires committed program readback. Pico checks the full PROFILE reply, then requires a separate `profile_status` readback and fresh disarmed `status` before `play_unwired`. The same current B acquisition and numeric reduced-protection acknowledgement required by `run_program_unwired` apply. `play_unwired` requires a finite lease covering any program duration. The connected Pico profile does not expose wired `PLAY` because this bench has no wired PA10 interlock and no typed wired ARM operation.

`set_period` accepts 256–65503 counts. `set_limits` accepts `96 <= min <= max <= period-96`. Table bank is 0–3, length 2–64, value 0–4095. Program count is 1–8; segment period is 20–10000 ms, low/high codes 128–3967 in ascending order, phase 0–65535, interpolation 0 hold / 1 linear / 2 nearest, repetitions 1–1500, and duration 1–30000 ms. Total program duration is at most 30000 ms. All four run commands accept leases of 100–30000 ms; a program lease must cover the total duration.

Before either run request, B must have a verified acquisition-capable session (`monitor_v61` in the connected-A profile or `connected_b_v61` in the dual profile), a confirmed active acquisition, configured interval at most 1000 ms, and at least one current, CRC-valid `R` record from its confirmed capture. B `R` capture and sequence must remain continuous; CRC failure, malformed record, queue drop, UART error, terminal `E`, or a gap longer than `3 * interval_ms + 500 ms` causes Pico to send A `STOP` and invalidates the A control session. B acquisition and A control use separate session IDs and request sequences.

The Pico validates a successful active program run as `running=1 armed=1 out=1 unwired=<requested>` with the expected CRC and duration. A one millisecond program can finish before its start reply; the Pico also accepts the safe completed report `running=0 complete=1 cancelled=0 armed=0 out=0 unwired=0` with the same CRC and duration. This means accepted and completed, not active. A manual carrier start requires `armed=1 out=1 unwired=<requested>` and exact period, compare, code and lease readback. A `program_status` request is rejected while a manual carrier is active because that firmware report describes program state only.

The A transport lease is 5 seconds and only an accepted A `keepalive` renews it in this profile. A firmware's output lease is separate, finite and nonrenewable. A `close`, transport expiry, USB disconnect, B loss, UART timeout, or UART fault sends `STOP` if the UART remains available. A `STOP` request during an untagged pending A UART transaction sends the abort but responds `stop_sent_unconfirmed`; it never treats a late earlier reply as STOP acknowledgment. A normal STOP reply is confirmed only when it contains `armed=0 out=0 pa9=1 unwired=0`. If Pico loses power or the UART fails, the A firmware's own lease/fault gate is the fallback. No operation replays on reconnect.

## WeAct fault injection development profile

`weact-fi-dev-dual` inherits the connected V7.8 typed operations and adds the requests below. Its normal B session requires `fw=tester ver=3 ext=weact_stm32g474ceu6_target_sim_dev profile=dual_mode acq=1`. The historical `connected_b_v61` image is accepted only in a loader-restricted B session. `Client.open_loader_b()` verifies either exact application identity or `fw=tboot ver=1`; normal `Client.open("B")` requires the identity advertised by Pico HELLO.

| USB request JSON | UART line | Additional bound |
|---|---|---|
| `{"op":"a_campaign_axis","field":"lease_ms","first_direction":"up","first":1200,"step_direction":"down","step":100,"choices":3}` | `FI_CAMP_AXIS lease_ms 1200 -100 3` | Development profile only; Pico admits first/step 0–4000 ms and 1–32 choices; Board A checks every candidate against its 100–4000 ms lease range |
| `{"op":"a_campaign_offset","offset_ms":5}` | `FI_CAMP_OFFSET 5` | Development profile only; 0–2147 ms; Pico checks the returned `offset_ms` before accepting the setting |
| `{"op":"a_campaign_axis","field":"offset_ms","first_direction":"up","first":5,"step_direction":"up","step":2,"choices":3}` | `FI_CAMP_AXIS offset_ms 5 2 3` | Development profile only; every offset candidate must be 0–2147 ms; Board A checks the full waveform and lease before commit |
| `{"op":"a_campaign_predicate_mode","mode":2,"minimum_mv":900,"maximum_mv":1100,"cooldown_ms":25,"timeout_ms":900}` | `FI_CAMP_PRED_MODE 2 900 1100 25 900` | Modes 1 inside, 2 outside, 3 at least, 4 at most; Pico requires exact `FI_CAMP_PRED?` readback before RUN |
| `{"op":"a_campaign_predicate_mode_readback"}` | `FI_CAMP_PRED?` | Confirms mode, bounds, cooldown, and trigger timeout against the accepted request |
| `{"op":"a_campaign_response_begin","nodes":1,"window_start_ms":0,"window_end_ms":300,"timeout_ms":500,"cooldown_ms":0,"active_watchdog_ms":600}` | `FI_CAMP_RESPONSE_BEGIN 1 0 300 500 0 600` | Development profile only; 1–32 nodes, inclusive window end < timeout ≤ 5000 ms, cooldown 0–10000 ms, watchdog from timeout to 5000 ms |
| `{"op":"a_campaign_response_node","index":0,"kind":2,"lower":200,"upper":400,"run_length":0,"maximum_gap_ms":0}` | `FI_CAMP_RESPONSE_NODE 0 2 200 400 0 0` | Index within declared count; kind 1 SENSE range, 2 signed SENSE delta, 4 elapsed range, 5 SENSE run, 6–8 AND/OR/NOT. Kind 3 PA10 is rejected on this hardware profile |
| `{"op":"a_campaign_response_node_readback","index":0}` | `FI_CAMP_RESPONSE_NODE? 0` | Exact index, node kind, bounds, run length, and maximum gap check; overwrite clears earlier verification |
| `{"op":"a_campaign_response_readback"}` | `FI_CAMP_RESPONSE?` | Requires all indexed node readbacks, then exact node mask, six begin fields, valid flag, and complete 32-bit summary hash before RUN |
| `{"op":"a_campaign_commit_ram_unwired","ack_reduced_protection":1}` | `FI_CAMP_COMMIT_RAM_UNWIRED 1` | Development profile only; requires a plan in this A session, complete trigger/predicate/response readback, and fresh safe A status. Reply must have `state=0 ready=1 log_used=0 storage=ram volatile=1 log_volatile=0` |
| `{"op":"a_campaign_run_ram_unwired","ack_reduced_protection":1}` | `FI_CAMP_RUN_RAM_UNWIRED 1` | Development profile only; requires an accepted RAM commit in this A session, fresh safe A status with PA10 high, and the same complete readback guards. Reply must have `state=1 ready=1 storage=ram volatile=1 log_volatile=1` and unchanged `flash_used` |
| `{"op":"clone_follow_unwired","capture_ms":1,"period_min_ticks":248,"period_max_ticks":256,"high_min_ticks":50,"high_max_ticks":190,"lease_ms":1000,"ack_reduced_protection":1}` | `FI_CLONE_FOLLOW_UNWIRED 1 248 256 50 190 1000 1` | Development profile only; input and passive LINE preflight capture 1–3 ms, period bounds 8–2046 TIM2 ticks, high minimum ≥3 ticks and maximum ≤period minimum−3, HRTIM timeout within 65,503 counts, lease 100–30,000 ms. Requires fresh safe Board A status and a longer live Board B GPU source lease |
| `{"op":"clone_follow_extend_unwired","capture_ms":1,"period_min_ticks":248,"period_max_ticks":256,"high_min_ticks":50,"high_max_ticks":190,"extend_counts":400,"lease_ms":1000,"ack_reduced_protection":1}` | `FI_CLONE_FOLLOW_EXTEND_UNWIRED 1 248 256 50 190 400 1000 1` | Same preflight and lease guards as identity mode. Positive extension is at least 96 HRTIM counts and must satisfy `extend_counts + 96 ≤ [32 × (period_min_ticks − high_max_ticks)] / 2`, reserving at least half the admitted minimum low interval plus a 96-count margin |
| `{"op":"clone_follow_status"}` | `FI_CLONE_FOLLOW?` | After accepted start, requires `configured=1` and validates the requested envelope, exact `extend_counts` and mode, measured extrema and period means, timeout, loss, source-edge count, output state, and remaining lease; `stop` ends the finite mode |
| `{"op":"a_diag_config","interval_ms":10,"count":3,"low_code":100,"high_code":200}` | `FI_DIAG_CFG SENSE 10 3 100 200` | Disarmed SENSE recorder; 10–100 ms interval, 2–32 samples, 12-bit inclusive low/high thresholds. Requires fresh safe Board A status and no active Board A campaign or output |
| `{"op":"a_diag_start"}` | `FI_DIAG_START` | Begins a configured finite capture while Board A remains disarmed; confirms capture ID and exact configuration |
| `{"op":"a_diag_status"}` | `FI_DIAG?` | Read during capture or after completion; validates state, counts, thresholds, CRC, and `armed=0 out=0` |
| `{"op":"a_diag_page","page":0}` | `FI_DIAG_PAGE 0` | Reads terminal samples, eight per page, in order from page 0; validates ID, state, page position, count, CRC and each raw code/timestamp; final page must match the canonical FAD1 CRC32 |
| `{"op":"a_diag_cancel"}` | `FI_DIAG_CANCEL` | Cancels an active recorder and seals its valid sample prefix; `stop` also stops capture but invalidates Pico readback state |
| `{"op":"a_campaign_trigger_pwm_pattern","steps":16,"timeout_ms":900}` | `FI_CAMP_TRIG_PWM_PATTERN 16 900` | Source accepts 1–16 consecutive PWM-IN periods; Pico checks the returned `trig_steps` count before accepting indexed steps; a 16-step high-time-only match passed a physical run, while 16-step period bounds remain untested |
| `{"op":"a_campaign_trigger_pwm_period_step","index":0,"minimum_period_ticks":248,"maximum_period_ticks":256}` | `FI_CAMP_TRIG_PWM_PERIOD_STEP 0 248 256` | High-time step accepted first; period 8–2046 ticks, min ≤ max, high-time minimum < period maximum |
| `{"op":"a_campaign_trigger_pwm_step_readback","index":0}` | `FI_CAMP_TRIG_PWM_STEP? 0` | Checks returned `index`, `hi_min`, `hi_max`, `per_min`, and `per_max` against the saved step; omitted period bounds must read `0`/`0` |
| `{"op":"target_sim_config","period_min_ticks":248,"period_max_ticks":256,"high_min_ticks":70,"high_max_ticks":90,"match_periods":2,"release_periods":2,"success_attempt":3,"baseline_mv":1000,"response_mv":1500}` | `TARGET_SIM_CONFIG 248 256 70 90 2 2 3 1000 1500` | Period 8–4095 ticks; high-time 1–2046 ticks and high maximum < period minimum; match/release 1–1024; attempt 1–64; each voltage 0–3300 mV |
| `{"op":"target_sim_run","lease_ms":1000}` | `TARGET_SIM_RUN 1000` | 100–30000 ms nonrenewing lease, fresh safe A and passive B status |
| `{"op":"target_sim_status"}` / `{"op":"target_sim_stop"}` | `TARGET_SIM?` / `TARGET_SIM_STOP` | STOP cancels the emulator and turns B DAC S off |
| `{"op":"target_sim_attempt","index":0}` | `TARGET_SIM_ATTEMPT? 0` | Read Board B TIM2 statistics for a completed matched attempt: count, min/max/sum period ticks and min/max/sum high ticks; index 0–63 |
| `{"op":"b_loader_identity"}` | `ID?` | Exact old app, new app, or tboot identity |
| `{"op":"b_loader_enter"}` | `SOURCE_LEASE 0`, `BOOT`, then `ID?` | A/B off and safe; final verified tboot identity at 115200 baud |
| `{"op":"b_loader_erase","size":520}` | `ERASE 520` | Image 520–245752 bytes, multiple of 8, fresh safe A |
| `{"op":"b_loader_write","offset":0,"data":"..."}` | `W 0 ...` | Ordered 8-byte-aligned offset, uppercase hex, 8–48 bytes per chunk; first chunk validates stack/reset vectors, image length and marker |
| `{"op":"b_loader_crc","size":520,"crc":123456789}` | `CRC 520` | Full image written, embedded payload CRC and trailing `FFFFFFFF` checked, Pico stream CRC and loader CRC equal request CRC |
| `{"op":"b_loader_go"}` | `GO`, then `ID?` | CRC confirmed; switches B to 921600 baud and requires exact target simulator B identity before replying |

### Period DMA and PMBus preview bridge

The `weact-fi-dev-dual` profile has these typed Board A requests for offline
staging and targetless checks. The current Board A build reports
`run_available=0` for both backends. Pico has no period DMA RUN operation and
no PMBus transaction operation. A status reply advertising period RUN is
rejected by this bridge. Staging requires a verified, fresh, disarmed Board A
`ST?` with all output and diagnostic work idle.

| USB request JSON | Board A UART command | Guard and meaning |
|---|---|---|
| `{"op":"a_period_status"}` | `FI_PERIOD?` | Confirms `mode=hrtim_dma_unwired_dev`, `run_available=0`, active/ready flags, step and period counts, `prepare_cycles`, and output state. |
| `{"op":"a_period_begin","background_code":2048,"post_code":2048,"lease_periods":22,"step_count":2,"minimum_code":1000,"maximum_code":3000}` | `FI_PERIOD_BEGIN 2048 2048 22 2 1000 3000` | Code fields 1–4094; post must equal background; minimum ≤ both codes ≤ maximum; lease 3–1026 carrier periods; steps 1–32. Clears earlier staging. |
| `{"op":"a_period_step","index":0,"start_period":0,"end_period":10,"duty_code":2048}` | `FI_PERIOD_STEP 0 0 10 2048` | Indices must be consecutive from zero; intervals contiguous, increasing, and end by period 1024. Code stays in the admitted range. The last end needs at least two tail periods and `end_period × carrier_period ≤ 43,520,000` HRTIM counts. |
| `{"op":"a_period_commit"}` | `FI_PERIOD_COMMIT` | Requires all declared steps and exact `ready=1 periods=<final> transfer=<final+1> prepare_cycles=<cycles>` reply. The DWT count covers COMMIT preparation, not trigger latency. Compiles a finite comparison sequence without enabling output. |
| `{"op":"a_pmbus_status"}` | `FI_PMBUS?` | Confirms unwired preview, no target profile, closed bus, and 170 MHz clock. |
| `{"op":"a_pmbus_dry_run"}` | `FI_PMBUS_DRYRUN` | Checks the synthetic PMBus plan and fail-closed Board A port while disarmed. It neither opens I²C1 nor drives PA15/PB7. |
| `{"op":"a_timing_status"}` | `CNT?` | Reads Board A's uptime, maximum foreground-loop time, maximum command time, and maximum SysTick time. These are execution counters, not electrical trigger-to-LINE latency. |

The period planner uses 12-bit duty codes and the configured HRTIM carrier,
not rail millivolts. These commands do not verify electrical phase, LINE
voltage, a regulator response, or PMBus timing. Physical DMA output remains
gated until independent waveform timing is measured.

### Passive PIO observer

The development Pico 2 profile samples the existing input-only GP10 (Board A
PA9 gate) and GP11 (LINE) leads. A capture waits for PA9 high then falling;
its first sample is the falling-gate origin. It uses a 256 KiB PIO/DMA buffer
and releases resources on a 5 s arm timeout or a bounded capture timeout.
Only a completed capture permits raw or transition pages. See the
[observer contract](PIO_OBSERVER.md) for sample ordering, bounds, and limits.
An immediate snapshot uses the same input-only path without a GP10 trigger;
its first sample has no external trigger timestamp.

| USB request JSON | Meaning |
|---|---|
| `{"op":"pico_observer_arm","rate_mhz":150,"duration_us":6990}` | Arm a 150 MHz (6.667 ns grid) capture for 1–6990 µs, or use 75 MHz (13.333 ns grid) for 1–13981 µs. Does not drive the leads. |
| `{"op":"pico_observer_snapshot","rate_mhz":150,"duration_us":6990}` | Start the same bounded input-only capture immediately, including when GP10 reads low. |
| `{"op":"pico_observer_status"}` | Report idle, armed, capturing, analyzing, complete, timeout, error, or canceled; completed summary includes digital transition counts, first observed edges, and `edge_trunc`. Analysis runs in bounded chunks while USB/UART service continues. |
| `{"op":"pico_observer_cancel"}` | Stop and release the capture hardware. |
| `{"op":"pico_observer_raw","offset":0,"count":16}` | Read 1–16 packed 32-bit words from a completed capture; each holds 16 paired samples. |
| `{"op":"pico_observer_edges","offset":0,"count":8}` | Read 1–8 indexed transitions with sample index and new two-bit level. The index retains the first 16,384 transitions; `truncated=1` means later transitions require raw-word decoding. |

The sample grid is configured from the Pico clock; it is not an electrical
calibration or a target-rail voltage measurement. An idle Board A with no PA9
fall should produce a timeout and no captured waveform.

### Microsecond campaign development bridge

The `weact-fi-dev-dual` extension adds typed USB requests for Board A's
RAM-only, one-point microsecond PWM campaign. The Pico sends only these fixed UART
commands; Board A owns trigger evaluation, HRTIM output, timing, stopping, and the
attempt journal. These commands require the matching Board A development firmware.

| USB request JSON | Board A UART command |
|---|---|
| `{"op":"a_campaign_pwm_plan_us","baseline_code":2048,"delta_code":-480,"delay_us":30100,"width_us":100,"gap_us":20,"count":2,"lease_ms":1000}` | `FI_CAMP_PWM_PLAN_US 2048 -480 30100 100 20 2 1000` |
| `{"op":"a_campaign_offset_us","offset_us":-30000}` | `FI_CAMP_OFFSET_US -30000` |
| `{"op":"a_campaign_us_plan_readback"}` | `FI_CAMP_US_PLAN?` |
| `{"op":"a_campaign_axis","field":"delay_us","first_direction":"up","first":30100,"step_direction":"up","step":50,"choices":2}` | `FI_CAMP_AXIS delay_us 30100 50 2` |
| `{"op":"a_campaign_us_axis_readback","index":0}` | `FI_CAMP_US_AXIS? 0` |

Plan and offset acknowledgements, and the explicit plan query, must match the
complete ordered line `OK unit=us baseline_code=<code> delta_code=<signed> delay_us=<us>
offset_us=<signed_us> width_us=<us> gap_us=<us> count=<n> lease_ms=<ms> points=1 trig=8`.
The Pico rejects missing, reordered, duplicate, extra, or changed fields. A fresh
explicit plan query is required before RAM commit. Plan bounds are baseline code
1–4094; signed delta code −4093–4093 with the final code also 1–4094; delay
0–58000 µs; signed offset −58000–58000 µs; width 20–10000 µs; gap
0–10000 µs, at least 20 µs for multiple pulses; count 1–64; and lease
100–1000 ms. Board A checks the full effective timeline before commit.

In microsecond mode, the eight allowed axis names are `baseline_code`,
`delta_code`, `delay_us`, `offset_us`, `width_us`, `gap_us`, `count`, and
`lease_ms`. Each axis uses its named unit, supports a signed step, and has
1–32 choices. The Pico checks each axis's candidate range, rejects duplicate
fields, admits at most eight axes and at most 500 combinations, and requires
every configured index to be queried. The exact ordered axis reply is
`OK index=<n> field=<name> first=<signed> step=<signed> choices=<n>`.
Legacy millisecond axis names and `a_campaign_axis_point` are rejected while
the microsecond plan is active. Board A performs the final combined waveform,
resource, and RAM journal admission checks.

Before a microsecond RAM commit or run, the bridge also requires a configured
`FI_CAMP_RULE_*` trigger with complete node, stage, and summary readbacks and a
configured `FI_CAMP_RESPONSE_*` target response with complete readbacks. The
response must contain at least one SENSE range, signed SENSE delta, or SENSE
run node. Board A checks the complete response graph. The existing
`a_campaign_commit_ram_unwired` and `a_campaign_run_ram_unwired`
operations retain their numeric `ack_reduced_protection=1` requirement and
fresh safe Board A status guard. A plan or offset change invalidates the plan
readback and previous RAM commit; an axis addition requires its own readback.
`a_campaign_status` requires `us_mode=1`, the expected `offset_us`,
`us_terminal` 0–6, `us_fault` 0–9, and `us_detail` 0–7 in microsecond mode.
Detail 1 reports a deterministic stale-rule-match abort during the guarded
handoff; higher details distinguish preparation, output guard, timer, and
match failures.

### Optional shaped microsecond campaign bridge

`PICO_WEACT_FI_SHAPE_DEV=ON` extends only the `weact-fi-dev-dual` build. It
requires a matching Board A image built with `BOARD_A_FI_SHAPE_DEV=1` and
`BOARD_A_FI_US_DEV=1`. Both optional images are now part of the installed
combined Board A/Pico pair, but the current pair has no active waveform
qualification. It retains the bounded USB frame,
session, identity, status, and RAM campaign guards above. There is no raw UART
forwarding. All numeric JSON values are integral decimal values; extra or
missing fields and negative zero are rejected.

| USB operation and fields | Board A UART command |
|---|---|
| `a_campaign_shape_plan`: `kind`, `baseline_code`, `delta_code`, `delay_us`, `offset_us`, `width_us`, `lease_ms` | `FI_CAMP_SHAPE_PLAN kind baseline_code delta_code delay_us offset_us width_us lease_ms` |
| `a_campaign_shape_timing`: `pulse_count`, `gap_us`, `burst_count`, `interval_us`, `steps` | `FI_CAMP_SHAPE_TIMING pulse_count gap_us burst_count interval_us steps` |
| `a_campaign_shape_anchor`: `index`, `at_us`, `delta_code` | `FI_CAMP_SHAPE_ANCHOR index at_us delta_code` |
| `a_campaign_shape_dormant_anchor`: `index`, `at_us`, `delta_code` | `FI_CAMP_SHAPE_DORMANT_ANCHOR index at_us delta_code` |
| `a_campaign_shape_lateness`: `max_lateness_us` | `FI_CAMP_SHAPE_LATENESS_US max_lateness_us` |
| `a_campaign_shape_compile` | `FI_CAMP_SHAPE_COMPILE` |
| `a_campaign_shape_readback` | `FI_CAMP_SHAPE?` |
| `a_campaign_shape_anchor_readback`: `index` | `FI_CAMP_SHAPE_ANCHOR? index` |
| `a_campaign_shape_dormant_anchor_readback`: `index` | `FI_CAMP_SHAPE_DORMANT_ANCHOR? index` |
| `a_campaign_shape_axis`: `field`, `anchor_index`, signed `first`, signed `step`, `choices` | `FI_CAMP_SHAPE_AXIS field_id anchor_index first step choices` |
| `a_campaign_shape_axis_readback`: `index` | `FI_CAMP_SHAPE_AXIS? index` |
| `a_campaign_shape_axis_clear` | `FI_CAMP_SHAPE_AXIS_CLEAR` |
| `a_campaign_shape_grid_readback` | `FI_CAMP_SHAPE_GRID?` |

`kind` is 1 rectangle, 2 ramp, 3 triangle, or 4 piecewise. The duty code
baseline is 1–4094; each signed delta is −4095–4095 and every resulting duty
code must be 1–4094. Delay is 0–58000 µs, offset −58000–58000 µs, width
40–10000 µs, and lease 100–1000 ms. Timing admits 1–16 pulses, gap
0–10000 µs, 1–8 bursts, interval 0–10000 µs, and 0–8 steps. Gap must be zero
for one pulse and at least 20 µs for multiple pulses; interval has the same
rule for bursts. Ramp and triangle need 2–8 steps with at least 20 µs per
step. Piecewise accepts 1–8 contiguous anchors, starting at time zero with
at least 20 µs between anchors and from the last anchor to pulse end. The
first action must be at least 100 µs after start, the final restoration at
most 59000 µs, with at most 32 points per burst and 128 total events. Maximum
per-event lateness is 0–10 µs.

PLAN, TIMING, LATENESS, COMPILE, and the explicit shape query require the
exact ordered Board A `OK unit=us staged=1 compiled=... kind=... steps=...
baseline_code=... delta_code=... delay_us=... offset_us=... width_us=... gap_us=...
pulse_count=... interval_us=... burst_count=... lease_ms=...
max_lateness_us=... anchor_count=... events=...` line. Anchor writes and
queries require exact `OK index=... at_us=... delta_code=...`. Only an explicit
post-compile shape query and queries of every anchor establish the readback
state needed for RAM commit or run. Any shape edit invalidates that state and
the prior RAM commit. A wrong or malformed Board A acknowledgment invalidates
the A session.

The older fixed-point axis API, `a_campaign_axis`, accepts only `baseline_code`, `delay_us`,
`offset_us`, `burst_interval_us`, `burst_count`, and `lease_ms`, plus
`delta_code` for a single-pulse rectangle. `a_campaign_us_axis_readback`
confirms each axis with the exact field name. The existing RULE trigger,
SENSE response, per-index readbacks, at most 500 sweep combinations, and
explicit `ack_reduced_protection=1` RAM commit/run guards still apply. Board A
performs the final combined candidate, compare table, and journal admission
checks. Pico does not attest analog voltage, rail behavior, or physical timing.

The newer optional shape-grid path uses `a_campaign_shape_axis` and supports
all 16 shape fields: `kind`, `baseline_code`, `delta_code`, `delay_us`,
`offset_us`, `width_us`, `gap_us`, `pulse_count`, `interval_us`, `burst_count`,
`lease_ms`, `max_lateness_us`, `steps`, `anchor_count`, `anchor_at_us`, and
`anchor_delta_code`. The last two use a nonzero `anchor_index` when needed;
all scalar fields require zero. The bridge sends numeric field IDs 1–16 in
that order and checks the exact echo `OK index=<append index> field=<id>
anchor_index=<slot> first=<signed> step=<signed> choices=<n>`. Each axis must
be queried before RAM commit. Up to eight distinct coordinates, 1–32 choices
per axis, and 64 Cartesian candidates are admitted; the Board A RAM reserve
usually sets a lower practical bound. Signed endpoints and steps must stay
inside each field's limits. A multi-choice axis requires a nonzero step; a
single-choice axis requires zero. Legacy `a_campaign_axis` and new shape
axes cannot be mixed.

Stage all anchors before `a_campaign_shape_compile`. Active anchors require
piecewise kind and contiguous indices below the base `anchor_count`.
`a_campaign_shape_dormant_anchor` stores later slots without increasing the
base count, including with a non-piecewise base. Every staged anchor must have
`at_us <` the base width. After compile, query the shape and every active and
dormant anchor. The grid may then sweep `anchor_count` into pre-staged dormant
slots; Board A checks every candidate at RAM commit. Axis order is preserved
for axis-0-fastest candidate enumeration. Any base or anchor edit clears the
grid and its verified state.

`a_campaign_shape_axis_clear` returns the exact
`OK axes=0 total=0 ready=0 anchor_mask=<mask>`. After RAM commit,
`a_campaign_shape_grid_readback` requires the exact
`OK axes=<n> total=<product> ready=1 anchor_mask=<mask>` before RUN. The
bridge checks the full product, anchor mask, axis echo, active/dormant anchor
echo, and Board A campaign total, and invalidates the A session on a wrong
UART acknowledgment. The preceding shape-grid image passed six
[no-output COMMIT cases](../../qualification/development-20261212/shape-grid-commit-regression-py39.json),
and the current combined image passed a
[four-candidate RAM COMMIT](../../qualification/development-20261212/physical-shape-grid-after-live-port.json);
LINE waveform and target-rail behavior are still unqualified. The offline planner and saved-log validator are in
[shape_campaign.md](../../board_a_host/docs/shape_campaign.md).

### Optional targetless TIM3 microsecond bridge

`PER` and `LIM` invalidate Pico's cached Board A capability and safe readback. A physical runner should use `a_us_status` once before changing output settings to confirm the optional image, then use it again after the last `set_period` or `set_limits` and a fresh safe `ST?`. A shot request made after configuration with only the earlier capability probe is rejected before Board A output.

This source adds three typed requests for a Board A image built with `BOARD_A_FI_US_DEV=1`. The normal Board A image does not implement these UART commands. `a_us_status` sends `FI_US?` and verifies the entire ordered reply: `mode=tim3_pwm_unwired_dev time_unit=us output_unit=duty_code_12bit active terminal applied due_us armed out unwired`. Terminal codes are 0 running/unused, 1 done, 2 cancelled, 3 missed deadline, 4 timer fault, and 5 output fault. An active reply must say `armed=1 out=1 unwired=1`; an inactive reply must say all three are zero and `due_us=0`. A complete three-pulse shot must report `terminal=1 applied=6`.

`a_us_run_unwired` accepts exactly the following ten JSON fields (including `op`):

```json
{"op":"a_us_run_unwired","ack_reduced_protection":1,"baseline_code":2048,"delta_code":331,"delay_us":351,"offset_us":-60,"width_us":198,"gap_us":150,"count":3,"lease_ms":100}
```

The UART line is `FI_US_RUN_UNWIRED 1 2048 331 351 -60 198 150 3 100`. Baseline is 1–4094 duty codes; signed delta is −4093–4093 and the resulting duty remains within configured HRTIM compare limits. Delay is 0–58,000 µs, signed offset is −58,000–58,000 µs, width is 20–10,000 µs, gap is 0–10,000 µs (at least 20 for multiple pulses), count is 1–64, and the nonrenewing Board A output lease is 100–1000 ms. The normalized first action must be at least 100 µs after TIM3 starts; final restoration must be within 59,000 µs. Pico requires a previously valid `a_us_status`, a fresh safe Board A `ST?` with PA10 high, no other Board A output/campaign, exact numeric acknowledgment, live Board B GPU/source lease, and active bounded Board B `v2_watch_line_start` on LINE with at least 150 ms left. It excludes Board B target simulation. Board A also checks its own guards and plan. This mode has a TIMER trigger only; the quantities are duty codes and microseconds, not rail millivolts or a target response sweep.

`a_us_cancel` sends `FI_US_CANCEL` only while the bridge believes the shot active. A valid cancellation reports `active=0 terminal=2 armed=0 out=0 unwired=0`. If Board A already completed and returns `ERR FI_US_NOT_RUNNING`, Pico treats the result as unconfirmed, requests A `STOP`, requests Board B `WATCH STOP` and `SOURCE_LEASE 0`, and invalidates the sessions. A malformed status, UART timeout, UART overrun, WATCH deadline, B source loss, A close, or USB disconnect while the shot is active likewise requests both boards to stop. Those UART stop requests are unacknowledged on transport failure; the finite Board A and Board B leases remain the fallback.

For physical qualification, start Board B WATCH while A is off, then run A and poll `a_us_status` until its terminal report before `v2_watch_line_finish`. A WATCH threshold around 90 ns first sees the passive LINE duty change to Board A's selected baseline, before TIM3 actions. The resulting 2,048-pair snapshot can contain the three later action pulses. At the present carrier it retains about 1.5 ms after that handoff, so admitting a shot up to 59 ms does **not** mean WATCH verifies its complete waveform; longer plans need another capture strategy. The first runner qualifies only the fixed 1.185 ms three-pulse plan. `v2_watch_line_finish` is rejected while A remains active; `v2_watch_line_stop` or A `stop` during an active shot requests both A and B to stop. After a successful WATCH finish, `SOURCE_LEASE 0` makes B passive without erasing the retained snapshot; typed `v2_capture_dump` reads all 2,048 period/high pairs. The Pico GP11 edge counter may miss edges and is only a coarse diagnostic. WATCH does not provide a shared electrical timestamp for TIM3 start or measure a target rail.

All loader operations use the existing bounded binary USB frames and UART reply envelope. The host must send A `keepalive` and query fresh safe A `ST?` at least every 250 ms during writes and immediately before CRC/GO; Pico requires an A safe status within 500 ms for erase/write/CRC/GO. A safe, idle A session may remain open for up to 20 seconds while B is in tboot to cover erase. A loader error leaves B in its resident loader for another bounded attempt; neither Pico nor host sends arbitrary UART text or loader `RD` commands.

For a PWM pattern campaign, configure every high-time step, optionally configure period bounds, then read back every step before `a_campaign_run_unwired`. Pico rejects RUN until a campaign plan has been configured in the current A session and all configured steps have exact readback. A successful high-time or period overwrite invalidates that step's earlier readback; a new campaign plan or PWM pattern invalidates all earlier step readbacks. A mismatched reply invalidates the A session and requires reopening and reconfiguration.

The RAM campaign operations retain the same plan, trigger, predicate, response, and sweep configuration calls. `a_campaign_commit_ram_unwired` and `a_campaign_run_ram_unwired` each require numeric `ack_reduced_protection=1` and are distinct from the existing flash-backed commit and run calls. Pico rejects either RAM operation while a campaign is active, even after a fresh safe status read. Board A reports three trailing tokens in this order: `storage=ram|flash volatile=1|0 log_volatile=1|0`. RAM commit reports `ram/1/0` and an empty log. RAM run and terminal status report `ram/1/1`; run starts the RAM log with configuration records (`event=6`) beginning at sequence 0, followed by campaign and attempt records. Pico checks that `flash_used` stays equal to its RAM commit value through run, RAM status, and cancel. PLAN changes storage to flash but retains the RAM log and reports `flash/0/1`; Pico continues to allow `a_campaign_log` event 6 at any returned sequence while `log_volatile=1`, requiring attempt 0. CLEAR erases the RAM log and reports `flash/0/0`. The RAM log is lost on Board A reset. Board B read-only status remains available while A runs; source changes still use the existing A/B guard. STOP, USB disconnect, and malformed A replies invalidate Pico's RAM campaign state.

For negative signed SENSE-delta bounds, send nonnegative `lower` and `upper` magnitudes **and both** `lower_direction` and `upper_direction` as `up` or `down`. Pico forwards signed values to Board A and verifies signed readback. Response rules use one-millisecond post-output SENSE observations with a first-sample latency limit of 5 ms. The response window begins at Board A's recorded output-off tick. The baseline is captured before output enable, so a long configured delay can make it older than the programmed glitch. Every attempt result packs baseline SENSE mV in bits 0–12, final SENSE mV in bits 13–25, and the rule-match bit in bit 26; other bits are zero. See [Board A response rules](../../board-a/firmware/fault/RESPONSE_RULES.md) for node semantics, journal flags, and physical response qualification.

`clone_follow_unwired` copies PWM-IN rising and falling edges onto LINE through the HRTIM event path. `clone_follow_extend_unwired` copies each rising edge and delays each falling edge by the requested positive HRTIM count, extending every admitted high interval. Both admit a bounded 1–3 ms preflight capture of PWM-IN and passive LINE; each must have at least eight and at most 4,096 complete periods, period spread at most four TIM2 ticks, high and period extrema inside the requested envelope, and no capture loss. Pico requires `configured=1`, exact mode and `extend_counts` readback (`0` for identity), measured period means inside their extrema and within four ticks of each other, and corresponding high-time extrema within 16 ticks. The reported `timeout_per` is `32 × (period_max_ticks + high_max_ticks − high_min_ticks + 4)` HRTIM counts; it bounds a missing falling edge and is unchanged by the extension. A finite Board A output lease and source-edge watchdog stop the mode. Board B `v2_delay` can measure either GPU-to-LINE rising or falling edges while the finite source lease and follower are active. The reply does not contain a per-cycle trace or prove all later input cycles obeyed the preflight envelope. Neither follower appends flash journal records.

The development `a_diag_*` operations transport Board A's read-only SENSE capture. Pico admits no output operation during an active capture, while `a_diag_status`, `a_diag_cancel`, and `stop` remain available. Board B read-only status queries remain available. A terminal capture contains at most 32 raw 12-bit ADC codes with millisecond ticks. Pico requires sequential pages, verifies each page's ID/count/CRC and sample syntax, checks consecutive ticks against the configured interval within 1 ms, then computes the canonical CRC32 over `FAD1`, seven little-endian 32-bit fields (`id`, `interval_ms`, `expected`, `low_code`, `high_code`, `count`, numeric state), and each sample as little-endian 16-bit index, 16-bit code, 32-bit tick. It also recomputes below/above threshold counts when status supplied them. State values are empty 0, ready 1, running 2, complete 3, cancelled 4, stale 5, unavailable 6. A zero-sample terminal capture has no pages and its status CRC is checked immediately. Malformed or mismatched readback invalidates the A session and sends STOP. The recorder writes no flash records; threshold interpretation and regression reports are produced by host software.

### Optional connected dual-mode Board B and Pico operations

Only `pico_v61_connected_dual` accepts these additional operations. B still supports the ACQ requests above with the same R/E CRC records. Legacy GPU/DAC source changes require a previously confirmed, unexpired `source_lease` on the same B session. DAC S program RUN atomically installs its own finite source lease. Lease expiry is enforced in B firmware and turns GPU and both DACs off; Pico does not auto-renew it. B acquisition and source commands are mutually exclusive. `source_lease` and source commands are refused during active ACQ or while B measurement packets remain queued. `gpu_gap` additionally requires at least its duration plus 100 ms remaining on the source lease; `gpu_blip` requires 250 ms; finite modulation must fit within the remaining lease with 100 ms margin.

Before B lease-on, active source changes, or DAC S program RUN, A must have an opened, verified session and a disarmed, fault-free `ST?` readback no older than 500 ms, with no pending A request. A abort invalidates that readback until a new verified A status arrives. B source-off cleanup remains available without this condition.

The dual profile also exposes bounded V2 Board B diagnostics. The ordinary finite operations are refused while B ACQ or DAC S playlist is active, while an A managed output is active, or while B measurement packets remain queued. The development `WATCH LINE` path below may run while B sources PWM-IN and DAC S; its finish and stop remain available during an A campaign. A valid B `ERR` reply remains a raw response with `ok:false`; malformed successful replies invalidate the B session. Finite `MET`, `CAP` and `DLY` requests have a UART deadline of the requested duration plus 2 seconds. They do not prove a physical measurement was correct.

| JSON operation | B UART line and bounds |
|---|---|
| `v2_adc` with `channel`, `samples`, optional `sample_time` | `ADC channel samples [sample_time]`; channel `LINE`, `OUT`, `DUMMY`, `CTRL`, `V18`, `DACG`, `DACS`, `VREF`; samples 1–20000, sample time 0–7 |
| `v2_scope` with the same channel and optional sample time | `SCOPE channel samples [sample_time]`; samples 1–8192 |
| `v2_scope_dump` with `offset`, `count` | `SDUMP offset count`; count 1–32 within the last confirmed scope capture in this B session |
| `v2_meter` with `source`, `selector`, `duration_ms` | `MET source selector duration_ms`; source `LINE` or `OUT` |
| `v2_capture` with `source`, `selector`, `duration_ms` | `CAP source selector duration_ms`; source `GPU`, `LINE`, or `OUT` |
| `v2_delay` with `reference`, `signal`, `edge`, `selector`, `duration_ms` | `DLY reference signal edge selector duration_ms`; reference `GPU`, `LINE`, or `OUT`; signal `LINE` or `OUT`, distinct from reference; edge `R` or `F` |
| `v2_capture_dump` with `offset`, `count` | `DUMP offset count`; count 1–16 within the last confirmed capture in this B session |
| `v2_watch_line_start` with `selector`, `trigger_ns`, `timeout_ms` | `WATCH LINE selector trigger_ns`; development profile only; trigger 0–100000 ns, timeout 100–5000 ms |
| `v2_watch_line_finish` | `WATCH?`; development profile only; ends capture and returns statistics plus `tpos` and `snap` |
| `v2_watch_line_stop` | `WATCH STOP`; development profile only; ends capture and discards its snapshot |
| `v2_info`, `v2_crc`, `v2_temp`, `v2_counters`, `v2_selftest` | `INFO?`, `CRC?`, `TEMP?`, `CNT?`, `SELFTEST` |
| `v2_events` with optional `first` and `count` together | `EVT? [first count]`; first 0–2147483647, count 1–8 |

`selector` is 0–3 or 100–3200, and finite measurement duration is 1–5000 ms. `WATCH LINE` start requires either a fresh, safe A `ST?` or a verified RAM campaign `state=2` from `a_campaign_status` read within 500 ms. It also requires a B `ST?` no older than 500 ms showing GPU PWM source on, an active B source lease covering the requested timeout plus 100 ms, and no active target simulator. Board B may also source DAC S. A host that needs to capture a delayed action can start WATCH after A reaches `state=2`, avoiding the earlier baseline transition. During WATCH, Pico rejects other B operations except status/identity queries, finish, stop, close, and keepalive. WATCH finish validates at least eight periods, 1–2048 snapshot pairs, consistent period/high/low extrema, `tpos=-1` or an index within `snap`, and zero `miss`, `extra`, `ovf`, and `gaps`; a valid finish enables `v2_capture_dump`. `tpos=-1` means that no trigger was observed and must be treated as an unmet trigger by the host. A malformed or lossy finish invalidates B and stops any active A campaign. Pico sends `WATCH STOP` on explicit stop, USB disconnect, session/source lease expiry, UART failure, and its own WATCH deadline, while UART remains available. Board B firmware has no independent WATCH expiry, so Pico power loss can leave its capture running until B is reset or receives `WATCH STOP`. Other Board B V2 `WATCH` sources and `GL`, `LAT`, `SWEEP`, register writes, reset and boot commands remain outside the typed allowlist. Connected Board A retains V2 diagnostic commands in its firmware, but the dual Pico bridge does not expose them; the V2 ASCII host suite therefore does not run unchanged through this profile.

| JSON payload | B UART line |
|---|---|
| `{"op":"source_lease","lease_ms":1000}` or `0` | `SOURCE_LEASE 1000` or `SOURCE_LEASE 0` |
| `{"op":"gpu_out","mode":"z"|"low"|"on"}` | `GPU OUT Z|0|1` |
| `{"op":"gpu_period","period_counts":8059}` | `GPU PER 8059` |
| `{"op":"gpu_duty","compare_counts":4030}` | `GPU DUTY 4030` |
| `{"op":"gpu_level","mode":"low"|"high"|"pwm"}` | `GPU LEVEL 0|1|P` |
| `{"op":"gpu_mod","shape":"off"}` or finite shape with `low_counts`, `high_counts`, `period_ms`, `cycles` | `GPU MOD OFF` or `GPU MOD STEP|TRI|SINE|SAW|RSAW|SQR|TRAP|DC ...` |
| `{"op":"gpu_mod","shape":"ramp","low_counts":100,"high_counts":200,"period_ms":100}` | `GPU MOD RAMP 100 200 100` |
| `{"op":"gpu_gap","duration_us":50000,"level":0}` | `GPU GAP 50000 0` |
| `{"op":"gpu_blip","mode":"low"|"high","periods":10}` or `mode:"compare"` with `compare_counts` | `GPU BLIP L|H|cmp 10` |
| `{"op":"dac_s","mode":"off"}` or `{"op":"dac_s","millivolts":1200}` | `DAC S OFF` or `DAC S 1200` |
| `{"op":"dac_g","mode":"off"}` or `{"op":"dac_g","millivolts":1200}` | `DAC G OFF` or `DAC G 1200` |
| `{"op":"dac_s_mod","shape":"off"}` or finite shape with `low_mv`, `high_mv`, `period_ms`, `cycles` | `DAC S MOD OFF` or `DAC S MOD <shape> ...` |

`source_lease` accepts 0 or 100–30000 ms and requires exact B readback `source_lease_ms` and `source_lease_active`. Every source operation returns the ordinary raw UART response wrapper. The host should query B `status` and check `out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0` after a source run. On B close, session expiry, or USB disconnect Pico sends `SOURCE_LEASE 0` while the UART remains available. This cannot prove physical wire isolation or protect against an earlier B firmware without the dual-mode lease marker.

The dual profile also exposes V6.1 table/program playback on **Board B's existing PA4 DAC SENSE wire**. These commands do not produce an analog DAC voltage on Board A PA4 or a continuously variable LINE voltage. Pico validates table completeness and CRC32, segment bounds, total duration, firmware commit/status readback, and a fresh B `ST?` source-off/passive report within 500 ms before RUN. ACQ and all other B source modes must be inactive. Table CRC is little-endian uint32 length followed by little-endian uint16 values; program CRC is little-endian uint32 segment count followed by each segment's eight little-endian uint32 fields and referenced table CRC.

| JSON payload | B UART line |
|---|---|
| `{"op":"dac_s_table_begin","bank":0,"length":2}` | `DAC_S_WAVE_TABLE_BEGIN 0 2` |
| `{"op":"dac_s_table_set","bank":0,"index":0,"value":2048}` | `DAC_S_WAVE_TABLE_SET 0 0 2048` |
| `{"op":"dac_s_table_commit","bank":0,"crc":714041679}` | `DAC_S_WAVE_TABLE_COMMIT 0 714041679` |
| `{"op":"dac_s_program_begin","segments":1}` | `DAC_S_PROGRAM_BEGIN 1` |
| `{"op":"dac_s_program_segment","index":0,"bank":0,"period_ms":200,"low_code":128,"high_code":3967,"phase":0,"interpolation":1,"repetitions":2,"duration_ms":400}` | `DAC_S_PROGRAM_SEG 0 0 200 128 3967 0 1 2 400` |
| `{"op":"dac_s_program_commit"}` | `DAC_S_PROGRAM_COMMIT` |
| `{"op":"dac_s_program_status"}` | `DAC_S_PROGRAM?` |
| `{"op":"dac_s_run_program","lease_ms":1000,"program_crc":4209850272}` | `DAC_S_RUN_PROGRAM 1000` |
| `{"op":"dac_s_stop"}` | `DAC_S_STOP` |

Banks are 0–3 with 2–64 points each and values 0–4095. Programs have 1–8 segments, 20–10000 ms period, 128–3967 low/high code, phase 0–65535, interpolation 0–2, repetitions 1–1500, and a total duration at most 30000 ms. RUN lease is 100–30000 ms and must cover program duration. A RUN reply is accepted only when the matching CRC/duration/segment count reports either active `running=1 out=1 source_lease_active=1 source_lease_ms=<lease>` or safe early completion `running=0 complete=1 cancelled=0 out=0 source_lease_active=0`. On disconnect or timeout Pico sends `DAC_S_STOP` when a program may be active; an abort during a pending untagged UART transaction is reported as unconfirmed.

Control session 0 adds typed local Pico reads in the dual profile: `{"op":"pico_gpio"}` returns PA9 level/falling-edge count, PB15 heartbeat edges/first-edge time, LINE rising-edge count, and SDA/SCL input levels; `{"op":"pico_adc","channel":"dummy"|"line"|"ctrl","samples":8..256}` returns voltage statistics using an assumed 3300 mV reference. `{"op":"pico_pwm","mode":"off"}` explicitly leaves GP2 high impedance. Every `pico_pwm` source-on request (`low`, `high`, or `pwm`) is rejected. GP2 is wired to PWM IN in documented rig W and must remain non-driving; Board B is the sole source. These ADC/GPIO readings remain unqualified physical diagnostics.

## Responses, measurement packets, and errors

A UART-backed response is:

```json
{"ok":true,"device":"B","pico_us":12345,"uart_len":27,"uart_hex":"4f4b...0a","queue_dropped":0,"uart_crc_valid":null}
```

The raw UART bytes include their line ending; `uart_len` must equal the decoded length. Response type 2 echoes the request sequence. A Board B `ERR` response has `ok:false`. Direct responses to keepalive/close carry `lease_ms:5000` or `closed:true`.

B `R ...` observations and `E ...` terminal events use type 3, independently incrementing sequence from 0. They retain the same raw wrapper, with `uart_crc_valid:true` only after checking the B line CRC. Invalid CRCs are retained with `ok:false` and `uart_crc_valid:false`; their presence invalidates capture integrity. `pico_us` describes software processing after the interrupt-fed UART byte buffer. Electrical sampling time is carried in B's native `tick_us` field and its acquisition aperture metadata.

Errors use type 4:

```json
{"ok":false,"error":"uart_timeout","boot_id":"0123456789abcdef"}
```

Error codes include invalid_json, missing_op, sequence, unsupported_control, invalid_open, device_busy, session_reused, session_budget, unknown_session, request_budget, transaction_busy, unverified_device, unsupported_or_invalid_operation, firmware_identity_mismatch, firmware_identity_changed, uart_timeout, session_lease_expired, uart_overrun_or_framing, unexpected_uart_line, and crc. A timeout/error never causes a retry or automatic resume.

The hello response includes `firmware:pico_v61`, version 61, protocol 1, boot identifier, two expected device roles, fixed baud rates, lease, payload and queue sizes, and the timestamp semantic label. For connected profiles it also includes `a_profile`, `a_version`, and the A role or full expected identity tokens. The connected V6.1 image explicitly advertises `a_profile:"connected_v43_v61"`, `a_control:true`, and `measurement_only:false`; the other profiles retain `measurement_only:true`. Diagnostics returns global elapsed time, USB RX/TX bytes, UART bytes, CRC/framing/queue/UART errors and disconnect count. Throughput is derived from counter differences and elapsed time, not called a physical performance benchmark.

## Cancellation, loss, and completeness

An explicit B stop waits for its ordinary OK reply while async buffered R records remain allowed. The B terminal E summary arrives after its record queue drains; keep reading until that event or a bounded host timeout. Close/USB disconnect/lease expiry invalidate the transport session and may not deliver a terminal E packet. Such a dataset is incomplete.

Queue overflow never silently reuses a sequence number. When all 32 output slots are full, Pico drops a new USB request before dispatch: it neither consumes that request's sequence nor issues a UART command, and it increments the dropped count. The response cannot be delivered in that state, so the host must treat the exchange as failed and terminate the capture. Data sequence gaps and the dropped count expose measurement loss. The raw Board B attempt/drop/missed-frame counts and final E summary are separately verified by the host. A clean USB CRC alone proves neither complete acquisition nor correct calibration. USB, Pico, MCU and instrument clocks remain separate timebases.
