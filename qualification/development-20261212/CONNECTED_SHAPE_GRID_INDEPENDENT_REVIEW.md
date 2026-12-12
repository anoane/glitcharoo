# Connected shape-grid independent source review

Date: 2026-12-12. Scope: the optional Board A `shape-dev` image, its matching
Pico 2 typed bridge, and the offline host planner and saved-log validator.
This is a source review. I did not edit source, build, flash, open USB, or run
the physical rig.

## Verdict

No unresolved source-level safety or command-contract blocker was found in the
reviewed optional path after the fixes below. This verdict does not qualify
electrical output, trigger latency, a target rail, or the installed images.
The host planner remains source-only and does not issue a connected RUN.

## Resolved findings checked in the final source

| Finding | Resolution reviewed |
| --- | --- |
| A swept `max_lateness_us` was validated per candidate but the executor initially used the base value. | `app/main.c` now primes a candidate before RULE arm, checks its full shape-spec hash and exact plan at action start, and passes the selected candidate's lateness to the TIM3 executor. |
| A previous active-plan cache could be reused during a new provider admission. | Grid preparation clears the active cache before the provider enumerates candidates. Shape edits, clear, and axis changes also invalidate readiness. |
| The grid journal omitted the active attempt watchdog timeout. | Flag `0xfa8a` now stores `fi_camp_options.trigger_timeout_ms`. Exact configuration count is `12 + popcount(anchor_mask) + 2*axes + RULE_records + response_records`; the host's ordered expected rows use the same schema. |
| Pico rejected `anchor_count` increases into staged dormant slots and could retain a compiled cache after a dormant edit. | Pico now uses the contiguous staged-anchor prefix, checks dormant `at_us` against width, and invalidates compiled, axis, RULE, response, and predicate caches on the edit. The host checks all supplied anchor widths. |
| Board A UART timeout left optional Pico shape state cached. | The optional bridge path now invalidates its staged and verified cache on timeout. A bad grid reply also invalidates the device and blocks RUN. |
| The host could reject an admissible grid whose invalid base carrier code was overridden by every selected candidate, or accept an impossible saved log. | For a nonempty grid it compiles the base but checks carrier compares on selected candidates. The log validator now checks config hashes, VDDA range, start/result flags, RESPONSE_RULE kind and packed SENSE fields, match-bit agreement, terminal order and error state. |

## Safety and audit checks

- Grid admission is limited to the opt-in shape image, RAM journal, and
  `FI_CAMP_COMMIT_RAM_UNWIRED 1` / `FI_CAMP_RUN_RAM_UNWIRED 1`. Board A checks
  output-off state, interlock, health, carrier limits, complete RULE and
  externally grounded SENSE response programs, all Cartesian candidates,
  and empty RAM storage. RUN repeats admission. Pico requires exact shape,
  anchor, axis, RULE, response, and grid-summary readbacks before RUN.
- The record-count formula matches the actual eleven grid/base records, one
  TIM3 mode record, explicitly staged anchors, two records per axis, and all
  RULE and response records. Admission reserves one campaign and one terminal
  plus two records per candidate in the 128-slot RAM journal. A partial
  configuration write or failed begin truncates RAM to zero; failed truncate
  leaves the volatile-log latch set and blocks another admission.
- Flag ranges `0xfa80..0xfa8a`, `0xfa90..0xfa97`, and `0xfaa0..0xfaaf` do not
  collide with the older `0xfc`, `0xfd`, `0xfe`, or `0xff` configuration ranges.
  The ordered axis records and axis-zero-fastest rule reconstruct each
  candidate. The selected candidate is cached before RULE arm, so shape
  compilation is absent from the post-match action handoff. Carrier period
  and limits are compared with the admission snapshot again at action start.
- The 50 ms IWDG receives extra refreshes only at finite candidate boundaries
  during output-off grid admission. The provider-admission refresh flag is
  scoped and cleared on return; the active trigger/action path adds no feed.
  A single stalled candidate still reaches the watchdog. Its worst-case time
  has not been measured on the MCU.
- Current Arm GCC stack-usage artifacts show a 3,784-byte visible nested
  foreground admission path. The current C89 map leaves 6,372 bytes between
  `_enoinit` and `_estack`, a 2,588-byte static margin before interrupt frames
  and other unmeasured nesting. The linker enforces at least 6,144 bytes of
  reserve. Physical stack high-water is still unknown.

## Evidence and limits

The Board A agent's [source-only manifest](board-a-connected-shape-grid-source-only-manifest.md)
records forced C89 and C11 links, default and `us-dev` builds, `make check`,
binary hashes, current maps, and current `.su` files. The Pico/host implementing
agent reports that the optional native ASan/UBSan bridge suite passed 54 groups
and 5,000 malformed chunks. The focused host shape suite passed 30 tests on
both Python 3.9 and 3.15; Ruff lint/format, mypy targeting 3.9, Pylint E/F,
and Bandit passed. These tests cover dormant-anchor staging, axis readback,
commit/grid/RUN gates, bad reply and timeout invalidation, and journal
reconstruction. I inspected the tests and their source but did not rerun them;
the root agent owns the final cross-tree gate. Clang Format 23 hung on the
full `test_bridge.c`, including selected ranges, so the new test blocks were
styled manually. This is a formatting evidence gap, not electrical
qualification.

The shape-grid image has not been flashed or physically exercised. TIM3's
1 microsecond event grid is relative to TIM3 start, not an electrical trigger
edge. RULE input is sampled at roughly 1 ms; trigger-to-LINE latency, event
jitter, high-water stack, per-candidate watchdog time, Pico/Board B electrical
readback, and PWM-duty-to-target-voltage behavior remain unmeasured. The
offline [rig simulation](../simulations/README.md) explicitly uses complete
synthetic PWM cycles and does not establish Board A's 1 ms sampled behavior.
No MISRA-C compliance certification is claimed by this review.

## Files inspected

- Board A: `board-a/firmware/app/main.c`, `control/session.c`,
  `fault/fi_shape_sweep.c`, `fault/fi_shape_sweep.h`,
  `fault/fi_shape_compile.c`, `fault/fi_shape_campaign.c`,
  `fault/fi_campaign.c`, `fault/fi_campaign.h`,
  `fault/fi_ram_record_store.c`, `fault/fi_config.c`,
  `fault/fi_plan.h`, `fault/fi_journal.h`,
  `fault/fi_trigger_rules.h`, `fault/fi_response_rules.h`,
  `fault/board_a_fault.ld`, and `fault/CONNECTED_SHAPE_GRID.md`.
- Pico 2: `other-dev-boards/pico2/src/bridge.c`, `src/bridge.h`, and
  `tests/test_bridge.c`.
- Host and simulation: `board_a_host/shape_campaign.py`,
  `board_a_host/us_campaign.py`, `board_a_host/tests/test_shape_campaign.py`,
  `board_a_host/docs/shape_campaign.md`,
  `qualification/simulations/rig.py`, and
  `qualification/simulations/README.md`.
- Build evidence: `qualification/development-20261212/board-a-connected-shape-grid-source-only-manifest.md`,
  its current C89 map, and its archived current main, sweep, compile,
  schedule, and campaign `.su` files.
