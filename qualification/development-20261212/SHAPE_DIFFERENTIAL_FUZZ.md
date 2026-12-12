# Board A shape compiler differential check

12 December 2026. This is a **source-only** comparison. It neither opens a
serial port nor measures Board A, Pico 2 W, Board B, LINE or a target rail.

[`test_shape_differential.py`](../../board_a_host/tests/test_shape_differential.py)
builds the actual C89 `fi_shape_compile`, `fi_us_schedule` and `fi_plan`
sources with Clang AddressSanitizer and UndefinedBehaviorSanitizer. Its small
[`shape_schedule_driver.c`](../../board_a_host/tests/shape_schedule_driver.c)
passes each specification to the C compiler and reads events from
`fi_cursor_next`. The Python side calls the separate
[`shape_campaign.compile_candidate`](../../board_a_host/shape_campaign.py)
implementation and compares acceptance, point and event counts, and every
event's microsecond time, duty code and APPLY/RESTORE kind.

The fixed 32-bit generator seed is `1701`. It creates 450 valid varied shapes,
450 deliberately invalid mutations, and 12 boundary cases. Rectangle, ramp,
triangle and piecewise shapes appear. Inputs vary signed duty delta and
offset, step count, anchors, pulse gap, burst interval, count and lateness.
Boundary cases include a first event at 100 µs, a final event at 59,000 µs,
one-unit failures beyond those limits, and low/high valid duty codes. The
driver and Python planner agreed on **912 of 912** cases: 460 accepted and
452 rejected. The full input/event outcome fingerprint is
`4409e65dfa09c2346ca82bddc7832dbd7cb04606a5d39bd4aba0a7979450fe78`.

The [Python 3.9 report](shape-differential-py39.json) and
[Python 3.15 report](shape-differential-py315.json) are byte-identical with
SHA-256 `35dfbb41519e57f6eedc4dbd50bfc5a4c93151c6aee321cd3de178a6e60da44c`.
The C helper compiles with `-std=c89 -pedantic-errors -Wall -Wextra -Werror`
and both sanitizers. Clang Format, Clang Tidy and Cppcheck checks pass for the
helper; Ruff lint/format and mypy targeting Python 3.9 pass for the Python
harness. This is an independent arithmetic and admission
check; it does not validate TIM3 interrupt timing, HRTIM carrier phase,
physical voltage or a target response.

Reproduce from `board-a-fault-injection` with Clang installed:

```text
PYTHONPATH=. python3.9 -B board_a_host/tests/test_shape_differential.py
PYTHONPATH=. python3.15 -B board_a_host/tests/test_shape_differential.py
```
