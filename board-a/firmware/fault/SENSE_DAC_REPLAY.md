# Board A bounded SENSE-to-DAC replay core

`fi_sense_dac_replay.[ch]` is a **source-only** C89 module. It captures 2–32
fresh PB13 SENSE ADC codes at a fixed sample period, converts them with the
existing `fi_analog` profile, adds one signed millivolt shape value per sample,
and schedules a finite replay on the Board A PA4 DAC. The module does not
configure peripherals or write PA4. It has not been linked into the installed
Board A image or measured on a target. PA4 has no target wire on the current
bench.

The source and output units are deliberately distinct. Capture stores raw
12-bit ADC codes. The profile converts each code to an **estimated external
SENSE millivolt** value using the declared VDDA and divider ratio. It applies
Q16 gain and the signed profile `offset_mv`, then adds the signed
`shape_delta_mv[i]` for that sample, checks both millivolt and DAC-code
limits, and converts to a PA4 DAC code. A gain of `65536` in Q16 with zero
offset and zero shape table represents a nominal 1:1 *external millivolt*
mapping, **not** raw ADC-code reproduction. With V4.3's 2:1 SENSE divider,
copying ADC code directly to DAC would halve the nominal external voltage.
SENSE can represent roughly twice Board A's VDDA; PA4 cannot reproduce an
input above its own VDDA. Such a sample faults rather than clipping or
silently changing the requested 1:1 mapping. The existing
`fi_analog_profile` uses one declared VDDA for the ADC and DAC on Board A;
integration must verify this common-supply assumption and loaded PA4 output
with independent equipment. The caller must provide a nonzero calibration ID,
verified VDDA/divider values, an output window and target-specific DAC-code
limits. The ID is only a traceability label; it does not prove calibration,
loaded PA4 voltage or target rail behavior.

## Finite program

`fi_sdr_prepare` validates the complete profile/program while output is off.
It rejects reconfiguration during capture or replay. `fi_sdr_begin` starts
capture; the first sample is due one sample period later. `fi_sdr_feed`
requires each sample at its scheduled time with at most `max_late_us` delay.
Any missing, early, backward-time, invalid ADC or out-of-range value latches
FAULT. No DAC output is authorized until all samples pass their source and
output bounds. A rejected new configuration clears READY, so an earlier plan
cannot run by accident. An invalid reconfiguration during an active run leaves
the active state intact; the caller must cancel and switch PA4 off first.

After the final sample, replay starts at `delay_us + timing_offset_us`; the
effective delay must be nonnegative. `fi_sdr_poll` returns one APPLY event per
captured sample, then RESTORE to the declared baseline **between** repeats. At
the final restore deadline it returns COMPLETE without an event; the caller
must disable PA4 immediately, leaving no indefinite baseline drive. A
separate `interval_us` sets the idle time after each intermediate restore. The signed
`shape_delta_mv[i]` table modifies each sample independently; a host can
represent rectangular, ramp, triangle, or piecewise sample-grid shapes.
There is **no interpolation** between samples and no claim about analog slew
or settled voltage. `fi_analog_profile.offset_mv` is the output voltage
shift; `timing_offset_us` shifts replay start. The profile's optional sample
delay and slew fields must be zero because this engine owns timing.

Bounds are 1–100 ms per sample, 2–32 samples, 1–16 repeats, at most 5 s
effective delay, at most 5 s between repeats, and a 100 ms–30 s lease. The
entire capture, maximum allowed capture lateness, delay, every replay sample,
every baseline restore, and all repeat intervals must fit in the lease.
The caller supplies `max_late_us` below the sample period; a late poll faults
instead of silently skipping a DAC event. A 64-bit monotonic microsecond
clock is required. There is no allocation or blocking wait, so the caller
can service its watchdog between feeds and polls. Lease expiry also latches
FAULT; cancellation latches CANCELLED. In both cases the caller must disable
PA4 immediately, since the portable state machine cannot switch hardware off.
The latched `fault_detail` distinguishes invalid configuration, clock or
sample timing, bad ADC/source/output code, late DAC event, and lease expiry;
the Board A integration should include it in each attempt record.

## Required Board A integration

1. Admit only an independently qualified target profile and a disarmed,
   output-off state. Confirm a fresh external calibration record and a PA4
   cable to the intended analog control input. The output window must reflect
   that input's electrical absolute limits and loading.
2. Sample PB13 SENSE with a bounded ADC path and call `fi_sdr_feed` only with
   fresh, timed codes. Preserve the SENSE source identity and sample times in
   the attempt log. A source ADC code of zero is a value, not proof of an
   attached wire.
3. Call `fi_sdr_poll` often enough to meet the declared lateness. On APPLY or
   RESTORE, verify hardware interlocks and write only the returned DAC code.
   On FAULT, CANCELLED, or COMPLETE, disable PA4 and place it in
   analog Hi-Z. `fi_sdr_cancel` changes only the portable state; the caller
   must switch the physical DAC off.
4. Bind the DAC action to a finite trigger, external response condition,
   attempt log and lease. Capture and replay are mutually exclusive with
   other PA4 users. An independent probe must verify PA4 timing, voltage and
   loaded response before target-connected use.

Native C89 ASan/UBSan tests cover 1:1 conversion, signed shape offsets,
separate timing offset, two finite repeats, stale input, late output, invalid
ADC/source/output values, active reconfiguration, cancellation, and terminal
restore. ARM C89 and C11 builds, formatting, Clang Tidy and Cppcheck are
source gates only. No MISRA compliance or physical DAC accuracy is claimed.
