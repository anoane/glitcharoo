# Board A PMBus timing: clock, wire and rail

**Current state:** the installed Board A image links the GA100-reference
microsecond planner, 170 MHz tick clock, guarded port, and I²C1 source. Its
`FI_PMBUS_DRYRUN` executes a synthetic plan while the bus stays closed;
`FI_PMBUS_RUN` refuses because no target is wired or qualified. The older
generic LINEAR16 adapter remains source-only:

| Source path | Time unit | Execution state |
| --- | --- | --- |
| `fi_pmbus_runtime` | 1–50 ms foreground poll gap and millisecond point holds | Older generic LINEAR16 adapter; unlinked |
| `fi_pmbus_us` | Integer microsecond command-start schedule and callback timestamps | Linked MP2888B GA100-reference core; current command path runs only a synthetic preview |
| `fi_pmbus_tick_runtime` | One common picosecond-valued phase rounded **later** to a 170 MHz tick; widths and gaps stay in whole µs | Linked with the Board A clock and guarded I²C1 port, but no physical target RUN or on-wire timing evidence |

The older runtime's millisecond poll gap is **not** a PMBus hardware limit and
does not constrain the newer core. The microsecond core itself cannot express
a fractional-microsecond command-start offset; the separate
[tick-phase wrapper](../board-a/firmware/fault/PMBUS_TICK_PORT.md) can shift
its whole schedule on the configured 170 MHz grid. Its callback-enter
timestamp is not a measured I²C START edge.

## Three separate timing limits

| Layer | Finest nominal increment or known bound | What it controls |
| --- | --- | --- |
| Board A 170 MHz CPU/timer clock | 1 tick = 5.882... ns | The linked DWT clock can place a callback on this grid. Software/interrupt jitter and the actual bus START edge still need measurement. |
| Board A HRTIM | 1 high-resolution count ≈184 ps | Placement of a **PWM** compare edge. It does not clock the I²C peripheral, cause a 184 ps PMBus transaction or establish target rail timing. |
| Board A I²C1 | Fast-mode Plus up to **1 Mbit/s**, if the target and wiring also support it | Clock bits on the PMBus/I²C wires. A slower regulator or bus requires a slower rate. |
| Regulator and target rail | **Unknown on this bench** | Command acceptance, voltage update, loaded rail slew, recovery and target response. A setpoint code or register readback is not a rail measurement. |

The [STM32G474xE datasheet](https://www.st.com/resource/en/datasheet/stm32g474ce.pdf#page=2)
specifies the I²C Fast-mode Plus maximum and HRTIM high-resolution timing.
The [STM32G4 reference manual](https://www.st.com/resource/en/reference_manual/rm0440-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)
describes the I²C peripheral and HRTIM separately. The 170 MHz clock is the
configured Board A application clock, not a measured on-wire event rate.

## Theoretical minimum for one VOUT_COMMAND write

A seven-bit-address write of command `0x21` and its two data bytes takes four
groups of eight data/address bits plus an acknowledge bit: **36 SCL bits**.
Packet error checking (PEC) adds one byte and acknowledge: **45 SCL bits**.

| SCL clock | Without PEC: 36 bits | With PEC: 45 bits |
| ---: | ---: | ---: |
| 100 kbit/s | 360 µs | 450 µs |
| 400 kbit/s | 90 µs | 112.5 µs |
| 1 Mbit/s | 36 µs | 45 µs |

These are optimistic wire-clock floors. START/STOP conditions, rise/fall
times, clock stretching, peripheral setup, software overhead and the
regulator's command-to-rail delay add time. A command readback is another
transaction. The target's supported bus rate is not established by the MCU's
1 Mbit/s maximum. Picosecond or nanosecond PMBus **transactions** are therefore
not possible on this interface. A future sub-microsecond *scheduled start*
could only refine when Board A asks I²C1 to begin a transfer; it cannot make
the transfer or rail response equally short.

## What must be measured for a physical timing claim

The linked executor accepts target-measured worst-case write/read,
trigger and rail-lag budgets. A physical Board A integration still needs
target wiring, a qualified bus profile and exclusive ownership. A
logic analyzer must capture the trigger and actual SCL/SDA START/STOP edges
across repeated attempts; an independent probe must capture the loaded rail.
Only those observations can establish start latency, jitter, pulse width at
the rail and recovery. No such target PMBus or rail capture exists in this
repository.
