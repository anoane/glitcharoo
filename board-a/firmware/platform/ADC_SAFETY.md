# Board A ADC failure handling

Board A initializes ADC1, ADC2 and ADC3 only after the 170 MHz cycle counter
is enabled. Calibration, ready waits and regulator settling now have both a
cycle limit and a finite polling limit. An individual conversion has a 1 ms
cycle limit and a 100,000-poll fallback. The polling limit makes these paths
terminate even if the cycle counter stops.

A conversion timeout, overrun, invalid code, unexpectedly disabled converter,
or zero VREF sum latches ADC health false until reset. The last VDDA reading
then reports zero. Connected LINE and PA4 starts and the legacy `ARM` command
reject starts while ADC health is false. If ADC health fails during output,
the main loop disarms the output. The active campaign paths already disarm
and record a terminal error on a failed SENSE reading.

Passive `ADC`, `TEMP?` and `SCOPE` commands return an `adc` error instead of
reporting a fabricated measurement when initialization or conversion fails.
`LOG ADC` terminates the recording and exposes `adc_error=1` in `LOG?`.
`SELFTEST` reports failed supply and temperature checks. A reset is required
to retry an ADC hardware failure.

`platform/tests/test_adc_timeout.c` uses a frozen cycle counter and a stalled
conversion to verify that the polling fallback terminates. The strict C89
ARM build checks the same source with the STM32G474 headers. The host mock
does not validate measured accuracy or analog settling; those require a
calibrated physical stimulus. This is a targeted failure-path audit, not a
whole-firmware MISRA certification.
