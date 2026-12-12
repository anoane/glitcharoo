# WeAct STM32G474CEU6 · Board A internal sensor trial

12 December 2026 · HRTIM PWM-VID V4.3 · P1 passive diagnostic

**Board A recovered in this trial.** The [corrected 1,000-byte image](evidence/internal-temperature.bin)
was installed and read back during this December 12 run. A later
[development run](../qualification/development-20261212/) replaced the active
Board A application with `weact_stm32g474ceu6_fi_dev`; this page records the
earlier passive trial. The ST-LINK reconnected after a software restart. Two successive
boots produced 32 valid raw readings from the MCU's internal temperature
sensor. No programming session remains active.

| Boot | Recording | Raw ADC range | Observations | SRAM check |
| --- | --- | ---: | ---: | --- |
| 1 · after installation | [before.pad](evidence/board-a-20261212/before.pad) | 926–929 | 16 | Two identical reads |
| 2 · after software reset | [after.pad](evidence/board-a-20261212/after.pad) | 928–930 | 16 | Two identical reads |

Each record has a valid CRC, an unsaturated 12-bit code at every index
and nominal ticks from 0 to 150 ms in 10 ms increments. The recording ID
advanced from 1 to 2 with RAM retained. The [four raw SRAM snapshots](evidence/board-a-20261212/)
preserve the publication length, boot counter, inverse counter and payload.
The [readback checker](review_readback.py) confirmed both pairs, the
cleared padding and the ID transition. The Python 3.9 and 3.15 readers
produced identical reports from both physical recordings.

## Installation and verification

1. The original 52,872 application bytes matched the archived Board A
   image. The [first diagnostic](evidence/program.log) passed verification
   during programming. After restart the debugger lost contact. The reset
   lead was disconnected. The first image used a sleep instruction.
2. On recovery the ST-LINK V2 (V2J37S7) reported serial
   `000000000000000000000001` at the previous USB location. The earlier
   serial was `000000000001`. Before writing, OpenOCD confirmed the
   STM32 device code `0x469` and matched all 1,000 bytes of the installed
   diagnostic to the saved trial image. The change in serial representation
   remains unexplained. The [recovery log](evidence/board-a-20261212/recovery.log)
   records both image checks and the first-page erase.
3. The revised firmware uses an [awake idle loop](board-a/idle.S).
   OpenOCD verified the new image. A separate ST-LINK read verified it again
   [after installation](evidence/board-a-20261212/post-install.json) and
   [after restart](evidence/board-a-20261212/post-restart.json).
   Bytes 1,000–2,047 of the first page were erased as expected. Bytes
   2,048–52,871 matched the prior application. The 64 KiB journal digest
   matched the original at both checks.
4. The [restart log](evidence/board-a-20261212/restart.log) records the
   software reset. The [bench manifest](evidence/bench.json) retains the
   earlier failure, recovery evidence and digests. The [verification suite](verify.py)
   rechecks the saved reads offline and compares reports on both interpreters.

The Pico remained visible under USB ID `2e8a:000a` with serial
`B182FB16D12053F4`. Board B had no separate USB connection. Neither was
programmed or sent control commands. The unrelated ESP32-S3 was left alone.

## Limits

The data establish internal ADC acquisition and warm restart for this
firmware. Device-specific calibration and reference voltage affect
conversion to degrees. See the [STM32G474 datasheet](https://www.st.com/resource/en/datasheet/stm32g474ce.pdf)
and [ST's ADC device definitions](https://github.com/STMicroelectronics/stm32g4xx-hal-driver/blob/master/Inc/stm32g4xx_ll_adc.h).
No independent measurement establishes temperature accuracy, physical
timebase accuracy, switch isolation or behavior across loss of power.
The [STM32G4 reference manual](https://www.st.com/resource/en/reference_manual/rm0440-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)
describes the debug clock requirements during sleep. The earlier symptom
is consistent with sleep, though its cause has not been independently proven.
