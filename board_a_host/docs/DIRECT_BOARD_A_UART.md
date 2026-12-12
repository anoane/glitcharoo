# Direct Board A control without Pico 2

This direct UART adapter has host tests through the V7.8 and current
`weact_stm32g474ceu6_fi_dev` identities. No direct adapter run was
electrically qualified. The physically qualified control path uses the Pico 2
development bridge over Board A USART3. The last independently read-back
Board A image was the fault-injection rule/ADC application; a newer image with
offset, extended pattern and response-rule commands is awaiting physical
qualification.

Board A firmware accepts 921600 baud, 8N1 ASCII commands on
USART3. On the V4.3 fixture, PB10 is TX on the SCL probe lead and PB11 is RX
behind RI2 on the SDA probe lead. A PC can use a **3.3 V** USB-to-UART
adapter: adapter RX to Board A TX, adapter TX to Board A RX, and a common
ground. Reroute the Pico's UART jumpers for this mode. Keep the adapter's 5 V
or 3.3 V power output disconnected; Board A retains its existing supply.
These are UART probe leads, not the new PA15/PB7 target PMBus pair.

The direct cable has not yet been connected or electrically qualified. The
WeAct USB-C socket has data pins wired to the MCU, but this firmware has no
USB CDC command transport. A power-only charger cannot carry commands.

From the project root, a command file can contain Board A ASCII commands and
host-only `WAIT_CAMPAIGN <milliseconds>` or `WAIT_CLONE_SWEEP <milliseconds>`
directives. Every campaign or clone-sweep run line must have its matching
later wait directive. For example:

```text
FI_LOG_CLEAR
FI_CAMP_PLAN 1500 300 100 100 100 1 400
FI_CAMP_POINT 50 -100
FI_CAMP_TRIG_SENSE 1900 2100 800
FI_CAMP_PRED 1900 2100 50 100
FI_CAMP_COMMIT
FI_CAMP_RUN_UNWIRED 1
WAIT_CAMPAIGN 5000
FI_FLASH?
```

For a LINE PWM duty campaign, use `FI_CAMP_PWM_PLAN 2000 400 800 900 0 1
2500` and optionally append `FI_CAMP_POINT 300 -200`; baseline and delta
are 12-bit duty codes. `FI_CAMP_AXIS_POINT 1 delta_code -200 -100 2` sweeps
that second point over two attempts; `FI_CAMP_AXIS_POINT 1 at_ms 300 20 2`
sweeps its time. `FI_CAMP_TRIG_PWM_HIGH 140 180 900` gates each attempt on a
PWM-IN high-time crossing, with 170 MHz timer ticks and a 900 ms timeout.
The development source can instead use
`FI_CAMP_TRIG_PWM_PATTERN 3 900` followed by
`FI_CAMP_TRIG_PWM_STEP 0 100 110`,
`FI_CAMP_TRIG_PWM_STEP 1 140 150`, and
`FI_CAMP_TRIG_PWM_STEP 2 100 110`. It requires three consecutive complete
PWM-IN periods in those high-time ranges before the campaign action. The
three-step pattern has connected decision and LINE-capture evidence. The
source now accepts 1–16 consecutive per-cycle high/period steps; the
16-step connected case is pending.

The new source also accepts `FI_CAMP_OFFSET offset_ms` and the `offset_ms`
sweep axis, `FI_CAMP_PRED_MODE mode min_mv max_mv cooldown_ms
trigger_timeout_ms`, and `FI_CAMP_RESPONSE_BEGIN` / `FI_CAMP_RESPONSE_NODE`
for a bounded post-action response expression. `FI_CAMP?`, `FI_CAMP_PRED?`,
`FI_CAMP_RESPONSE?` and indexed `FI_CAMP_RESPONSE_NODE?` provide readback.
These additions are source checked; their physical scripts remain pending.
The example uses supported
command spelling and has not run over a direct
cable. Invoke the tool only with the explicit adapter port:

```sh
python3 -m board_a_host.direct_board_a --port /dev/cu.usbserial-BOARD_A \
  --commands commands.txt --report direct-run.json
```

The tool checks the historical `connected_a_v66` through `connected_a_v78`
identities and the current source identity `weact_stm32g474ceu6_fi_dev`
before any control command. It rejects malformed command text, requires bounded wait directives,
keeps UART replies and events in the JSON record, and requests clone-sweep
cancel, campaign cancel, DAC off and STOP before a final output-state readback.
A failed identity check
sends no control command. The target run itself is decided by Board A's
firmware; the PC is a configuration and log transport.
