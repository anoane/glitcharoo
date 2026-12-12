# PMBus timing and MIT licensing addendum

12 December 2026. This records the source-level timing correction and license
work after the earlier software-quality checkpoint. It does not record a new
flash, physical PMBus transaction or target rail measurement.

## Timing result

The installed Board A image has **no PMBus loop or RUN command**. The
1–50 ms foreground poll interval belongs only to an unlinked, older generic
LINEAR16 adapter. The separate MP2888B GA100-reference core plans command
starts in integer microseconds. New source-only C89 tick-plan and tick-runtime
modules accept one signed picosecond-valued **phase**, round it later onto a
170 MHz grid (about 5.882 ns/tick), and gate command and controlled-trigger
callbacks at those tick coordinates. Pulse widths and gaps stay in whole
microseconds. The host Python timeline has no fine-phase field, and no STM32
timer/I²C binding exists for this wrapper.

The [STM32G474 datasheet](https://www.st.com/resource/en/datasheet/stm32g474ce.pdf#page=2)
specifies I²C Fast-mode Plus up to 1 Mbit/s and 184 ps HRTIM resolution.
HRTIM's figure is for PWM edge placement. One VOUT_COMMAND write needs at
least 36 SCL bits without PEC or 45 with PEC, corresponding to 36/45 µs at
an ideal 1 MHz bus before START/STOP overhead, stretching or regulator
response. Target bus support and loaded rail latency remain unmeasured. See
the [timing note](../../docs/PMBUS_TIMING.md) and
[tick-port contract](../../board-a/firmware/fault/PMBUS_TICK_PORT.md).

## Source checks performed

| Check | Result and scope |
| --- | --- |
| `make -C board-a/firmware/fault quality` | Pass: native C89 ASan/UBSan tests, ARM Clang C89/C11 object compilation, Clang Format, Clang Tidy and Cppcheck, including the two new tick modules and their fake-bus tests. |
| `make -C board-a/firmware check` | Pass: platform, fault, control and waveform source checks. It is not a new GCC-linked application image or flash. |
| Root pytest with `PYTHONPATH=passive:.` | Python 3.9: **501 passed**. Python 3.15: **501 passed, 100 subtests passed**. The host-only subset separately passed **314** on each interpreter. |
| Ruff | `ruff check .` pass; `ruff format --check .` pass, **246 files already formatted**. |
| Pylint E/F and Bandit | Pass on the three credited host modules: `pwmvid_sequence.py`, `pmbus_timeline.py` and `attempt_receipts.py`. |
| Mypy | Python 3.9 target, `--check-untyped-defs --ignore-missing-imports --explicit-package-bases`: **42** non-test `board_a_host/*.py` source files pass using mypy 1.18.2. |
| Pico native and release verifier | Pico bridge: **38 scenario groups** and **5,000 malformed chunks** pass. Archived V7.8 release verifier passes. |
| Changed Markdown links | Relative targets resolve in the 14 changed project/firmware/timing/attribution documents checked. |

The Python 3.15 run used an isolated environment with pytest 9.2.0 and
pyserial 3.5. The first bare interpreter run lacked those test dependencies;
the complete rerun passed. A root pytest invocation also required the
project's passive-module path, provided above. These setup corrections did
not change the source.

An independent source review found and prompted corrections to forged
fine-offset admission, observed-trigger timestamp handling, clock-fault
fallback writes and coarse-clock boundary behavior. It recommends retaining
the new modules as **source only** and found no remaining high-severity issue
in the reviewed paths. The review does not qualify a physical binding.

The [root MIT license](../../LICENSE) now covers Glitcharoo's own code.
[Component-specific credits](../../THIRD_PARTY_NOTICES.md) identify the
PWM-VID, PMBus and attempt-ledger files informed by pinned MIT upstream
projects and retain their exact permission notices. The C cores are Board A
C89 rewrites. The checks above do not establish guideline-by-guideline
MISRA C certification, a measured PMBus START edge, rail-voltage accuracy or
automatic restoration after CPU, clock, bus or regulator failure.
