# Software quality record · 12 December 2026

This record separates checks of current source from verification of the
installed targetless development rig. A passing check covers its stated inputs
and configuration; it is not a MISRA C certification or a target-rail waveform
measurement. Pico build directories contain downloaded `picotool` sources and
generated files, which the root [Ruff configuration](../../pyproject.toml)
excludes from owned-source lint and format checks.

## Current Python source

| Check | Result | Scope and qualification |
| --- | --- | --- |
| Ruff 0.17.6 lint | [Pass](quality-final-postinstall-ruff-lint.log) | `ruff check .` with Python 3.9 as the configured target; generated Pico `build-*` directories excluded. |
| Ruff 0.17.6 format | [Pass](quality-final-postinstall-ruff-format.log) | `ruff format --check .`; 225 discovered formatter units already formatted on the latest source. |
| Pylint 4.1.4 E/F | [Pass](quality-final-pylint.log) | 101 non-test owned `.py` files. The import path included Board B, project root and pyserial; `--source-roots=other-dev-boards/board-b/host` preserved the historical simulator's relative imports. |
| Bandit 1.9.4 | [Pass, zero findings](quality-final-bandit.json) | The same 101 non-test files, with zero scan errors. Test files were excluded because pytest assertions trigger `B101`. |
| Mypy 1.18.2 targeting Python 3.9 | [Pass](quality-final-mypy-main.log) | `--check-untyped-defs --ignore-missing-imports --explicit-package-bases`: 86 main/Pico source files and the unchanged Board B groups of [2](quality-final-mypy-board-b-root_firmware.log), [5](quality-final-mypy-board-b-evidence.log), [5](quality-final-mypy-board-b-host.log) and [3](quality-final-mypy-board-b-tools.log). The groups avoid duplicate module names; this is not a strict typed-interface claim. |
| Python 3.9.25 and 3.15.3 syntax | Pass | All 152 discovered `.py` files, including 146 owned and six downloaded Pico build helpers, compiled in memory under [3.9](quality-final-postinstall-syntax-39.log) and [3.15](quality-final-postinstall-syntax-315.log). |
| Root pytest | Pass | [372 passed](quality-final-postinstall-pytest-39.log) under Python 3.9; [372 passed plus 100 reported subtests](quality-final-postinstall-pytest-315.log) under Python 3.15, excluding the separately verified `passive/` tree. |
| A-only physical helper source | Pass | The [preflash reader](physical-shape-grid-a-preflight.py), [COMMIT-only runner](physical-shape-grid-commit-only.py), and [offline adjudicator](regression_shape_grid_commit.py) parse under Python 3.9/3.15, pass Ruff, [Pylint E/F](quality-final-postinstall-pylint-physical.log), [Bandit](quality-final-postinstall-bandit-physical.log), and [Python 3.9 mypy](quality-final-postinstall-mypy-physical.log). The first two were used on the exact Pico/Board A rig with no output-start command. |
| Physical shape-grid COMMIT regression | Pass, no output start | The [offline adjudicator](regression_shape_grid_commit.py) checked six saved physical COMMIT cases, 88 prevalidated candidate settings, all 16 varied shape fields, 738 CRC-decoded Pico USB requests, safe final status, exact application and unchanged full journal. Its [Python 3.9](shape-grid-commit-regression-py39.json) and [3.15](shape-grid-commit-regression-py315.json) reports are byte-identical, SHA-256 `d7c66039a1c403ef9503a029e8427e41c88cf8da970da17b25dd0a5620ebd3f6`. Board B remained silent, so this is not a LINE or rail waveform qualification. |
| Isolated passive P1 verifier | Pass | `passive/verify.py` rebuilt C89/C11 native and Arm objects, ran sanitizer, emulator, reporter and 91 pytest cases on each Python version; [its report](../../passive/evidence/checks.json) confirms the recorded PAD1 image fingerprint. The PAD1 image is historical, not the current Board A application. |
| Offline Pico/Board B simulations | Pass | 35 deterministic synthetic scenarios produce byte-identical [3.9](../simulations/suite-staged-py39.json) and [3.15](../simulations/suite-staged-py315.json) reports, SHA-256 `0de89f5d4fb7166ae0c45c24cc02213088bdbd9575ed9b90688dbabae69f6e87`. The new staged geometry and duty-run models use synthetic complete cycles, not Board A's 1 ms sampling cadence. All 21 focused tests pass on each interpreter. |
| Host US campaign dry run | Pass | The [example](../../board_a_host/examples/us_campaign_331.json) renders four prevalidated candidates. Python [3.9](host-us-campaign-final-py39.json) and [3.15](host-us-campaign-final-py315.json) outputs are byte-identical, SHA-256 `b8029ca4546fde48506ef3bdcc8c5ce1464a21b248e1083ec069d0500b8626f1`. All 29 focused tests, including mixed EVENT_MASK rules, pass on each interpreter; no live CLI run was made. |
| Offline shape campaign preview and log validator | Pass | The [example](../../board_a_host/examples/shape_campaign_331.json) has four prevalidated shape candidates. Python [3.9](host-shape-grid-preview-final-py39.json) and [3.15](host-shape-grid-preview-final-py315.json) outputs are byte-identical, SHA-256 `dc5f18877d277a5da3332126b513a71b9fc0383808d150a9e5f5c42f9a00c693`. All 30 focused tests pass on each interpreter. The planner and saved-log validator do not open USB or RUN a board. |
| C/Python shape differential fuzz | Pass | [912 deterministic cases](SHAPE_DIFFERENTIAL_FUZZ.md) compare the actual C89 shape compiler/cursor with the independent Python preview: 460 accepted and 452 rejected, with matching event timing, codes and kinds. The latest [3.9](shape-differential-final-py39.json) and [3.15](shape-differential-final-py315.json) reports remain byte-identical, SHA-256 `35dfbb41519e57f6eedc4dbd50bfc5a4c93151c6aee321cd3de178a6e60da44c`. |
| Physical WATCH evidence adjudication | Pass | The independent offline validator checked the saved Pico transport, Board B period pairs, RAM log, final board states and full ST-LINK readback. Its [3.9](physical-ram-watch-adjudication-py39.json) and [3.15](physical-ram-watch-adjudication-py315.json) reports are byte-identical, SHA-256 `f16d128973de90ed467390a2b0aaecce0eb2cebcca435eb94e2dcb4e26fc3b26`. |

## Firmware source and installed artifacts

The previously installed [86,856-byte Board A RULE-to-TIM3 image](board-a-rule-tim3-offset-admission-candidate.bin)
has SHA-256 `bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e`.
At its installation checkpoint, an independent strict-C89 ARM rebuild was
byte identical. The later [source safety corrections](BOARD_A_SOURCE_SAFETY_FIXES.md)
are included in the now-installed shape-grid image. The full fault
module [quality gate](fi-us-offset-admission-full-fault-quality.log) passed
native ASan/UBSan, 10,000 schedule property cases, ARM C89/C11 object checks,
Clang Format, Clang Tidy and Cppcheck. The exact ST-LINK install and
[full readback](board-a-after-offset-admission-readback-verification.json)
matched the application and preserved the whole 2,028-record journal. The
[bounded impossible-trigger case](physical-rule-tim3-no-match-offset-admission.json)
passed with zero output events and an unchanged
[second full read](board-a-after-offset-no-match-readback-verification.json).
The [independent adjudicator](physical-rule-tim3-no-match-offset-admission-adjudication.json)
replayed 119 Pico frames, 110 UART operations, every RAM record and both
full-flash reads; its Python 3.9/3.15 results are byte identical. This
verifies the no-output timeout path, not a LINE pulse or trigger latency.

The previously installed [286,720-byte Pico 2 W bridge](pico2-us-campaign-bridge-candidate.uf2)
has SHA-256 `f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3`.
An independent RP2350 rebuild was byte identical. Native C11 ASan/UBSan
tests passed 50 development scenario groups plus 5,000 malformed chunks,
and the legacy V7.8 suite passed 38 groups plus 5,000 malformed chunks.
`picotool` programmed and verified the exact RP2350 A2 chip. No independent
Pico full-flash readback was taken.

Board B's last verified installation is the [80,584-byte strict-C89
application](board-b-c89-source-only-candidate.bin), SHA-256
`171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310`.
The resident loader verified each write and full-image CRC; a later forced
strict-C89 [source rebuild](board-b-after-us-campaign-source-check.log)
wrapped to the same installed image bytes. Board B does not currently reply
to Pico UART at either supported baud, including after a diagnostic Pico
rollback, so new B-dependent physical tests are pending. Its loader CRC is
not an independent full-flash readback.

The independently reviewed [shape compiler](../../board-a/firmware/fault/SHAPE_COMPILER.md),
[16-field shape sweep](../../board-a/firmware/fault/SHAPE_SWEEP.md),
[SENSE-to-DAC replay](../../board-a/firmware/fault/SENSE_DAC_REPLAY.md),
[PMBus actuator](../../board-a/firmware/fault/PMBUS_ACTUATOR.md), and
[PMBus runtime](../../board-a/firmware/fault/PMBUS_RUNTIME.md) pass source
quality checks. The new shape sweep is linked into the installed Board A
image, while SENSE-to-DAC replay and PMBus runtime remain source-only. Their
physical actuation paths remain unqualified. The [full fault quality gate](fi-shape-sweep-quality.log)
includes native sanitizer tests, ARM C89/C11 object checks, Clang Format,
Clang Tidy, and Cppcheck for those modules. Targeted MISRA scans retain
advisory findings, and the broader firmware has no guideline-by-guideline
compliance assessment.

A separate opt-in [shape campaign integration](BOARD_A_SHAPE_DEV_SOURCE_ONLY.md)
originally built a 91,004-byte strict-C89 Board A image, SHA-256
`c419cb6a8e1d1f1d6abb3bca14d97345a04926a8a4c8b05b9b671d28b53954fd`.
Its [module quality](shape-dev-source-quality.log), [Board A check](shape-dev-board-check.log)
and [dual-image rebuild](shape-dev-dual-build.log) passed at that checkpoint;
the feature-off image then reproduced installed `bc66e16f...`. The current
corrected [shape source candidate](board-a-shape-dev-safety-source-candidate.bin)
is 91,112 bytes, SHA-256
`66aa8574229622950723058ee64b7e68fbc83b58a453ca9e78d6c661885069b5`.
An earlier opt-in [Pico shape bridge](pico2-shape-source-candidate.uf2) built with SHA-256
`ec796f1d6add1329a926141bbbf76de70aaffef473fbf22b0c932f8dbb9e6a9b`;
at that checkpoint its default build still matched the installed
`f278c404...` image. Those optional artifacts are historical and were not
flashed.

The installed [Board A connected shape-grid C89 image](board-a-connected-shape-grid-c89-source-only.bin)
is 100,680 bytes, SHA-256
`3cc327a2ef62e964bd0477721fc3c5caabd102572b262ee59033cde61a484aa6`.
Its [manifest](board-a-connected-shape-grid-source-only-manifest.md) records
strict C89/C11 links, full Board A check, maps and a current static stack
estimate. The [independent review](CONNECTED_SHAPE_GRID_INDEPENDENT_REVIEW.md)
found no unresolved source-level contract blocker. The installed
[Pico RP2350 bridge](pico2-shape-grid-source-candidate.uf2) is
303,616 bytes, SHA-256
`0a1c23f3e71304ab34b78b0ad20fcedbbbb32d463d3141dac58dd995fd52c5f1`.
Its [manifest](pico2-shape-grid-source-candidate.md) records 54 native
ASan/UBSan scenario groups plus 5,000 malformed chunks and a clean SDK UF2
validation. The current default-OFF Pico source build differs from the
historical Pico image because the current default development code also
adds PWM duty trigger kinds 16/17; no byte-identity claim is made. Both
optional images were flashed and verified on their exact identified targets.
The [Board A final full readback](board-a-shape-grid-final-validation.json)
matches the new image and preserves every byte of the 64 KiB journal from the
pre-install archive. [Six COMMIT cases](shape-grid-commit-regression-py39.json)
read back rectangle, ramp, triangle and piecewise plans with all 16 field
types varied and no RUN. Full `clang-format` on the large Pico
test bridge file timed out with both Homebrew LLVM 23 and Apple LLVM 21;
edited production bridge ranges were formatted. The Board A map reserves
6,372 stack bytes; static visible nested frames sum to 3,784 bytes before
interrupts. Same-boot [ST-LINK RAM evidence](board-a-shape-grid-final-validation.json)
found 1,676 untouched painted stack bytes after the deepest COMMIT case.
Single-candidate timing under the 50 ms IWDG during RUN remains unmeasured.
The connected grid journal stores every
configured field, including active attempt timeout, but its LINE waveform
and target response have no physical qualification.

### Earlier source checkpoints

The [microsecond schedule and TIM3 development executor](../../board-a/firmware/fault/MICROSECOND_SCHEDULE.md)
passed native C89 ASan/UBSan tests, including 99/100 us first-deadline,
negative-offset capability and normalized-boundary cases. A separate 10,000
seeded-case schedule property test passed under the same sanitizers, varying
all currently exposed timing parameters and checking every event against an
arithmetic oracle. `make -C
board-a/firmware check HOST_CC=clang` passed after the source additions,
including ARM C89 core/hardware compilation, Clang Format (now checking
startup.c), Clang Tidy and Cppcheck. Strict ARM GCC C89 builds passed with the
development flag ON and OFF. At that source checkpoint, the OFF binary still
hashed to the previously installed application. The first [77,060-byte development candidate](board-a-us-dev-tim3-source-candidate.json)
had SHA-256 `3928bd9abacf5873beceb712c4fe9713d59e27fe132ecc2ac10dc44368306a2e`.
An independent follow-up found that the 1 ms HRTIM maintenance tick could
overwrite a TIM3 compare write. The guarded
[77,080-byte candidate](board-a-us-dev-tim3-hrpwm-race-candidate.json),
SHA-256 `1e5967f5bee4f0f14eeb1c14aa2fc7173f55cf6893881d0e90d0a69aa3ff9e8f`,
skips that maintenance write during the optional shot. It passed the full
Board A firmware check and strict ARM C89 ON/OFF builds; an independent source
review approved bounded targetless bring-up.
Vector entries were verified at TIM3 IRQ29 and USART3 IRQ39. Independent
review approved source integration and bounded targetless development-board
bring-up, while requiring physical timing and gate evidence before
target-connected use or unattended microsecond sweeping. The corrected candidate was
installed on Board A after an exact-identity safe preflight. Its
[full-flash readback](board-a-after-us-dev-race-fix-validation.json) matched
the reviewed application and preserved all 2,028 journal records byte for
byte; [post-install status](physical-us-dev-race-fix-postinstall-safe-readback.json)
found Board A off and Board B passive. No microsecond pulse had yet been
measured electrically at that checkpoint. `make -B -C other-dev-boards/board-b/firmware all check
HOST_CC=clang` passed again, including its C89 target-emulator MISRA addon,
Clang Format, Clang Tidy, Cppcheck and native ASan/UBSan tests. The rebuilt
78,680-byte Board B app SHA-256 remained
`1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab`,
matching the previously verified installed app.

A later [shared USART3 admission fix](UART_OVERFLOW_FIX.md) was initially
source-only and had separately pinned Board A and Board B binaries. Its native
tests reject a valid fault-command prefix followed by an overlong suffix,
ring saturation and UART errors. The reviewed final variant is now included
in the current Board A and Board B installations described above.

The [previously installed 73,284-byte Board A application](board-a-ram-unwired-source-candidate.bin)
has SHA-256 `e29011d0d9fb2b0ede5f41401dec9037ed3efcc64ab61b8ea2179bb84fb9c856`.
The [full ST-LINK read after WATCH](board-a-after-ram-watch-validation.json)
found its application exact and all 2,028 CRC-valid journal records
byte-identical to the prior read, with 20 erased slots. The
[physical WATCH run](physical-ram-mixed-rule-match-watch.json) and its offline
adjudication concern the connected targetless rig; neither measured a target
rail or a common electrical trigger-to-LINE delay.

The Pico SDK uses C11; the currently installed Board B application has a
strict-C89 source rebuild matching its installed image. The complete firmware
paths have not had a guideline-by-guideline MISRA review. The passive image's
independent measurement review also remains open. Python syntax, finite tests
and a matching report fingerprint do not establish that every runtime path
behaves identically on Python 3.9 and 3.15.
