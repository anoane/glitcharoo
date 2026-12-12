# Board A TIM3 development path: C89 and safety audit

**Scope:** Read-only review of the 77,060-byte `BOARD_A_FI_US_DEV=1` candidate
(`3928bd9abacf5873beceb712c4fe9713d59e27fe132ecc2ac10dc44368306a2e`),
its portable schedule, and the affected Board A startup/output integration.
The audit did not change firmware source or flash. It supports the existing
independent decision to perform *bounded targetless development-board tests*.
It does not qualify a target rail or establish MISRA C compliance.

## Findings and limits

| Priority | Evidence | Consequence and required work |
| --- | --- | --- |
| High, target-connected blocker | [`fi_stm32_us_executor.c:97`](../../board-a/firmware/fault/fi_stm32_us_executor.c) starts TIM3 with update and compare interrupts; this development shot's scheduled cutoff calls occur in the serviced IRQ at lines 118–143. [`app/main.c:242`](../../board-a/firmware/app/main.c) polls PA10 in SysTick, and the main loop also checks it at line 5643. The IWDG is enabled only by an explicit `WDG` command at `main.c:5479`. HRTIM comparator faults are a separate hardware trip path. | If the core or interrupts stop while output is active without a comparator trip, neither the nominal 60 ms TIM3 update nor the software lease performs the gate operation. A hardware-routed cutoff and an independently armed watchdog need design and physical proof before a target-connected guarantee. |
| High, timing qualification | [`app/main.c:3295`](../../board-a/firmware/app/main.c) writes HRTIM `CMP1xR` from the TIM3 callback. [`platform/hrpwm.c:32`](../../board-a/firmware/platform/hrpwm.c) enables HRTIM preload, so the compare value takes effect at a carrier update. On the final restore event, [`fi_stm32_us_executor.c:141`](../../board-a/firmware/fault/fi_stm32_us_executor.c) immediately calls `safe_off`; [`app/main.c:3304`](../../board-a/firmware/app/main.c) resets PA9 and disables TA1. | The 1 µs TIM3 quantum is a software deadline grid, not a measured LINE edge grid. Actual pulse start/end depend on carrier phase, and the final handoff may switch to passive PWM-IN bypass before the restored compare is emitted. Measure each pulse, period, and PA9 cutoff with Board B before claiming physical width accuracy. The earlier WATCH evidence already retained one anomalous handoff period. |
| Medium, concurrency proof | [`platform/hrpwm.c:3`](../../board-a/firmware/platform/hrpwm.c) defines ordinary, non-`volatile` global `pwm`. The TIM3 ISR writes its `cmp`, `now`, and `out` members at [`app/main.c:3295`](../../board-a/firmware/app/main.c) and line 3307, while SysTick's `hrpwm_tick` reads/writes `cmp` and `now` at `platform/hrpwm.c:76–95`. The active-shot command whitelist is at `app/main.c:5161`; start and cancellation use interrupt masking at lines 3464–3492 and 328–340. | The current control flow prevents ordinary configuration commands during a shot, and TIM3 has higher priority than SysTick. It still needs a documented interrupt-sharing and compiler optimization argument (or a small dedicated volatile/atomic state boundary) for a strict safety or MISRA claim. This review found no observed stale-state failure in the current targetless path. |
| Medium, preexisting UART admission defect | [`platform/uart.c:36`](../../board-a/firmware/platform/uart.c) silently discards bytes after its 127-character line buffer fills, then forwards the retained prefix at newline; its 256-byte RX ring at lines 7–15 has no full-buffer check. | A line with a valid command prefix and excess trailing bytes can execute as the valid prefix instead of being rejected. A saturated RX ring can overwrite unread bytes. The current Pico typed bridge emits fixed short commands, but direct/raw UART deployment needs overflow detection, discard-until-newline, and a regression test before accepting arbitrary host input. |
| Medium, verification gap | [`tests/test_fi_stm32_us_executor.c`](../../board-a/firmware/fault/tests/test_fi_stm32_us_executor.c) models TIM3 registers and covers 99/100 µs admission, deadline miss, UIF fault, failed apply, cancellation, and the three-pulse event order. It does not model HRTIM preload, PA9 electrical behavior, a stalled CPU/IRQ, or Pico UART traffic during a shot. | Retain source tests as arithmetic and register-control evidence. Add independent LINE/PA9 timing captures, abort-path tests, and common timebase measurements before wider use. |
| Compliance scope | [`platform/startup.c:15`](../../board-a/firmware/platform/startup.c) uses GNU attributes and inline assembly; line 55 casts the stack symbol to a function pointer for the vector table. [`app/main.c:138`](../../board-a/firmware/app/main.c) uses a linker-section attribute. The hardware path uses CMSIS direct MMIO and interrupt-shared state. | Strict `-std=c89 -pedantic-errors -Werror` compilation, formatting, Clang Tidy, Cppcheck, and native sanitizer tests are valuable checks but do not constitute a guideline-by-guideline MISRA C assessment. A selected MISRA version, tool configuration, vendor boundary, deviation register, and independent review are still needed. |

## Checked bounded behavior

- The command parser bounds signed values before multiplying microseconds by
  1,000 or milliseconds by 1,000,000 (`app/main.c:3404–3435`). Those bounds
  keep the signed and unsigned products in range. The portable schedule uses
  64-bit intermediates for negative-offset magnitude and cumulative duration
  (`fi_us_schedule.c:31–65`; `fi_plan.c:80–140`).
- The executor admits only `FI_TRIGGER_TIMER`, a first event at or after
  100 µs, at least 20 µs dwell, at most 10 µs serviced lateness, and a final
  restore before 59 ms (`fi_stm32_us_executor.c:49–62` and header constants).
  A late event calls `safe_off` before declaring terminal state.
- During an active shot the parser permits only `FI_US?`, cancel, STOP,
  RESET, and `ARM 0` (`app/main.c:5161–5167`). TIM3 IRQ is priority 0 while
  SysTick and USART3 are priority 1 (`app/main.c:3476–3482`). Cancellation
  masks interrupts and disables/clears TIM3 IRQ before executor cleanup
  (`app/main.c:328–340`). The status snapshot masks interrupts, then unmasks
  before UART transmission (`app/main.c:3341–3366`).
- `make -C board-a/firmware check HOST_CC=clang` passed in the parent session,
  including native ASan/UBSan, ARM C89 compilation, Clang Format, Clang Tidy,
  and Cppcheck. A separate Cppcheck MISRA addon trial on two sources drew in
  CMSIS vendor headers and produced vendor noise plus single-translation-unit
  `8.7` reports for externally used executor functions; it was **not** treated
  as a valid whole-program MISRA pass or fail.

**Audit result:** No additional blocking arithmetic or interrupt-ordering
defect was found for a short, targetless bench shot. Target-connected use and
unattended microsecond sweeps remain unqualified until the high-priority
physical and independent-cutoff items are resolved.
