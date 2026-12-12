# TIM3 first-interrupt fault during targetless development shot

12 December 2026. This record concerns the optional Board A TIM3 development
image, with no target MCU or target regulator rail attached.

The first corrected Pico-host attempt reached Board A's
`FI_US_RUN_UNWIRED` command after the Board B WATCH was armed. Board A
accepted the command, but its immediate `FI_US?` response reported
`terminal=4` (`FI_STM32_US_TIMER_FAULT`) and `applied=0`. Board A had admitted
its baseline PWM before starting TIM3, so a brief baseline handoff may have
occurred. No scheduled perturbation was applied. The runner stopped and its
cleanup found Board A `armed=0,out=0,unwired=0` and Board B passive. The
journal remained at 2,028 used and 20 free records.

The preserved [raw attempt](physical-us-three-pulse-up-reprobe.json) does not
include the TIM3 status register or counter at the fault, so it cannot prove
which first-interrupt branch failed. The start guard did not fail because the
command returned `OK`; a first interrupt with an update flag, no compare-1
flag, or an unexpected schedule step can produce this terminal state.

The source wrote `TIM3->EGR=UG` with `TIM3->CR1.URS=0`, immediately cleared
`TIM3->SR`, then enabled the update interrupt. STM32G4
[RM0440, TIM2/TIM3/TIM4/TIM5](https://www.st.com/resource/en/reference_manual/rm0440-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf#page=1300)
states that setting `URS` lets `UG` load the prescaler without setting `UIF`
or requesting an interrupt. ST's
[timer flag discussion](https://community.st.com/stm32-mcus-products-25/tim-delay-needed-between-setting-event-through-egr-and-clearing-sr-69296)
documents a delayed `UIF` after `UG` that can survive an immediate clear.
That mechanism fits the observation, but it remains a hypothesis until the
faulting register values are captured or a corrected physical run passes.

The [full 512 KiB readback](board-a-after-us-dev-timer-fault-validation.json)
after the attempt matched the installed 77,080-byte application and preserved
all 2,028 CRC-valid journal records byte for byte against the prior readback.
The pending code change will set and retain `TIM3_CR1.URS` before `UG`, add
diagnostic capture of a future timer fault, and undergo native and ARM C89
checks plus independent review before another physical attempt.
