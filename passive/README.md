# WeAct Studio STM32G474 Core Board (Long) · Passive diagnostics

P1 provides a C library for holding up to 64 previously acquired ADC
observations and a Python reader for inspecting a completed recording.
The board is the **STM32G474CEU6** on the HRTIM PWM-VID V4.3 Perma-Proto.
The [Board A diagnostic](board-a/internal_temperature.c) samples only the
STM32's internal temperature sensor. Each boot attempts 16 readings at
nominal 10 ms intervals, publishes a P1 record in RAM and idles. It has
no external pin configuration, serial interface or output commands.
The [bench record](BENCH.md) confirms that the corrected image was installed
and read back during the passive trial. A later December 12
[development run](../qualification/development-20261212/) installed the
fault-injection development image; this reader still analyzes the saved
passive recordings offline. The active fault-injection image does not
publish PAD1 internal-temperature recordings, so these report options
cannot be used as live Board A acquisition controls.
Raw sensor codes are uncalibrated. They are not temperature in degrees.

The saved physical recordings now have [before](evidence/board-a-20261212/before-analysis.json)
and [after](evidence/board-a-20261212/after-analysis.json) analysis reports
with explicit thresholds at 927 and 928 codes.
The [filtered analysis](evidence/board-a-20261212/filtered-analysis.json)
selects the original before recording's 30–120 ms samples with raw codes
928–929; omitted samples are not used to invent transitions.
Their [regression report](evidence/board-a-20261212/regression.json) passes
with a three-code tolerance on the matching 10 ms sample grid. The
[Python 3.9/3.15 parity record](evidence/board-a-20261212/analysis-parity.json)
shows byte-identical JSON from both interpreters for all four reports.
These are historical internal sensor samples; no faster waveform or
target voltage is inferred.

## Try a recording

From this directory on a POSIX host with Python 3.9 or 3.15, run

```sh
python3 -B -m observation_report tests/data/simulated_adc.pad
```

The first command prints a historical JSON report to standard output.
The included recording is **simulated**. Its four raw codes are 0, 1365,
2730 and 4095 at elapsed times 0, 1, 2 and 3 ms. No physical accuracy or
calibration is implied. Invalid recordings produce an error on standard
error and exit status 2. A valid interrupted recording reports its terminal
state and the valid prefix. Check `status` before using any samples.

The [inventory](evidence/inventory.json) is a historical snapshot of the
original local workspace, including generated files. Its checker is pinned
by [checks.json](evidence/checks.json) and will report drift on a fresh Git
clone or after `.git` is created. It is not a portable public-repository
check. Keep the P1 product and its evidence hashes unchanged unless a new
verification checkpoint is made.

## Analyze historical recordings

The reader can summarize selected raw ADC observations and log threshold
crossings. For example, from this directory run

```sh
python3 -B -m observation_report tests/data/simulated_adc.pad --analyze \
  --lower-code 1000 --upper-code 3000 --gap-ms 5
python3 -B -m observation_report tests/data/simulated_adc.pad --analyze \
  --start-ms 1 --end-ms 3 --min-code 1000 --max-code 3000
python3 -B -m observation_report tests/data/simulated_adc.pad \
  --baseline tests/data/simulated_adc.pad --max-abs-delta-code 0
```

`--lower-code` logs a sample below the threshold and `--upper-code` logs
one above it. The thresholds are exclusive. `--gap-ms` logs adjacent
sample intervals greater than its value. The four filter bounds are
inclusive. All code settings accept integers from 0 through 4095, the
gap accepts 1 through 1000 ms, and relative time bounds accept 0 through
63000 ms. Invalid combinations exit with status 2 and emit no report.

Analysis includes the original recording digest, terminal state, every
applied setting and the selected sample sequence. Waveform statistics
include observed extrema, exact mean numerator and denominator, step
counts and intervals between adjacent selected samples. The exact median
and population variance of the selected raw codes are reported as integer
numerator and denominator pairs; these describe the observed samples only.
Empty selections
have an empty waveform summary. Event logs identify the original sample
index and relative timestamp. Filtering cannot imply a transition across
omitted samples. These measurements have only the resolution of the
stored sample grid. In particular, the physical internal-temperature
trial sampled nominally every 10 ms and cannot resolve faster waveforms.

Regression compares two complete recordings at matching **relative**
sample times. It reports every code difference and passes only when count,
terminal status and relative tick grid agree and each absolute difference
is within the requested code tolerance. Interrupted recordings fail the
regression even if their retained prefixes match. A failed report lists
each applicable reason: status, completeness, count, relative tick grid
or code tolerance. The comparison is a
software check of raw codes. A passing result says nothing about
calibration, voltage accuracy or behavior between samples. These commands
read files only and print canonical JSON to standard output.

## Implementation and evidence

| Location | Role |
| --- | --- |
| [board-a/observation.h](board-a/observation.h) and [observation.c](board-a/observation.c) | C89 and C11 collector, caller-owned RAM, one writer and no peripheral access |
| [Internal temperature source](board-a/internal_temperature.c), [linker layout](board-a/internal_temperature.ld) and [idle loop](board-a/idle.S) | STM32G474CEU6 test application with a bounded single-page image |
| [observation_report/](observation_report/) | Offline Python reader using the standard library |
| [REQUIREMENTS.md](REQUIREMENTS.md) | P1 recording format, hazard IDs, time and resource limits |
| [verify.py](verify.py) and [tests/](tests/) | Isolated builds, native and [emulated Cortex-M4 tests](tests/run_m4.py), reader tests and report comparison |
| [review_readback.py](review_readback.py) | Offline checks for two matching memory snapshots per boot, consecutive boot IDs, the programmed image, untouched application pages and retained journal |
| [review_reference.py](review_reference.py) | Development-only worksheet for comparing a complete recording to paired reference points |
| [REVIEW.md](REVIEW.md) and [ASSESSMENT.md](ASSESSMENT.md) | Decisions, review scope and remaining evidence |
| [evidence/checks.json](evidence/checks.json) | Tool versions, test IDs, object and report hashes, coverage and findings |
| [evidence/inventory.json](evidence/inventory.json) and [starting hashes](evidence/baseline.sha256) | Historical local-workspace classification and original 385-file snapshot |

## Repeat the offline checks

The verifier needs LLVM tools on PATH, Arm GNU GCC, Cppcheck with its
supplementary MISRA add-on, Ruff, Pylint and Bandit. Both Python
environments need pytest. Python 3.9 also needs mypy. Exact tested versions
are in the [run evidence](evidence/checks.json). The reader has no external
Python dependencies. The development suite uses a separate environment for
Unicorn 2.1.4. This environment already exists on the verification Mac.
On a new Mac, create it once with these commands.

```sh
python3.15 -m venv "$HOME/Library/Caches/p1-software-verification"
"$HOME/Library/Caches/p1-software-verification/bin/python" -m pip install --only-binary=:all: unicorn==2.1.4
```

The following settings select the existing tools from the `passive` directory.

```sh
export PY39="$PWD/../../unattended-2026-12-10/build-check/py39-fi-venv/bin/python"
export PY315="$PWD/../../unattended-2026-12-10/venv/bin/python"
export ARM_CC="$PWD/../../unattended-2026-12-10/build-check/arm-gnu-toolchain-14.3.rel1-darwin-arm64-arm-none-eabi/bin/arm-none-eabi-gcc"
export LLVM_CC=/opt/homebrew/opt/llvm/bin/clang
export P1_EMULATOR_PY="$HOME/Library/Caches/p1-software-verification/bin/python"
python3 -B verify.py
```

The verifier stages an explicit list of inputs in two temporary directories,
clears inherited Python and compiler search paths, and executes the reader
with isolated Python and site packages disabled. The test tools use their
own packages. Source directories from earlier demos are never added to
the search paths. The verifier replaces `checks.json` only after all
software gates succeed. The rebuilt sensor image must match the historical
installation snapshot in the [bench manifest](evidence/bench.json). If it differs, the
verifier keeps the original evidence intact. A different image needs a
new physical acceptance record before it can inherit a hardware pass.
The verifier removes temporary binaries when it exits.

The emulator runs a temporary test program linked with the exact collector
object from each Arm build. Only the test consumer redirects its six
recordings to synthetic RAM. The simulator maps read-only code, writable
test data and a stack. No peripheral is mapped. The harness must return
within 200,000 instructions, report no failed C checks and reproduce all
664 native bytes. Both Python interpreters exercise both language modes.
The [sensor simulation](tests/temperature_m4.py) separately exercises the
actual reset entry with modeled peripheral responses. Its eight cases
cover successful publication, warm restart with ID rollover, unavailable
hardware, interrupted acquisition and invalid codes. The verifier rejects
processor sleep instructions in the final diagnostic and saves the
reproducible [bench image](evidence/internal-temperature.bin). It never
programs a board. Clock accuracy and physical calibration remain separate.

## Review a measurement

The [numeric worksheet](review_reference.py) accepts immutable reference
points in thousandths of an ADC code. The instrument ID and certificate
digest belong to the independently retained measurement record. The
worksheet verifies the pairing with the recording digest, count, order and
elapsed millisecond ticks. It uses integer arithmetic for the provisional
limits in [the contract](REQUIREMENTS.md). The reviewer must separately
validate the certificate, pairing method, timing, uncertainty budget and
calibration dates. A numeric comparison alone cannot authorize release.

The simulator also restarts the compiled diagnostic with the previous SRAM
contents retained. Two readbacks per boot must match byte for byte. The
[readback checker](review_readback.py) validates the boot counter and its
inverse, the publication length, cleared padding, CRC, sample grid and
unsaturated raw codes before returning either recording. Both resulting
reports must match across Python versions. These are simulated samples.

## Read the physical recordings

These saved recordings came from consecutive boots of Board A. The same
reader and format checks apply to both. No hardware connection is needed.

```sh
python3 -B -m observation_report evidence/board-a-20261212/before.pad
python3 -B -m observation_report evidence/board-a-20261212/after.pad
```
