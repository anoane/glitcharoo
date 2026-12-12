# Legacy Board A PMBus runtime adapter · source only

`fi_pmbus_runtime.[ch]` is a strict-C89 foreground adapter around the reviewed
`fi_pmbus_actuator` core. It does not configure I²C pins, identify a regulator,
or provide a UART RUN command. No PMBus regulator is connected to the current
Board A rig, and the regulator part, rail limits, failsafe behavior, pull-up
voltage and independent rail probe are unknown. Connecting an arbitrary
`VOUT_COMMAND` path without those facts would make a setpoint write possible
without a defensible restore or voltage limit. The current installed Board A
image is the optional connected shape-grid build, SHA-256 `3cc327a2...`;
this PMBus runtime remains unlinked. Its millisecond poll gap is specific to
this older adapter; the separate [microsecond PMBus core](PMBUS_US_PORT.md)
does not use it. See the [timing note](../../../docs/PMBUS_TIMING.md) for the
timer, I²C wire and regulator response limits.

## Runtime contract

The caller supplies a fully characterized `fi_pmba_target_profile`, a finite
plan, the existing PEC-capable bus callbacks, a bounded external-response
callback, an independent guard callback and an append-only event callback.
`fi_pmbr_begin` requires all of them. It checks the complete plan and the
guard before a bus transaction, then writes a BEGIN event. A failed BEGIN log
terminates before the first PMBus read or write.

The connected application must call `fi_pmbr_poll` from its foreground loop
at least once per configured 1–50 ms gap, including after cancellation and
every error, until terminal. Polling first checks the independent guard and
the elapsed gap. A guard loss, late poll or log failure requests cancellation;
the actuator then follows its bounded nominal-write and `READ_VOUT` restore
path. Each poll runs at most one PMBus transaction. Phase, attempt, setpoint,
restore and terminal changes are logged with monotonically increasing event
sequence numbers. A failed event append latches `log_failed` and prevents
rearming that runtime object. Sequence exhaustion at `UINT32_MAX` has the
same cancel and restore behavior before the value can wrap. A failed restore
returns `FI_PMBR_RESTORE_UNVERIFIED` and retains `actuator.touched=1`; it must never be
reported as a successful campaign. `FI_PMBR_DONE` and `FI_PMBR_MATCHED` require
verified nominal restore and no guard, poll or logging fault.

Admission also requires the profile lease to cover one maximum poll gap and
the restore deadline to cover `restore_attempts × (settle_ms + 3 ×
maximum_poll_gap_ms)`. This conservative bound includes a nominal write,
settle polling, regulator readback and retry opportunities. An impossible
timing profile is rejected before the first bus transaction or BEGIN log.

The portable source cannot guarantee restoration if the CPU stops polling, the
I²C bus fails, or the regulator ignores the nominal command. It needs a
qualified regulator-side fallback or independent hardware interlock. PMBus
readback is the regulator's own report and is not an independent rail voltage
measurement. The profile and action timing are in **millivolts and
milliseconds**; PMBus is not a microsecond glitch output.

## Connected integration gates

The present Board A SCL/SDA leads are on PB10/PB11, while the I²C1 adapter uses
PA15/PB7. A future target profile must specify the regulator address, LINEAR16
exponent, nominal and allowed range, measured transfer behavior, maximum
step, restore deadline, PEC support, I/O voltage, pull-ups, target current and
independent rail probe. The application must reserve a persistent attempt log
before RUN, poll through restore under its watchdog, prohibit simultaneous
LINE/DAC/campaign outputs, and latch an unverified restore until external
recovery. The ~1.5 KB actuator copy should be placed in CCM RAM so the
existing SRAM stack reserve is not reduced. Only after these items have
specific values can a target-specific Board A image and typed control command
be reviewed and built.

The native fake-regulator tests cover normal exhaustion and match, guard loss,
late polling, event-log failure before and after a setpoint, failed nominal
restore, rearm prevention, and invalid admission without any bus transaction.
An impossible restore deadline is also rejected before the first transaction.
They use ASan/UBSan and an exact PEC emulator. Strict C89/C11 Arm object,
Clang Format, Clang Tidy and Cppcheck checks are part of the fault-module
quality target. These checks do not constitute MISRA certification or physical
PMBus qualification. A targeted Cppcheck MISRA 2012 scan reports advisory Rule
15.5 for multiple function exits; the source keeps those explicit safety exits
for reviewability. A single-translation-unit scan also reports Rules 2.5 and
8.7 for public declarations that are consumed by the fake-regulator test.
