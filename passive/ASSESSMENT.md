# WeAct STM32G474CEU6 · C assessment record

Assessment opened 12 December 2026. **MISRA C:2025 compliance is unassessed.**
The project contains no normative 2025 guideline inventory or approved
enforcement matrix. The following records cover the initial review of the
owned C collector and sensor adapter. They cannot establish compliance of a linked firmware
image, the Python reader or the historical project.

## Basis and open evidence

The selected edition is [MISRA C:2025](https://misra.org.uk/MISRA-C/)
with the [published errata](https://misra.org.uk/misra-c-errata/) checked
on 12 December 2026. The 2025 entries seen concern 9.3, 11.4, 21.23 and
Appendices C and J. This is the retrieval date. The page gave no individual
revision date for these corrections. The process reference is
[MISRA Compliance:2020](https://misra.org.uk/compliance/). No
recategorization or deviation has been approved. No assessment denominator
is inferred from tool check names.

| ID | Component and configuration | Review performed and evidence | Disposition |
| --- | --- | --- | --- |
| C01 | [Owned C](board-a/observation.c) and [header](board-a/observation.h), C89 and C11 | 8-bit bytes and 32-bit unsigned integers required at preprocessing. Endian encoding is bytewise. Masked conversions never store a value above 255. Shifts are unsigned and smaller than 32. The tick subtraction intentionally wraps once. | Maintainer review complete, independent check pending |
| C02 | Collector storage | Only one caller-owned record. Begin resets count, length, tick and every byte. A nonzero length is published after sealing. A valid owner calls begin before first use and does not change the fields or read during collection. Null pointers return empty. | Explicit caller assumptions, integration review pending |
| C03 | Array bounds and lifetime | A sample begins at 12 + 8 × index, index at most 63. Its last byte is at most 523. The CRC ends at most at byte 527 of 528. Internal indexing depends on the checked count. No allocation, unaligned cast, recursion, saved caller pointer or mutable global. | [C tests](tests/collector_test.c) cover capacity, overflow attempts and invalid counts |
| C04 | Concurrency and hardware | The portable collector has no volatile objects or peripheral access. The [adapter](board-a/internal_temperature.c) has one owner and fixed volatile register and publication symbols. Length is invalidated first and published last. No DMA or interrupt-based sampling. | [Hardware readback passed](BENCH.md), independent review pending |
| C05 | Compiler and analysis | The [verifier](verify.py) records strict flags, complete assertion guards, Clang checks, Cppcheck, native ASan and UBSan, object symbols and branch coverage in [checks.json](evidence/checks.json). A deliberately false size assertion must compile away in C89 and fail specifically in C11. | Offline evidence only, no MC/DC claim |
| C06 | Adopted and generated code | No generated C or third-party source is linked. The compiler supplies limits.h and stddef.h. The two compiler distributions and Python runtimes are recorded in checks.json. CMSIS and SDK copies are excluded by staging. | Supplier evidence and target integration review remain open |
| C07 | Supplemental diagnostics | A Cppcheck 2.22.0 add-on probe generated the expected 2012 rule 14.4 diagnostic. The [raw findings](evidence/checks.json) include both the single-file and consumer runs. | The probe checks one diagnostic, without establishing 2025 coverage |
| C08 | Arm runtime and tools | Both product objects ran with the [test consumer](tests/collector_test.c) in Unicorn 2.1.4. The [runner](tests/run_m4.py) checks the return status, stack and instruction limit. The verifier compares all six recordings bytewise. Arm GCC analysis ran at `-O0 -fanalyzer` in both language modes. | Emulator and consumer are development tools. Neither represents deployed firmware. Independent tool qualification and hardware validation remain open. |
| C09 | Target integration | The [linker layout](board-a/internal_temperature.ld) constrains application code to 2 KiB and rejects static runtime data. The [idle loop](board-a/idle.S) is separately assembled. Its two instructions do not enter processor sleep. | Manual assembly, linker and startup review pending |

### Findings from the supplementary 2012 check

- A diagnostic at CRC initialization disappeared after making the 32-bit
  unsigned initializer explicit. The corresponding header check remains.
- Three 8.7 findings occur when analyzing the library alone. Each public
  function is used by a separate consumer translation unit. All three
  findings disappear when the test consumer is included. Retain external
  linkage for this interface and recheck actual target callers at integration.
- In the linked diagnostic source pair, the two 8.7 findings concern the
  reset and fault handlers. Both are referenced by the vector table in the
  linker script and must have external linkage. The sensor simulation
  exercises both entries. Retain the findings for independent review.
- With that consumer, two 21.6 and one 21.8 findings remain in
  [collector_test.c](tests/collector_test.c). These concern host test
  diagnostics, binary fixture output and process termination on failure.
  The harness is excluded from product objects. The verifier checks the
  expected diagnostic IDs and scope. No product deviation is granted.

## Compliance review still required

1. Obtain the controlled normative text and record its edition, file
   identity and errata baseline. A compliance reviewer must enumerate each
   directive and rule, assign its category and determine applicability.
2. For each identifier record scope, configuration, owner, enforcement method,
   tool version and options, positive and negative controls, limitations,
   manual procedure and reviewer. Check every variant and every adopted
   dependency. Reopen affected entries after changes.
3. For each finding retain source hash, location, severity, technical
   analysis, resolution, evidence and reviewer. Mandatory violations must be
   fixed. Required exceptions need an approved deviation. Record written
   reasons for every advisory exception. Document the risk, compensating
   checks, expiration and approval for each permitted deviation.
4. Reconcile all guideline rows to the normative inventory and sign the
   compliance summary separately from measurement and system safety.
   The current deviation register is empty. The number of unresolved 2025
   findings and the coverage denominator remain unknown.
