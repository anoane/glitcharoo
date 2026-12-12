# Finite campaign plan provider

`fi_campaign_init_provider` is an optional C89 source interface for a finite
sequence of complete `fi_plan` candidates. It lets the portable campaign run
plans with different point counts, including those compiled by
`fi_shape_sweep_get`. The existing `fi_campaign_init` fixed-plan API and its
on-device caller retain their behavior.

The provider supplies an immutable source context, a hardware capability, a
finite `total` in `1..500`, a `get(context, index, plan)` callback, and
caller-owned storage for at least `total` 64-bit fingerprints. At the maximum
500 candidates this storage is 4,000 bytes; the legacy campaign's static
object does not grow by that amount. The callback returns exactly `1` for
success. It must be bounded, deterministic, side-effect free, and safe to call
in the foreground control loop. It must never drive output. Before admission,
campaign initialization fetches and
validates every candidate against the capability and requires the same trigger
kind throughout. Admission stores a canonical FNV-1a digest of every plan's
active fields. The selected candidate is fetched, validated, and compared to
its admitted digest before its attempt-start record and output callback. A
callback error, invalid plan, or changed digest sets `FI_CAMPAIGN_BAD_PLAN`,
calls the safe output callback, logs a fault terminal record if the journal
remains healthy, and never starts that candidate. An append or output-off
confirmation failure remains a fault.

The digest is noncryptographic and can theoretically collide; it is a guard
against accidental valid mutations, not a substitute for immutable source
storage. The caller must hold the provider source, capability, and fingerprint
array stable throughout an admitted run. Changing a source requires
cancellation, fresh initialization, and a new log-space admission.
Revalidation checks each selected plan's bounds
and trigger; it cannot prove that a mutated source still matches the originally
admitted grid. The provider does not replace the output backend's interlock,
physical range, compare conversion, deadline, or output-off checks.

Campaign initialization reserves `1 campaign + 2 × total attempts + 1 terminal`
journal slots and guards the 32-bit sequence number. A connected binding must
also count and reserve every configuration record, including each candidate's
shape and the trigger/response programs. `fi_shape_sweep_init` separately
prevalidates its whole grid and its RAM record budget. Its provider callback can
copy `candidate.plan` from `fi_shape_sweep_get`; the host test demonstrates
this with ramp/triangle, width, and pulse-count axes. A valid external response
rule stops the campaign on the first match; otherwise it exhausts the finite
grid. Cancellation safely terminates an active campaign.

Zero-initialize `fi_campaign` storage before its first API call. Both
initialization paths clear an admission marker before validating input and set
it only on success. `begin` and `poll` reject a zero-initialized object or a
failed admission before calling any callback. Reinitialization while WAIT or
ACTIVE returns `FI_CAMPAIGN_UNSAFE` without modifying the running campaign;
the caller can still cancel it safely. Callers must check the initializer's
result.

The optional installed `shape-dev` Board A image binds this provider to typed
UART shape axes, the guarded RAM RUN command, TIM3, and an exact configuration
journal schema described in [CONNECTED_SHAPE_GRID.md](CONNECTED_SHAPE_GRID.md).
It prevalidates every candidate, keeps both plan and shape-spec fingerprints,
and caches the selected candidate before arming the trigger. Six physical
no-output COMMIT cases passed. Targetless trigger-to-LINE verification,
active-RUN stack high-water, and watchdog timing remain required before
qualifying output on the optional image. PWM duty codes are compare
values, not target rail millivolts.

`make quality` compiles this code as strict C89 and C11 Arm objects and runs
Clang Format, Clang Tidy, Cppcheck, and ASan/UBSan tests. These checks do not
establish MISRA-C compliance or qualify physical output timing.
