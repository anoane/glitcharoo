# Passive diagnostics P1 · Verification and decisions

12 December 2026 · WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6

**Release withheld.** The corrected diagnostic passed [Board A installation,
readback and warm restart](BENCH.md). The [plan](../PASSIVE_DIAGNOSTICS_PLAN.md)
requires independent reviews and calibrated evidence before acceptance.
That installation is historical: a later December 12
[development run](../qualification/development-20261212/) installed the
fault-injection development image on Board A. The passive recording and
image artifacts remain available for offline review.

## Metrics

| Measure | Result | Interpretation |
| --- | --- | --- |
| [Inventory](evidence/inventory.json) | 100% of the recorded snapshot classified | 7 passive product files. The linked ledger gives current counts for development, third-party, historical and excluded files. Re-run the inventory check after other project edits. |
| [Safety requirements](REQUIREMENTS.md) | 10/12 with passing evidence (83.3%) | S07 still needs independent review. S08 needs calibrated evidence. |
| [MISRA C:2025 assessment](ASSESSMENT.md) | Unassessed | Normative denominator unavailable. |
| Open safety findings | 2 | Independent isolation review and calibrated hardware behavior. |
| Unsupported deviations | 0 submitted | No approved deviations. Unknown 2025 findings remain unassessed. |
| [Host parity](evidence/checks.json) | 12/12 exact comparisons (100%) | Ten baseline reports plus threshold analysis and regression reports. |

## Phase review

| Phase | Result | Supporting evidence or outstanding requirement |
| --- | --- | --- |
| 1 · Inventory and isolation | Maintainer checks passed, independent review open | [Starting hashes](evidence/baseline.sha256), [inventory](evidence/inventory.json), explicit source staging and symbol checks. |
| 2 · Safety requirements | Drafted, hardware acceptance open | [Contract](REQUIREMENTS.md) and review rows below. Provisional physical limits await review. |
| 3 · Reproducible build | Passed for the collector, sensor image and reader | Two clean directories produced identical native and Cortex-M4 object hashes in both modes. Both readers imported the staged package. The two linked sensor images match byte for byte. |
| 4 · Portability | Offline checks passed | C89 and C11 on Clang and Arm GCC, four assertion controls, no unresolved symbols. Both modes passed Arm GCC static analysis, Clang-tidy and Cppcheck. See [C review](ASSESSMENT.md). |
| 5 · MISRA | Unassessed | Normative inventory, complete enforcement plan, supplier assessment and compliance review outstanding. |
| 6 · Offline verification | Passed for selected software | Native ASan and UBSan runs covered 122/122 collector lines, 44/44 branches and 7/7 functions in each mode. The Cortex-M4 emulator reproduced 664/664 bytes in all four runs. |
| 7 · Host quality | Passed | 91 collected, 91 passed, 0 failed and 0 skipped under each of Python 3.9.25 and 3.15.3. All twelve canonical JSON outputs matched exactly. |
| 8 · Independent measurement | Open | The [internal sensor trial](BENCH.md) passed. The [reference worksheet](review_reference.py) has synthetic data only. Independent calibration, uncertainty evidence and hardware review remain open. |
| 9 · Release | Open | No independent signature or accepted physical baseline. The new offline reporting features remain development work. |

## Historical report extensions

The Python reader now accepts raw ADC thresholds, relative-time and code
filters, and a sample-gap limit. It emits deterministic threshold and gap
events and statistics for adjacent observed samples, including exact median
and variance of the selected codes. A separate regression
report compares complete recordings on the same relative tick grid with an
explicit integer-code tolerance and reports failure reasons. The original
P1 report, recording bytes and
historically installed Board A image artifact are unchanged. The additional tests passed under
both Python interpreters. These reports do not establish continuous waveform
shape, physical timebase accuracy or calibrated voltage. The 10 ms nominal
internal-sensor trial cannot resolve faster behavior. See the [usage guide](README.md)
and [report requirements](REQUIREMENTS.md).
The active Board A fault-injection image has no PAD1 internal-temperature
publication path; this report extension is an offline historical tool only.

[Tool evidence](evidence/checks.json) includes versions, command settings,
source and artifact hashes, test IDs, collection counts and add-on findings.
Ruff lint and format, Pylint E/F and strict mypy targeting 3.9 checked twelve
Python files. Bandit checked both reader files and the inventory, both emulator
runners, the readback checker and reference tool. The verifier and four pytest files are
development code outside this Bandit run. The [test suite](tests/)
includes inventory tampering, all 48 truncations and 384 single-bit changes
of the simulated input. Collector branch coverage excludes the sensor adapter and assembly.
Python branch coverage and hardware coverage are unmeasured.

## Safety evidence

The owner implements the mitigation. The reviewer column records the
actual review status. These rows document the maintainer's own checks.
No independent approval is implied.

| ID | Component and configuration | Owner | Severity | Expected result and evidence | Reviewer | Disposition |
| --- | --- | --- | --- | --- | --- | --- |
| S01 | C89/C11 startup and reset | C maintainer | High | [check_restart](tests/collector_test.c) clears old storage, invalid ID and empty completion. No prior data visible. | Maintainer | Pass offline |
| S02 | Collector and Python reader | C and Python maintainers | High | [C checks](tests/collector_test.c) and [test_interruptions](tests/test_report.py) distinguish valid zero from unavailable input. | Maintainer | Pass offline |
| S03 | Tick and disconnect handling | C and Python maintainers | High | [check_ticks](tests/collector_test.c) and [test_rollover](tests/test_report.py) verify wrap, exact limits and stale or reversed time. Exports remain historical. | Maintainer | Pass offline |
| S04 | Fixed capacity and bounded reads | C and Python maintainers | High | [check_storage](tests/collector_test.c) and [reader tests](tests/test_report.py) verify the 64th sample seals the record, excess is refused and nonregular inputs are rejected. | Maintainer | Pass offline |
| S05 | P1 framing and integrity | Python maintainer | High | [test_invalid and mutation checks](tests/test_report.py) reject malformed data including reordered entries with valid CRC. | Maintainer | Pass offline |
| S06 | Reporting and CLI | Python maintainer | High | [test_cli](tests/test_report.py) confirms empty output on rejection, integer reports on valid data and no source edits. | Maintainer | Pass offline |
| S07 | Isolated product and staged imports | Maintainer | High | [Verifier](verify.py) checks imports, includes, symbols, reproducibility and isolated execution. The [Cortex-M4 test](tests/run_m4.py) maps no peripheral regions. [Inventory test](tests/test_inventory.py) rejects unreviewed sources and stale hashes. | Independent reviewer pending | Open |
| S08 | V4.3 hardware and passive acquisition | Hardware lead | High | [Internal sensor readback and warm restart](BENCH.md) passed. Independent calibration, switch behavior, input loss and disconnect testing remain outstanding. | Hardware reviewer pending | Open |
| S09 | Internal temperature application | Firmware maintainer | High | [Peripheral simulation](tests/temperature_m4.py) allowed the internal ADC, clock, tick and RAM only. | Maintainer | Pass offline |
| S10 | Missing input and timeouts | Firmware maintainer | High | [Fault cases](evidence/checks.json) ended with unavailable status and the valid prefix only. | Maintainer | Pass offline |
| S11 | Retained SRAM | Firmware maintainer | High | [Reset scenarios](tests/temperature_m4.py) invalidated length, changed ID and checked rollover. | Maintainer | Pass offline |
| S12 | Debugger reconnection | Firmware maintainer | High | [Physical run log](BENCH.md) confirms separate flash readbacks and matching SRAM pairs across restart. Both records passed the [readback checker](review_readback.py). | Maintainer | Pass on Board A |

### Isolation and earlier findings

The portable collector writes only to a caller-owned RAM record. The
STM32 adapter configures only the internal sensor, ADC clock and core tick.
It publishes in RAM and has no external GPIO or serial interface.
The Python CLI reads one bounded
regular file and writes to standard streams. There is no serial or network
API. These observations depend on a trusted caller supplying ordinary
memory, a trusted local file system and an unmodified runtime. Static
imports and symbols alone cannot prove isolation.

The [test harness](tests/collector_test.c) and collector ran on an emulated
Cortex-M4 in both C89 and C11. The verifier compared the full stream
against the native executions. This covers the exercised paths only.
The eight earlier calibration reports under
`unattended-2026-12-10/results/` (historical sibling: `unattended-2026-12-10/results`)
carry neither a P1 recording hash nor a calibration certificate digest.
They cannot establish measurement accuracy for this snapshot.

| ID | Component and configuration | Owner | Severity | Expected result and evidence | Reviewer | Disposition |
| --- | --- | --- | --- | --- | --- | --- |
| B01 | Legacy root build | Build maintainer | High | [Explicit P1 build](verify.py) avoids retired paths and initializes two empty staging directories. | Maintainer | Excluded, legacy build unresolved |
| B02 | 73 diagnostics in 11 platform files | Firmware maintainer | High | [C89 evidence](evidence/checks.json) covers the selected C source and header. None of the 11 files are included. | Maintainer | Excluded, prior diagnostics remain |
| B03 | 21 stale Python files | Host maintainer | High | [Reader](observation_report/) and [test_import_and_reference](tests/test_report.py) verify independent package identity. | Maintainer | Excluded, earlier package untouched |
| B04 | Prior assertion macro | C maintainer | Medium | [P1 source](board-a/observation.c) guards the entire declaration. Negative controls use a temporary copy. | Maintainer | P1 passed, legacy issue excluded |
| B05 | Board B image and Pico build labels | Bench maintainer | Medium | Neither development board participates in the isolated build. The [old review](../REVIEW.md) remains applicable to those images. | Maintainer | Excluded, no physical evidence accepted |

## Evidence integrity check

The [verification script](verify.py) compares the rebuilt image size and
SHA-256 to the passive-trial image and both historical physical readbacks. It checks each
acquisition summary against the paired memory snapshots, original P1
recording, flash record and journal digest. The [regression tests](tests/test_inventory.py)
exercise image mismatch and inconsistent acquisition fields. In a separate
end-to-end check, four extra no-operation instructions in a temporary
copy of the idle loop changed the binary. Verification rejected that build
and all 16 previously saved evidence files retained their original hashes.
These checks establish internal consistency. Independent reviewers still
need to validate the provenance of the records.

## Required independent record

Bind the decision to the SHA-256 printed by `inventory.py`, the artifact
hashes in [checks.json](evidence/checks.json), compiler configuration,
reviewer identity, review date and signature. Record the board and instrument
identifiers, calibration certificate and dates, resolution, uncertainty,
pairing log, raw input hashes, startup and interruption observations, and
any exclusions. Report C compliance, measurement accuracy and system safety
separately. Reopen affected rows after any source, configuration or tool
change. The numeric worksheet and a matching digest cannot substitute for
independent review.
