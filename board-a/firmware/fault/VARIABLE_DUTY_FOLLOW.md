# PWM-IN to LINE variable-duty follower

The identity mode uses the existing Board A HRTIM event path: each PWM-IN
rising edge sets LINE high and each falling edge resets it low. The added
positive-extension mode instead resets LINE a configured number of HRTIM
counts after each observed falling edge. Both follow changing input high
time without a software decision on every PWM cycle. Neither generates an
arbitrary waveform or controls a target rail voltage. The identity mode was
physically checked on the targetless Board A/Pico 2/Board B fixture below.
The positive-extension mode was physically checked at 400 HRTIM counts on
the same targetless fixture. Other admitted extension values remain unmeasured.

## Commands and admission

`FI_CLONE_FOLLOW_UNWIRED capture_ms period_min_ticks period_max_ticks high_min_ticks high_max_ticks lease_ms 1`
starts the mode with an explicit reduced-protection acknowledgement. The
arguments are decimal integers. `capture_ms` is 1–3 for each of two sequential
preflight captures, `lease_ms` is 100–30000, and timer ticks are TIM2 ticks at
170 MHz. Period minimum is at least 8 ticks, period maximum at most 2046,
high minimum at least 3, and high maximum at most `period_min_ticks - 3`.
The requested envelope also must fit a 16-bit HRTIM fallback period. The last
argument must be the literal `1`.

`FI_CLONE_FOLLOW_EXTEND_UNWIRED capture_ms period_min_ticks period_max_ticks high_min_ticks high_max_ticks extend_counts lease_ms 1`
starts the separate positive-extension mode. `extend_counts` is a strictly
positive HRTIM count, at least 96. The configured minimum low time is
`(period_min_ticks - high_max_ticks) * 32` HRTIM counts; extension plus 96
counts must fit within half that minimum low time. This reserves at least
half the requested low interval plus a 96-count margin. The existing HRTIM
compare limits also apply. With a nominal 170 MHz timer and 32-fold HRTIM
resolution, 400 counts
correspond to about 73.5 ns. This extends each observed high interval by a
fixed time. Whether that changes regulator voltage upward or downward
depends on the regulator's PWM-VID transfer function and has not been
measured here. A negative extension cannot be an exact per-cycle advance on
arbitrarily changing duty: the falling edge that defines the desired early
reset has not occurred yet.

Board A first captures PWM-IN and passive LINE separately. Both must have
8–4096 complete periods, no missing/extra edges or DMA overrun, period spread
at most 4 ticks, period and high extrema inside the envelope, consistent
period/high sums, and at least 3 ticks each of high and low time. Their
rounded mean periods must differ by at most 4 ticks; their high minima and
maxima must each differ by at most 16 ticks. This is only an admission check:
the captures are sequential, and later input cycles are not checked against
the envelope. The 16-tick tolerance allows the measured passive bypass bias
and capture variation; it does not prove that the two signals are identical.

The ordinary unwired guard must also pass: PA10 is high, reduced protection is
explicitly acknowledged, Board A is not armed or fault latched, and the
requested lease fits. A failed admission leaves the previously accepted
follower profile available for readback. A failed output start gates LINE off
and restores the previous HRTIM period and compare, including when ADC health
changes after preflight. The output remains off after reset; the mode does
not auto-resume.

The installed extension image additionally rechecks `prot_state` and the
physical PA10 level at each 1 ms follower tick and disarms when either
changes. This live check has a pure C89 guard test. PA10 has no test lead on
the current fixture, so a live PA10 transition has not been physically tested.

`FI_CLONE_FOLLOW?` reports `mode=pwm_in_variable_duty_identity` with
`extend_counts=0`, or `mode=pwm_in_variable_duty_extend` with the admitted
positive `extend_counts`. It also reports `configured`,
`active`, capture and envelope parameters, each preflight capture's count,
period minimum/maximum/mean and high minimum/maximum, `timeout_per`, total
observed source edges, `loss`, remaining lease, arm/output/unwired flags and
disarm cause. It returns `ERR FI_CLONE_FOLLOW_UNCONFIGURED` before any accepted
start. `STOP` disarms immediately. The follower writes no flash journal
records; its counters and last accepted profile are volatile.

## Runtime bounds

The HRTIM timer is set so a missing falling edge resets LINE at a bounded
period rollover. A separate 1 ms interrupt watches TIM4's 16-bit rising-edge
counter. At the admitted minimum period, fewer than 65,536 edges can arrive
in two milliseconds; a poll gap longer than two milliseconds or no observed
*rising* edge for more than two milliseconds disarms with follower cause. The finite
output lease also disarms the mode. `loss=1` means missing rising edges or a stalled
watch tick, `loss=2` an internal watch fault, and `loss=3` inconsistent output
or interlock state; `loss=0` is normal, including operator STOP or lease expiration. The
`cause` field distinguishes these terminal paths. The edge monitor does not
count falling edges and does not validate each live high time or period.
The finite lease and live interlock check depend on the 1 ms software tick.
The runtime does not start the independent watchdog at boot, so a stalled
tick is not currently proven to turn LINE off at the requested lease time.

The HRTIM period is a last-resort output reset, not enforcement of the high
limit in the admission envelope. For example, the physically checked envelope
of 248–256 period ticks and 50–140 high ticks sets the fallback to 350 TIM2
ticks, about 2.059 us after the preceding falling edge. A single missing next
falling edge can keep LINE high for as much as 242 ticks, about 1.424 us after
the next rising edge, versus the configured 140-tick, about 0.824 us high
maximum. If falling edges continue to be absent while rising edges continue,
the 1 ms TIM4 watch will not detect that condition; the period rollover
bounds an uninterrupted high segment to approximately 2.059 us for this
envelope. The same limit applies to identity and positive-extension modes.

The measured output waveform can differ from PWM-IN due to comparator and
HRTIM propagation and the existing LINE bypass. Board B and Pico 2 measure
the bench waveform, but they are not required for Board A's runtime edge
following or shutdown.

## Connected targetless check

The [successful physical run](../../../qualification/development-20261212/physical-variable-duty-follower-status-fix.json)
used Board B's 1.48 us PWM carrier with two high-time levels and a finite
source lease. Board A admitted 2,026 PWM-IN and 2,029 passive LINE periods
over its sequential preflight windows, with no reported loss. Board B then
captured 101,253 GPU and 101,255 LINE periods in separate 150 ms windows,
with zero missing, extra, overflow or gap counts. Their high-time ranges
were 329–588 ns and 365–641 ns respectively. Paired GPU-to-LINE rising-edge
delays were 64.705–76.470 ns and falling-edge delays 105.882–123.529 ns in
separate 100 ms captures. Board B's TIM2 tick is approximately 5.88 ns;
these figures are measured observations, not a calibrated latency bound.
Board A stopped explicitly, Board B returned passive, and the flash journal
remained at 2,028 valid records. Two halted ST-LINK readbacks agreed and
[validated](../../../qualification/development-20261212/board-a-post-follow-status-fix-validation.json)
the exact installed application and byte-identical journal.

The [first physical attempt](../../../qualification/development-20261212/physical-variable-duty-follower.json)
reported failure. Its test script incorrectly required a fixed period range
for falling-to-falling intervals despite changing duty, and the Pico bridge
prematurely issued STOP during a read-only Board B status query. Its edge
captures then observed the passive bypass, not the active follower. The
original report remains unchanged. The later run used a corrected capture validator
and a Pico bridge regression-tested for both live and lost-source status.

The [positive-extension comparison](../../../qualification/development-20261212/physical-variable-duty-extend-400-refresh.json)
ran identity and 400-count extension modes against the same variable-duty
Board B source. The requested extension was 73.529 ns at the nominal HRTIM
clock. Board B measured a 73.610 ns increase in mean falling-edge delay,
while mean rising-edge delay changed by -0.019 ns. It captured more than
101,000 LINE periods in each mode and about 67,500 paired edges per polarity,
with zero reported missing, extra, overflow or gap counts. Both modes
stopped explicitly; Board A and Board B returned off/passive. Two halted
ST-LINK readbacks agreed and
[validated](../../../qualification/development-20261212/board-a-post-extend-400-validation.json)
the 69,880-byte application and byte-identical 2,028-record journal. The
[first extension attempt](../../../qualification/development-20261212/physical-variable-duty-extend-400.json)
remains as failed evidence: the runner omitted a Board B source-status
refresh during a capture sequence longer than Pico's 500 ms freshness limit,
so Pico stopped Board A before the extension shot. A new session confirmed
both boards safe and the journal unchanged before the corrected run.

A separate [100 ms lease test](../../../qualification/development-20261212/physical-variable-duty-lease-expiry.json)
observed Board A disarmed with cause `C_LEASE` and 66,548 source edges after
a 180 ms host wait. This verifies expiry under normal software progress, not
an independent watchdog or the exact electrical shutdown instant.

The aggregate captures do not establish cycle-by-cycle identity, behavior
after a missing falling edge, or the bounds of every live PWM-IN period and
high time. No target rail, regulator response, external load, or voltage
safety margin was measured.
