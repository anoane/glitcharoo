# Owned firmware C89 and MISRA diagnostic audit

12 December 2026. This is a read-only diagnostic scan of the current source
tree. It is not a MISRA C compliance certificate or a statement that every
reported occurrence is a defect.

## Scope and reproducibility

Cppcheck 2.22.0 with its `misra` addon checked 48 Board A C translation
units and 10 Board B C translation units. Headers were included through
those units. Vendor CMSIS and the Pico SDK were excluded from the reported
counts. The Board B pass also encounters some shared Board A headers, so a
finding in a shared header can appear in both totals. Exactly one
preprocessor configuration per unit was analyzed: Board A's TIM3 development
build and Board B's C89 target-simulator build. The ARM/CMSIS definitions
below let Cppcheck parse the register headers; they do not qualify Cppcheck
as a MISRA tool or cover every conditional build.

From the project root, each pipeline below emits progress on stdout and XML
diagnostics on stderr. `rg` supplies only owned `.c` files. The XML was
counted by each `<error id="misra-c2012-...">` element. The path pattern
suppresses findings inside vendored CMSIS headers, but source-level accesses
to CMSIS registers are still reported.

```sh
rg --files board-a/firmware | rg '\.c$' | rg -v 'vendor/|/tests/|/build/|/simulation/' |
  xargs cppcheck --addon=misra --std=c89 --language=c --enable=all --max-configs=1 \
    --suppress=missingIncludeSystem --suppress=unusedFunction \
    --suppress=unmatchedSuppression --suppress=checkersReport \
    --suppress='*:board-a/firmware/vendor/*' --inline-suppr --xml --xml-version=2 \
    -DSTM32G474xx -D__GNUC__=14 -D__GNUC_MINOR__=3 -D__ARM_ARCH_PROFILE=77 \
    -DUART_ON_BUS -DBAUD=921600u -DFI_CLONE_SYNC_PROFILE -DBOARD_A_FI_US_DEV=1 \
    -I board-a/firmware/include -I board-a/firmware/platform \
    -I board-a/firmware/control -I board-a/firmware/waveform \
    -I board-a/firmware/fault -I board-a/firmware/vendor/cmsis_device_g4/Include \
    -I board-a/firmware/vendor/cmsis_core/CMSIS/Core/Include \
    2> /tmp/glitcharoo_misra_all_a.xml

rg --files other-dev-boards/board-b/firmware | rg '\.c$' |
  rg -v 'vendor/|/tests/|/build/' |
  xargs cppcheck --addon=misra --std=c89 --language=c --enable=all --max-configs=1 \
    --suppress=missingIncludeSystem --suppress=unusedFunction \
    --suppress=unmatchedSuppression --suppress=checkersReport \
    --suppress='*:board-a/firmware/vendor/*' --inline-suppr --xml --xml-version=2 \
    -DSTM32G474xx -D__GNUC__=14 -D__GNUC_MINOR__=3 -D__ARM_ARCH_PROFILE=77 \
    -DFAST_CCM -DBAUD=921600 \
    -I other-dev-boards/board-b/firmware -I board-a/firmware/include \
    -I board-a/firmware/platform -I board-a/firmware/control \
    -I board-a/firmware/waveform -I board-a/firmware/fault \
    -I board-a/firmware/vendor/cmsis_device_g4/Include \
    -I board-a/firmware/vendor/cmsis_core/CMSIS/Core/Include \
    2> /tmp/glitcharoo_misra_all_b.xml
```

At scan time, SHA-256 over sorted `(relative path, NUL, file SHA-256)` pairs
was `8f60ea0bea67acf3ae66dce96e8ec05a335e5a813c2be14a21a3b0b8790607c1`
for the 48 Board A files and
`f14fd7b18d8cda9794752ae576703cd9a0d64fddcbf90c56b66c4c634b1562c1`
for the 10 Board B files. Later source changes require a fresh scan.

## Results

| MISRA C:2012 rule ID | Board A occurrences | Board B occurrences | First triage |
| --- | ---: | ---: | --- |
| 12.1 | 1,359 | 273 | Expression grouping and precedence; inspect arithmetic before mechanical edits. |
| 15.5 | 1,044 | 211 | Multiple function exits; many are fail-closed guards and may need documented deviations. |
| 15.6 | 568 | 64 | Missing braces on control-flow bodies; style remediation with regression tests. |
| 11.4 | 463 | 114 | Pointer/integer conversions, largely register access; review and document hardware deviations. |
| 12.3 | 299 | 139 | Comma operators; inspect loop and expression intent. |
| 14.4 | 218 | 43 | Integer conditions where an explicitly Boolean test is expected. |
| 10.4 | 194 | 14 | Mixed essential arithmetic types; prioritize timing, bounds and voltage calculations. |
| Other rule IDs | 424 | 136 | Includes narrowing, side effects, declarations and pointer conversions. |
| **Total diagnostic occurrences** | **4,569** | **994** | Across 43 Board A and 34 Board B rule IDs. |

The largest single file is Board A `app/main.c` with 1,894 reported
occurrences; Board B `main.c` has 494. The new portable response and adaptive
modules also have unresolved findings. For example, `fi_response_rules.c`
reports 10.6 and 13.3 occurrences in the Boolean evidence proof, and the
TIM3 executor reports register-cast and expression-grouping findings. A
separate pass using its test register stub previously reported 15.6 findings
in the executor; those statements were braced before this full snapshot.

The scan also emitted non-MISRA analysis hints. Cppcheck called two
conditions in `fi_stm32_flash.c` constant and one ADC wait comparison in
`platform/adc.c` unsigned-less-than-zero. A source read found path-dependent
updates to the flash `success` flag and a fixed positive ADC cycle constant;
these hints are not proven defects. The strict C89 target builds use `-Werror`
and have compiled the startup declarations that Cppcheck marked under 17.3.
Those sites still need a recorded per-finding review, not a blanket waiver.

## Remediation order

1. **Check semantics first.** Review 10.x essential-type and 12.x arithmetic
   findings in the safety guards, plan/sweep bounds, timer deadlines, ADC
   conversion, UART admission and journal writes. Add boundary tests before
   changing integer widths or casts. Escalate any demonstrated overflow,
   signed conversion or unsafe branch immediately.
2. **Constrain new code.** Apply braces and explicit Boolean comparisons in
   newly touched modules and make those rules a CI gate. Keep a reviewed
   exception list for MMIO casts, interrupt vectors, and compiler intrinsics.
3. **Record deviations.** For early-return fail-closed guards and unavoidable
   hardware register casts, document the rule, exact source location,
   rationale, failure behavior, tests and reviewer. Do not suppress a whole
   rule family without per-site review.
4. **Reduce legacy findings in bounded groups.** Work through Board A
   `app/main.c`, Board B `main.c`, and acquisition/timing modules by function,
   forcing strict C89/C11 builds and relevant physical regressions after each
   linked change. Re-run the same profile to track occurrence deltas.
5. **Establish a compliance case.** Define the applicable MISRA edition and
   amendment, cover every conditional build and compiler extension, review
   all diagnostics and deviations, and add independent toolchain and hardware
   evidence. Current C89 compilation and selected Cppcheck passes are
   insufficient for a full MISRA claim.

The current independently installed Board A and Board B images are verified
targetless baselines. This audit changed neither source nor hardware.
