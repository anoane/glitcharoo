# Passive diagnostics quality and safety plan

12 December 2026 · P1 internal sensor trial passed · No compliance claim

The [bench log](passive/BENCH.md) records the verified Board A installation,
software reset and physical samples from the passive trial. A later
[development run](qualification/development-20261212/) installed the
fault-injection development image. Independent passive measurement review
remains open.

The [passive workspace](passive/README.md) contains the implementation and
reproduction steps. See [phase status and open decisions](passive/REVIEW.md)
and the [MISRA assessment record](passive/ASSESSMENT.md).

## What completion means

The deliverable is a read-only measurement and reporting system. The
[WeAct STM32G474CEU6 main controller (Board A)](board-a/) collects
observations. The desktop software reads recorded data and produces reports.
The [Raspberry Pi Pico 2 W](other-dev-boards/pico2/) and the
[second WeAct instrument (Board B)](other-dev-boards/board-b/) can supply
independent observations during review.
The scope excludes output control, target manipulation and automated fault searches.

Account for every source file in the project inventory. For each file, record
whether it is in the passive product, a development tool, third-party code,
historical material or outside the passive scope. A mixed-purpose module stays
outside the passive product until independent review establishes a read-only
boundary. Count exclusions explicitly. Keep the product's compliance claim
limited to the reviewed C code and configurations.

**100% means all identified requirements have a disposition and supporting
evidence.** An unresolved safety finding, an unassessed applicable guideline
or an unexplained test failure blocks acceptance. Unknown totals stay
unmeasured. Passing a finite test suite cannot establish freedom from defects.

## Baseline

The [source tree review](REVIEW.md) recorded 73 compiler diagnostics across
11 platform files, 21 Python files containing an earlier package name, obsolete
build paths, a strict C89 assertion syntax failure and an unresolved Board B
image mismatch. These counts describe the broader tree. Reconcile each finding
with the passive scope before estimating effort. The December 11 test counts
belong to an older snapshot.

## Work in dependency order

| Phase | Work and review owner | Evidence required to close |
| --- | --- | --- |
| 1. Inventory and isolation | A maintainer records source hashes, dependencies, supported builds, compiler versions and provenance. A second reviewer checks the passive boundary. | Every file classified. No output-control path reachable from the passive product. Record how that was checked. |
| 2. Safety requirements | A hardware reviewer and a software reviewer document startup, reset, disconnect, unavailable inputs, stale data and resource exhaustion. Define acceptable observation limits and error reporting before testing. | Each hazard has an owner, a mitigation, a test and an acceptance criterion. Unverified switch assumptions remain open. |
| 3. Reproducible passive build | A maintainer checks the selected measurement sources and offline reader from a clean directory with no historical demo tree on the search path. Record build options and dependency versions. | Two isolated builds agree or every difference is explained. The desktop reader imports from the intended package on Python 3.9 and 3.15. No development board is required to run offline tests. |
| 4. C portability | The C reviewer assesses owned measurement code under strict C89/C90 and an additional C11 build. Check integer widths, conversions, lifetime, initialization, bounds, alignment, volatile access and shared state. Identify target extensions separately. | Zero unexplained compiler diagnostics. The C89 preprocessor removes the entire optional assertion declaration. The C11 build accepts a true assertion and rejects an intentionally false one. Runtime safety checks work in both builds. |
| 5. MISRA assessment | A compliance reviewer maps each guideline to a tool check, a documented manual procedure or both. Review native, generated and adopted code separately. | Complete enforcement plan, tool evidence, manual review records, deviation records and guideline compliance summary. Apply the decision rules below. |
| 6. Offline verification | The test owner exercises valid, truncated, duplicate, reordered, stale and corrupt records, timestamp rollover, full storage, disconnect and restart. Run diagnostics under sanitizers where supported. | All safety requirements traced to passing tests. No unexplained sanitizer findings. Every omitted test and uncovered safety branch has a recorded disposition. |
| 7. Host quality | The Python reviewer runs Ruff lint and format, Pylint E/F, Bandit, mypy targeting 3.9 and pytest under both interpreters. Compare normalized reports on the same recorded inputs. | Store tool versions, checked file counts, collected, passed, failed and skipped counts, reasons for skips, and the comparison result. Agree numeric tolerances before comparison. |
| 8. Independent measurement review | A reviewer compares passive observations against a calibrated reference, records resolution and uncertainty, and checks startup, loss of input, disconnect and recovery. | Measurements meet predefined tolerances. Absent or stale data is never presented as current. Evidence identifies the exact reviewed software and equipment. |
| 9. Release review | A reviewer independent of the change checks the evidence bundle, outstanding risks and scope statement. | Signed review decision bound to the exact source and artifact hashes. Report the C compliance conclusion separately from measurement accuracy and system safety. |

## MISRA decision rules

Use [MISRA C:2025](https://misra.org.uk/MISRA-C/) with the [published
errata](https://misra.org.uk/misra-c-errata/) and the process in
[MISRA Compliance:2020](https://misra.org.uk/compliance/). Record the edition
and errata date at the start of the assessment. Use the normative text for
the guideline inventory. Document any agreed recategorization before analysis.

- **Mandatory** — zero violations. No deviation is acceptable.
- **Required** — fix violations or obtain justified, reviewed deviations.
  Track deviations separately from clean findings. Aim for zero deviations
  in newly written code.
- **Advisory** — review every finding and record the disposition. The proposed
  project policy requires a written rationale for each exception.
- **Tools** — preserve versions, configurations, analysis coverage and evidence
  that each claimed check works. Record which directives need manual review.
  Formatting and general static analysis alone cannot substantiate the claim.
- **Adopted code** — record version, supplier evidence, identified limitations
  and integration review. Treat unavailable evidence as an open issue.

## Review records and progress

Use one row per requirement or finding with an ID, component, configuration,
owner, severity, expected result, evidence link, reviewer and disposition.
Reopen affected rows after any source, toolchain or configuration change.

| Metric | Calculation | Acceptance |
| --- | --- | --- |
| Inventory coverage | Classified files / all inventoried files | 100% |
| Safety verification | Safety requirements with passing evidence / all safety requirements | 100% |
| MISRA assessment coverage | Guidelines with reviewed dispositions / guidelines in the selected edition | 100% |
| Open safety findings | Unresolved safety findings | 0 |
| Unsupported deviations | Deviations lacking the required justification or review | 0 |
| Host parity | Accepted comparisons / planned comparisons | 100% |

Report numerator and denominator together. If the denominator is zero or
unknown, report “unassessed” until the reviewer establishes applicability.
Do not roll these measures into a single compliance percentage.

## Later read-only features

After the baseline review, add selectable display units, channel labels,
recording metadata, missing-sample indicators, calibration history and export
filters. Document each setting's type, unit, default, valid values and effect
on the report. Preserve original samples, reject ambiguous units and record
the applied settings with each export. Reopen the relevant reviews before
including any new feature in a release.
