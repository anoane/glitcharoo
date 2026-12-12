# Source tree review · 12 December 2026

**Current Board A image:** The ST-LINK-identified WeAct STM32G474CEU6 Board A
runs the independently reviewed
[100,680-byte connected shape-grid C89 image](qualification/development-20261212/board-a-connected-shape-grid-c89-source-only.bin)
(SHA-256 `3cc327a2ef62e964bd0477721fc3c5caabd102572b262ee59033cde61a484aa6`).
The exact [full ST-LINK readback](qualification/development-20261212/board-a-shape-grid-final-validation.json)
matches the image and preserves all 2,028 journal records. The Pico 2 W runs
the exact RP2350 A2 verified [shape bridge](qualification/development-20261212/pico2-shape-grid-source-candidate.uf2).
Six [COMMIT-only cases](qualification/development-20261212/shape-grid-commit-regression-py39.json)
passed with 88 prevalidated candidate settings and every one of the 16 shape
fields varied; no output-start command was sent. Board B remained UART-silent
through a two-hour 40-poll watcher and the final preflight. Current-image
LINE timing and rail voltage are therefore unmeasured.

**Previous Board A offset checkpoint:** The ST-LINK-identified WeAct STM32G474CEU6 Board A
ran the independently reviewed 86,856-byte
[RULE-to-TIM3 offset-admission image](qualification/development-20261212/board-a-rule-tim3-offset-admission-candidate.bin)
(SHA-256 `bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e`).
It retains direct TIMER and RULE signed-offset behavior and rejects unsupported
negative-offset trigger types before normalization. An isolated strict-C89 ARM
rebuild was byte identical. The exact ST-LINK install and
[independent full readback](qualification/development-20261212/board-a-after-offset-admission-readback-verification.json)
matched the application, erased tail and entire byte-identical 2,028-record
journal. The replacement [impossible-trigger run](qualification/development-20261212/physical-rule-tim3-no-match-offset-admission.json)
passed with 753 RULE samples, zero output events, a complete volatile RAM
timeout log and final Board A off. A second [full readback](qualification/development-20261212/board-a-after-offset-no-match-readback-verification.json)
was byte identical after this run. New LINE timing remains unqualified while
Board B is UART-silent.
The [independent offset-image adjudication](qualification/development-20261212/physical-rule-tim3-no-match-offset-admission-adjudication.json)
checked 119 CRC-valid Pico frames, 110 UART operations, all 44 RAM records and
both 512 KiB reads; Python 3.9/3.15 reports are byte identical.

**Prior RULE-to-TIM3 checkpoint:** The ST-LINK-identified WeAct STM32G474CEU6 Board A
runs the independently reviewed 86,844-byte
[RULE-to-TIM3 RAM campaign candidate](qualification/development-20261212/board-a-rule-tim3-campaign-candidate.bin)
(SHA-256 `285d7f17a10738c412f116be83936125eaad34d9ef5c1adaad1200839a476523`).
OpenOCD programmed and verified the image using the exact ST-LINK serial.
An independent [full 512 KiB readback](qualification/development-20261212/board-a-rule-tim3-campaign-readback-verification.json)
matched the application exactly, preserved the entire 64 KiB journal byte for
byte, and found the remaining application flash erased. The live
[Board A-only readback](qualification/development-20261212/physical-rule-campaign-a-only-readonly.json)
found the new TIM3 mode present and inactive, all managed outputs off, both
interlocks high and the journal clean with 2,028 used and 20 free records.
The [bounded impossible-trigger run](qualification/development-20261212/physical-rule-tim3-no-match-a-only-final.json)
passed: `SENSE AND NOT SENSE` remained false over 748 sampled observations,
zero output events occurred, the timeout was logged in volatile RAM, and Board
A ended off. A second [full-flash readback](qualification/development-20261212/board-a-after-rule-no-match-readback-verification.json)
was byte identical to the post-install 512 KiB image. Independent source
review approved bounded targetless installation; physical RULE-to-TIM3 LINE
pulses and timing remain to be checked with a responsive Board B.
The [offline adjudicator](qualification/development-20261212/physical-rule-tim3-no-match-a-only-adjudication.json)
replayed 120 CRC-valid Pico frames and 111 UART operations, checked all 44
RAM records and both full-flash reads, and produced the same semantic
fingerprint on Python 3.9 and 3.15.

**Previous Board A checkpoint:** Board A ran the independently reviewed
[82,040-byte strict-C89 response-guard TIM3 candidate](qualification/development-20261212/board-a-response-guard-tim3-candidate.bin)
(SHA-256 `b78fca1fcb8871c095f7355520488b48b88191acb1c5eaf49ac7ce3512c25218`).
OpenOCD verified the exact image. The
[post-regression full-flash validation](qualification/development-20261212/board-a-after-response-guard-regression-validation.json)
matched the application and all 2,028 existing journal records byte for byte,
with 20 free slots. Its full-flash SHA-256 remained
`c56459150754760f7aab0a92d083543680e60e449efb97e84c6fd829cbb312e1`
after both directions of TIM3 shots, RAM campaigns and disarmed response
admission tests. The [final readback](qualification/development-20261212/physical-after-response-guard-stack-safe-readback.json)
found Board A off and Board B passive. The painted stack retained 5,108
untouched bytes across these exercised paths; this is observed high water,
not a worst-case stack proof. The new response guard rejects elapsed-only and
`SENSE OR elapsed` success conditions, while admitting `SENSE AND elapsed`.
All three [disarmed physical admission cases](qualification/development-20261212/physical-response-guard-elapsed-only.json)
passed with zero output events and an unchanged journal.
The [independent adjudication](qualification/development-20261212/RESPONSE_GUARD_PHYSICAL_ADJUDICATION.md)
rechecked the raw Pico frames, both Board B pulse captures, all three
admission decisions, full-flash equality and final safe state on Python
3.9 and 3.15 with byte-identical reports.

**Current debug boards:** The identified Pico 2 W runs the independently
reviewed [286,720-byte US campaign bridge](qualification/development-20261212/pico2-us-campaign-bridge-candidate.uf2)
(SHA-256 `f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3`).
`picotool` programmed and independently verified it on RP2350 A2 chip ID
`b182fb16d12053f4`. The [install log](qualification/development-20261212/pico2-us-campaign-bridge-reinstall.log)
records the final verified installation. Pico opens Board A and checks its new
readback, but Board B has stopped replying to UART at either 921600 or
115200 baud. A diagnostic rollback to the [previous bridge](qualification/development-20261212/pico2-us-watch-candidate.uf2)
reproduced the same [B timeout](qualification/development-20261212/pico2-rollback-b-uart-diagnostic.json);
the new bridge was then reinstalled. Thus B-dependent new physical campaigns
are pending a responsive Board B. Board B's last verified installation is the
[80,584-byte strict-C89 target emulator](qualification/development-20261212/board-b-c89-source-only-candidate.bin)
(SHA-256 `171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310`),
verified by the [resident loader](qualification/development-20261212/board-b-c89-install.json)
with per-write and full-image checks. Board B has no independent full-flash
readback. A fresh strict-C89 Board B rebuild passed the
[full source checks](qualification/development-20261212/board-b-after-us-campaign-source-check.log);
wrapping its raw application with the resident-loader header and CRC produced
the exact installed candidate SHA-256 above. The preceding strict-C89 Board A/Board B pair passed three targetless TIM3 pulse captures:
[positive](qualification/development-20261212/physical-us-three-pulse-up-unified-c89.json)
and [negative](qualification/development-20261212/physical-us-three-pulse-down-unified-c89.json)
with the previous Board B image, then a
[positive repeat](qualification/development-20261212/physical-us-three-pulse-up-both-unified-c89.json)
after Board B's C89 update. Board B retained 2,048 individual LINE
period/high pairs in each run, resolving all three finite duty windows.
The pair also passed RAM-only [found](qualification/development-20261212/physical-ram-campaign-found-both-unified-c89.json)
and [exhausted](qualification/development-20261212/physical-ram-campaign-exhausted-both-unified-c89.json)
four-candidate, two-axis searches against a simulated SENSE response,
[variable-duty replay](qualification/development-20261212/physical-variable-duty-follower-both-unified-c89.json),
[400-count extension](qualification/development-20261212/physical-variable-duty-extend-both-unified-c89.json),
and a [32-sample SENSE diagnostic](qualification/development-20261212/physical-active-diag-sense-both-unified-c89.json).
The new [bounded PMBus actuator core](board-a/firmware/fault/PMBUS_ACTUATOR.md)
is source-only and unlinked. Independent review fixed an active-restart bug
that could have lost nominal-restore state. Its strict-C89 sanitizer and
[full source quality gate](qualification/development-20261212/fi-pmbus-actuator-independent-quality.log)
pass, but no regulator profile, physical PMBus transaction or rail readback
has been qualified.
The previous response-guard Board A image separately passed
[positive](qualification/development-20261212/physical-us-three-pulse-up-response-guard.json)
and [negative](qualification/development-20261212/physical-us-three-pulse-down-response-guard.json)
TIMER shots and RAM-only
[found](qualification/development-20261212/physical-ram-campaign-found-response-guard.json)
and [exhausted](qualification/development-20261212/physical-ram-campaign-exhausted-response-guard.json)
searches. These are targetless tests of PWM output and campaign decisions.
No regulator rail or target MCU response was measured.

**Previously tested RAM campaign checkpoint:** Board A ran the
[73,284-byte combined fault, diagnostic and RAM-campaign application](qualification/development-20261212/board-a-ram-unwired-source-candidate.bin)
(SHA-256 `e29011d0d9fb2b0ede5f41401dec9037ed3efcc64ab61b8ea2179bb84fb9c856`).
Two halted ST-LINK full-flash reads, a read after the four-candidate RAM runs,
and later reads after the mixed-rule and WATCH runs agreed at SHA-256
`e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5`.
The latest [validator](qualification/development-20261212/board-a-after-ram-watch-validation.json)
found the exact application prefix and all 2,028 prior journal records
byte-identical and CRC-valid, with 20 free slots. The earlier
[archive](qualification/development-20261212/board-a-journal-epoch0-new-features-archive/manifest.json)
has ID `f324f38efd7f13093da515786dedb1d8569234f2c1b7445045145dc6bc62912e`.
At that checkpoint, the identified Pico 2 W ran the
[270,848-byte WATCH bridge UF2](qualification/development-20261212/pico2-watch-line-candidate.uf2)
(SHA-256 `96e7a53780a9284b6ab91425a52dcf5d3c628ccb458838f25aaeee3ea3d1f2a0`),
verified by `picotool` at its exact RP2350 chip ID. The currently installed
[microsecond WATCH bridge](qualification/development-20261212/pico2-us-watch-candidate.uf2)
is 277,504 bytes, SHA-256
`e44256e9758635c6140021a1a07b5c7ce0d64a85dedbd9f040a721d447356494`;
its exact-chip install and verification are recorded in the
[installation log](qualification/development-20261212/pico2-us-watch-install.log).
At that checkpoint, Board B ran its unchanged
78,680-byte target-emulator/capture application (SHA-256
`1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab`),
verified by resident-loader full-image CRC and identity. The
[post-installation readback](qualification/development-20261212/physical-ram-post-watch-install-safe-readback.json)
found Board A off and Board B passive; both later RAM campaign reports include
safe final status. Pico and Board B have no independent
full-flash readback.

Connected targetless evidence covers a finite LINE action after a three-step
PWM-IN high/period pattern; a sampled PWM high/period AND SENSE rule; a
nonmatching rule timeout with zero output; a four-candidate, two-axis search
that stopped on Board B's simulated SENSE response; and Board B's independent
per-attempt LINE capture. Four later cases qualified sampled SENSE and PWM
runs, a TIM4 edge event, and a nonmatching SENSE-run timeout on the installed
rule/ADC image. See the [development record](qualification/development-20261212/)
for the exact images, raw observations and failure cases. Those campaign
tests do not measure a target rail or electrical trigger-to-LINE latency.

The previous image added positive campaign offsets, configurable post-attempt
measured-SENSE predicates, 16-step consecutive PWM-IN patterns, and post-action
response rules. The [16-step high-only physical run](qualification/development-20261212/physical-sixteen-step-high-only-capture.json)
passed with Board B independent LINE capture (journal 1,932→1,973). The
[response run](qualification/development-20261212/physical-response-rule-smoke.json)
passed with Board A SENSE 999→1,301 mV, delta 302 mV, while Board B simulated
1,000→1,300 mV (1,999→2,028). The
[offset/predicate run](qualification/development-20261212/physical-offset-predicate-smoke.json)
produced the expected two attempts and outside-range match (1,973→1,999),
but its raw JSON reports `passed:false` because a runner postcheck expected
the analog-range enum to equal 1 instead of its actual value 2. The
[offline regression report](qualification/development-20261212/regression-new-features.json)
pins the raw evidence hash, revalidates the run and passes with the same
fingerprint on Python 3.9 and 3.15. The configured offset axis was read back,
but the electrical offset difference was not measured. Earlier V7.8 and
passive diagnostic records remain separate historical evidence.

The previous follower image first added bounded, targetless variable-duty
PWM-IN to LINE identity routing. The
[successful physical run](qualification/development-20261212/physical-variable-duty-follower-status-fix.json)
captured 101,253 GPU periods and 101,255 LINE periods with no reported capture
loss. Board B measured paired GPU-to-LINE rising-edge delays of
64.705–76.470 ns and falling-edge delays of 105.882–123.529 ns in separate
100 ms windows. Board A stopped explicitly; both boards were read back safe
and the 2,028-record journal remained unchanged. The retained
[first run](qualification/development-20261212/physical-variable-duty-follower.json)
reports `passed:false`: its host check wrongly required falling-to-falling
period extrema to stay within the constant-duty carrier range. Pico had
prematurely issued STOP during a read-only Board B status query, then
rejected a later valid STOP reply during cleanup. The first run's 11.8–17.6 ns
edge delays likely describe passive bypass after that STOP, not the active
HRTIM follower. A fresh identified session
confirmed safe outputs and the unchanged journal before the corrected run.
Sequential source/LINE distributions and sampled edge delays do not prove
identity on every carrier cycle, enforce a live duty envelope, or measure
a target rail.

The retained extension mode adds a positive fixed high-time shift to that
variable-duty follower. In the
[successful 400-count comparison](qualification/development-20261212/physical-variable-duty-extend-400-refresh.json),
Board B measured a 73,610 ps increase in mean GPU-to-LINE falling-edge
delay against a 73,529 ps requested extension; the rising-edge mean changed
by −19 ps. Both modes' paired edge and LINE captures reported zero loss,
and final A/B readbacks were safe. The
[first extension report](qualification/development-20261212/physical-variable-duty-extend-400.json)
remains `passed:false`: its runner let the Board B source-status check age
beyond 500 ms during serial captures, prompting Pico to issue STOP. A
[fresh safe readback](qualification/development-20261212/extend-after-failed-smoke-safe-readback.json)
confirmed both boards off/passive and the journal unchanged before the
corrected rerun. A separate
[100 ms lease case](qualification/development-20261212/physical-variable-duty-lease-expiry.json)
waited 180 ms on the host and observed `cause=2`, `out=0` and 66,548
source edges. This checks the normal software-tick expiry path, not an
independent watchdog. The 2,028-record journal remained byte-identical with
20 free slots. The extension has no calibrated target-voltage mapping,
per-cycle live envelope enforcement or target-rail measurement.

The installed image retains a disarmed-only raw SENSE recorder with configurable
ADC-code thresholds, 2–32 samples at 10–100 ms intervals, CRC-checked pages,
and [offline event, waveform, filter and regression reports](board_a_host/docs/ACTIVE_FI_DIAG.md).
Two connected 32-sample, 40 ms SENSE-step captures
([first](qualification/development-20261212/physical-active-diag-sense-unsigned-fix.json),
[repeat](qualification/development-20261212/physical-active-diag-sense-unsigned-fix-repeat.json))
passed. The second returned a full-width CRC of `4150454448`. Their
[Python 3.9/3.15 regression](qualification/development-20261212/physical-active-diag-regression-py39.json)
agreed byte for byte, with a maximum three-code difference and zero relative
tick jitter. A preserved [earlier failed repeat](qualification/development-20261212/physical-active-diag-sense-repeat.json)
exposed a decimal CRC field clamped to `2147483647`; the
[analysis](qualification/development-20261212/diag-repeat-crc-failure-analysis.json)
reconstructed its true CRC as `2937270609`, and an
[independent readback](qualification/development-20261212/diag-repeat-failed-safe-readback.json)
found both boards safe. The formatter was corrected before the two passing
captures. A [follower regression](qualification/development-20261212/physical-variable-duty-extend-after-fi-diag.json)
on the combined image measured a 73,624 ps mean falling-edge shift for a
73,529 ps request, with zero reported capture loss and safe final states.
These raw codes do not resolve short glitch waveforms or calibrate target
rail voltage.

The installed image adds an explicit RAM-only unwired campaign path. A
[four-candidate found run](qualification/development-20261212/physical-ram-campaign-found.json)
stopped when Board B's target emulator changed wired SENSE from 1,000 to
1,300 mV on the fourth LINE attempt. An otherwise identical
[exhausted run](qualification/development-20261212/physical-ram-campaign-exhausted.json)
completed all four candidates when the emulator withheld that response.
Board B captured all four LINE attempt windows in each run, and Board A's
30-record RAM logs contained 20 configuration records plus the campaign,
attempt and terminal records. Both runs ended with Board A off and Board B
passive. The independent [post-run flash readback](qualification/development-20261212/board-a-after-ram-found-exhaust-validation.json)
matched the pre-run flash byte for byte: 2,028 CRC-valid journal records and
20 free slots. The RAM logs were downloaded into the raw reports before the
readback reset erased them. These are targetless response simulations, not
measurements of a target regulator rail or MCU fault.

A later three-node PWM high/period AND SENSE rule ran with the same RAM-only
image. The [Python 3.9/3.15 adjudication](qualification/development-20261212/physical-ram-mixed-rule-adjudication-py39.json)
rechecked the pinned transport frames, 33 configuration records, terminal
records, Board B captures, safe recoveries and the full-flash readback. Its
reports are byte-identical (SHA-256
`58a23ef354fa0b026d028dc488215be8e293657de5f239b1e1f5552ae7eb139b`).
On matching input Board A ended in state 3 with two output events and Board B
measured a 470,589 ps increase in maximum LINE high time. On nonmatching
SENSE, Board A timed out in state 6, error 7 with zero output events; Board B
measured no high-time excursion. The raw runners retain `passed:false`:
two match captures each contained an isolated handoff period of 794,117 ps
or 1,752,941 ps that exceeded their strict oracle, and the reject run lost
its Pico A session during final cleanup after core checks. Separate exact-ID
recoveries found both boards safe. The
[latest full-flash check](qualification/development-20261212/board-a-after-ram-mixed-rule-validation.json)
found the application and 2,028-record journal byte-identical, with 20 free
slots. Aggregate capture and zero reported loss do not prove every carrier
cycle or electrical trigger-to-output latency.

A later [targetless WATCH run](qualification/development-20261212/physical-ram-mixed-rule-match-watch.json)
passed with the same three-node RAM rule and a 500 ms action delay. Board B's
170 MHz TIM2 retained 1,153 individual LINE period/high pairs around the
change (`tpos=1023`, stored offset 895), with zero reported capture loss.
The armed baseline high time was 126 ticks, the action 155–156 ticks for 674
periods (998.624 µs by summed timer periods), and the post-disarm passive
bypass 76 ticks. One 273-tick period occurred at the action-to-bypass handoff;
the raw sequence and anomaly are retained. The run downloaded 37 RAM records,
ended with Board A off and Board B passive, and the
[post-WATCH full-flash check](qualification/development-20261212/board-a-after-ram-watch-validation.json)
found the application and 2,028-record journal byte-identical with 20 slots
free. A [fresh final readback](qualification/development-20261212/physical-ram-post-watch-final-safe-readback.json)
confirmed both boards safe after ST-LINK reset. This captures a selected LINE
transition, not a target rail or a common electrical trigger-to-output time;
it does not establish every cycle over the whole campaign.

The [C89 microsecond schedule and TIM3 development executor](board-a/firmware/fault/MICROSECOND_SCHEDULE.md)
remain OFF by default in source. The installed
[development candidate](qualification/development-20261212/board-a-tim3-urs-ccm-uart-safe-candidate.manifest.json)
includes the [UART admission fix](qualification/development-20261212/UART_OVERFLOW_FIX.md),
a SysTick/HRTIM compare ownership guard, and a 4 KiB RAM-log relocation that
raises the static stack gap to 6,668 bytes. A first physical attempt failed
before its first scheduled duty change; the
[fault analysis](qualification/development-20261212/TIM3_FIRST_IRQ_FAULT.md)
records the likely timer `UG`/`UIF` startup race and intact journal. The
corrected `URS` image passed both targetless directions with Board B's
individual 170 MHz period/high pairs. The [post-shot validation](qualification/development-20261212/board-a-after-tim3-urs-shots-validation.json)
found the application and entire journal byte-identical to the post-install
readback. A halted RAM dump found 5,860 painted stack bytes unused after
these finite paths. Native C89 sanitizers, strict ARM C89 ON/OFF builds,
formatting, Clang Tidy and Cppcheck passed. Target-connected use and
unattended microsecond sweeping need on-device timing and gate measurements,
and an independent cutoff if that guarantee is required. The 1 µs quantum
represents timer deadlines, not verified LINE accuracy. Whole-program MISRA
compliance remains unverified.

The Board A and Board B target applications pass strict
`-std=c89 -pedantic-errors -Werror` builds with a shared C89 boolean type;
the Pico SDK remains C11. The portable fault core passes native sanitizer,
formatting, selected Clang-Tidy and Cppcheck checks. The host and passive
report readers have Python 3.9/3.15 checks. The latest full suite passed 372
tests on each interpreter, plus 100 subtests on 3.15. These checks do not
establish whole-program MISRA compliance or an
actual target rail glitch. Campaign trigger-to-output latency, short PA4
waveform shape, worst-case stack high water and a real target regulator/MCU
outcome remain unmeasured. Same-boot stack painting after the six current-image
COMMIT cases left 1,676 bytes untouched in the 6,372-byte linked reserve;
worst-case RUN stack high water remains unmeasured. The active Board A image publishes `FAD1` diagnostic pages,
separate from the historical `PAD1` passive trial and its offline reader.
The [owned-source MISRA audit](qualification/development-20261212/MISRA_C89_AUDIT.md)
reports 4,569 Board A and 994 Board B diagnostic occurrences in its selected
C89 profiles. These counts include repeated shared-header findings and are
neither a certified compliance result nor 5,563 confirmed defects.

At the final independently verified checkpoint, only 20 journal slots remain.
The archive is verified, but journal rotation requires a copy on an
independent medium before any erase.

## Original cleanup findings

The following table records the state found immediately after the source
move. Its build and import findings have since been fixed. The December 11
release records describe the earlier source tree.

## Findings

| Priority | Finding | Effect |
| --- | --- | --- |
| High | The root build and several module makefiles still name retired paths. The Board A checks also expect a waveform makefile that is absent. | The root build and checks cannot serve as acceptance tests for this layout. |
| High | The [last C89 build](qualification/unified-c89-build.log) recorded 73 compiler diagnostics across 11 platform source files. | Board A has no successful strict C89 build on record. These are compiler messages and some may have a common cause. |
| High | The desktop package moved to a new directory. Twenty-one Python files still contain the old package name, including scripts and tests. | The earlier Python 3.9 and 3.15 pass counts apply only to the old layout. |
| Medium | An isolated strict Clang check of the assertion macro found an extra file-scope semicolon in C89 mode. | The preprocessor drops the assertion but the declaration still fails the strict syntax check. |
| Medium | The Pico project retains multiple historical configuration labels. The Board B rebuild previously differed from the installed image. | A single source directory per board does not establish a single verified release or feature parity. |

## Inventory

| Board | Application entry point | C test source files |
| --- | --- | ---: |
| [WeAct STM32G474CEU6 main controller (Board A)](board-a/) | `board-a/firmware/app/main.c` | 30 |
| [Raspberry Pi Pico 2 W collector](other-dev-boards/pico2/) | `other-dev-boards/pico2/src/main.c` | 1 |
| [WeAct STM32G474CEU6 test instrument (Board B)](other-dev-boards/board-b/) | `other-dev-boards/board-b/firmware/main.c` | 5 |

The inventory counts files matching `tests/test_*.c` in the current tree. It
excludes vendor sources, test drivers and examples from the entry point count.
This file count is separate from the software and physical test results above.

The archive (historical sibling: `hrtim-demotest-v6.1-laboratory/layout-history-2026-12-12`)
preserves the retired application copies, historical reports, original
documentation, the pre-cleanup file hashes and a move list. The legacy demo
directory now contains a location note. Version labels remain in historical
artifacts, filenames and device identifiers.

## Isolated compiler check

The language check used small, standalone translation units with strict
Clang diagnostics. A control case guarded the complete assertion declaration
with a C11 language-version check. The compiler accepted either condition in
C89 mode. It accepted a true assertion and rejected a false one in C11, C17
and C2x modes. The existing assertion macro failed the C89 file-scope test
described above. These checks cover only the compiler and declaration syntax.
