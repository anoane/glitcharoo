# PMBus tick-phase port · source only

`fi_pmbus_tick_plan.[ch]` and `fi_pmbus_tick_runtime.[ch]` add a fine
**command-start phase** to the source-only microsecond PMBus core. They do not
configure an STM32 timer, connect I²C1 to a target, or run in the installed
Board A application. No I²C START edge or target rail transition has been
measured with this code.

## Timing contract

- The caller provides a signed picosecond phase request and a maximum allowed
  quantization error. The planner rounds **toward later time** onto the
  configured 170 MHz timer grid, so an admitted tick coordinate is never
  earlier than requested. A tick is `1 / 170 MHz`, about **5.882 ns**. The
  picosecond input is a way to specify a phase, not picosecond hardware
  resolution. For example, `+351000 ps` becomes `+60 ticks`, about
  `+352941.176 ps`, when its error budget admits that conversion.
- The runtime permits a fine phase strictly within one microsecond. The same
  phase shifts **every** planned VOUT_COMMAND start and a controlled trigger;
  pulse widths, gaps, bursts, rail-lag budgets and restore deadlines remain
  integer microseconds. The separate tick planner can represent a wider
  offset, but that is not an executable runtime setting.
- `fi_pmbus_tick_runtime_start` takes a `fi_pmbus_tick_origin` containing
  `coarse_us` and `ticks` for the **same captured origin**, including for an
  observed trigger. Its tick value must
  come from a monotonic 64-bit 170 MHz count. A raw 32-bit counter wraps after
  about 25.3 seconds, shorter than the maximum 600-second active lease.
- The wrapper gates each normal write and controlled trigger on its tick due
  coordinate and checks their callback entry lateness and duration in ticks.
  It cannot timestamp the peripheral's actual on-wire START. The underlying
  executor still uses microsecond time for preflight, lease and restore
  accounting. Restore deadline decisions can have sub-microsecond rounding,
  and a blocking callback can finish after its deadline; no strict
  tick-resolution restore guarantee is claimed.

If the fine clock moves backward, the wrapper stops normal writes and trigger
release and asks the base executor to attempt nominal-command restoration
using its separate coarse clock. A stalled tick callback that repeatedly
returns the same value cannot be detected from that clock alone. A future
physical binding needs an independent watchdog or clock, finite hardware
I²C timeouts, an independent rail guard and a regulator-side fallback.
Software cannot guarantee restoration if the CPU, bus or regulator fails.

The runtime object embeds a 128-event microsecond plan and a tick timeline.
An ARM Cortex-M4 Clang build reports a **3,936-byte** runtime object. A future
Board A application must allocate it statically, check
CCM/SRAM placement and measure stack headroom. It must not be a local RUN
stack object. Only one owner may mutate or poll it during an attempt.

The native fake-bus tests cover ceiling quantization, a 32-bit boundary
crossing under a 64-bit clock, positive and negative phase, early/late gates,
callback overrun, controlled trigger and best-effort restore after clock
regression. They are source tests. The [hardware timing note](../../../docs/PMBUS_TIMING.md)
separates this scheduling grid from the **36/45 µs minimum I²C wire clocking**
for one VOUT_COMMAND write at the MCU's maximum 1 Mbit/s, and from the unknown
regulator/rail response.
