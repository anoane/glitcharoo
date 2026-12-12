# Board A source safety corrections · not installed

12 December 2026. Independent review found three command and campaign-state
defects in the Board A application. The current connected Board A still runs
the previously read-back `bc66e16f...` microsecond development image. These
corrections are in source and the candidate binaries below; they have **not**
been flashed or measured on LINE. The unattended three-board watcher retains
its old-image hash pin and does not use these candidates.

| Source correction | Failure prevented |
| --- | --- |
| Clear `fi_camp_rule_needs_events`, `_event_needs_comp`, and `_event_needs_tim4` when committing each rule | A previous EVENT_MASK campaign could leave an unrelated later rule demanding COMP2/TIM4 and faulting on missing hardware. |
| Compare carrier period and both duty limits against their COMMIT snapshot before a RULE-to-TIM3 action and throughout its active poll | A carrier/limit edit after COMMIT could otherwise change the executed duty waveform while retaining the old plan and log. A mismatch now refuses start or disarms active output. |
| Reject negative or inverted `LIM` arguments before unsigned conversion | `LIM 96 -1` previously expanded the high limit after conversion. The intentional positive `65535` sentinel still works and is clamped by the duty converter. |

The strict-C89, warnings-as-errors [build log](board-a-source-safety-build.log)
covers default, `us-dev`, and optional `shape-dev`. `clang-format` on
`app/main.c` passes. The combined [Board A check](board-a-source-safety-full-check.log)
also passes its platform, fault, control and waveform test and static-analysis
targets. These are source checks, not a physical timing or
target-rail qualification. The existing firmware quality and MISRA deviations
remain; the changes do not constitute MISRA certification.

| Source-only candidate | Bytes | SHA-256 |
| --- | ---: | --- |
| [Default](board-a-default-safety-source-candidate.bin) | 78,096 | `0940dc8ce4c4a14dfc23e1f90f78dc83ba52954294ee24c481013388c88e4d85` |
| [Microsecond development](board-a-us-dev-safety-source-candidate.bin) | 87,032 | `53ab374d5c9c0b25c96e6462429a10996764ad3a0e5e4c389a7ee08edc9c0192` |
| [Shape development](board-a-shape-dev-safety-source-candidate.bin) | 91,112 | `66aa8574229622950723058ee64b7e68fbc83b58a453ca9e78d6c661885069b5` |

These copies were compared to the forced rebuild outputs by SHA-256. A future
physical update must recheck the exact WeAct STM32G474CEU6 identity, flash
journal preservation, output-off state, stack margin, and an independent
capture of the resulting LINE waveform before attaching a target regulator.
The listed binaries are historical source checkpoints. The later
[connected shape-grid candidate](board-a-connected-shape-grid-source-only-manifest.md)
includes these three corrections and has its own current build and review
record; it has not been installed either.
