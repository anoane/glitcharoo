# TIM3 startup update-event race, targetless development candidate

The first physical three-pulse attempt reached Board A but returned
`terminal=4` (`TIMER_FAULT`), `applied=0`, with Board A disarmed, Board B passive,
and the 2,028-record journal unchanged. The retained report is
`physical-us-three-pulse-up-reprobe.json`. That terminal can arise from a bad
first IRQ flag or unexpected scheduler state. The report did not include the
TIM3 status register, so the exact branch remains unproven.

The installed build configured TIM3 with `CR1=0`, wrote `EGR.UG`, immediately
cleared `SR`, then enabled update and compare interrupts. [ST RM0440](https://www.st.com/resource/en/reference_manual/dm00355726-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf#page=1300)
states that `UG` can set `UIF` when `URS=0`; with `URS=1`, `UG` still performs
the update event but does not set `UIF`. A delayed `UIF` after the immediate
`SR` clear is therefore a plausible cause of the observed first IRQ fault.

`fi_stm32_us_executor_start` now sets `TIM_CR1_URS` *before* writing `EGR.UG`
and keeps it set while the timer runs. Genuine timer overflow still sets
`UIF` and remains a serviced-interrupt cutoff. The executor retains
`fault_reason`, `fault_sr`, and `fault_cnt_us` in RAM on failure for debugger
inspection. The `FI_US?` UART response is byte-for-byte unchanged because the
installed Pico 2 bridge checks it exactly. These fields are not yet exposed
over the bridge.

The C89 native register test models a delayed `UG` update flag and confirms
the first 291 us compare event is admitted with `URS` set. It also checks the
retained flag/counter values for a real `UIF` fault. `make -C board-a/firmware/fault
quality HOST_CC=clang` passed, including ASan/UBSan, clang-format,
clang-tidy, cppcheck, and ARM compile. Forced default and TIM3 development
builds passed with `-std=c89 -pedantic-errors -Wall -Wextra -Werror`.

The combined UART safety, CCM log relocation, and timer fix candidate is
`board-a-tim3-urs-ccm-uart-safe-candidate.bin`, 81,652 bytes, SHA-256
`e220b7866693f410ddd21951734fc764324317017474a63e57f1a425b75ae996`.
It has not been flashed or physically qualified at the time of this note.
