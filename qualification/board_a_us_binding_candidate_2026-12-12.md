# Board A RULE→TIM3 source candidate, 2026-12-12

This manifest pins the candidate used for independent review and targetless
physical qualification. The US feature-on image was installed
on the exact ST-LINK-identified Board A and matched an independent full-flash
readback, then was replaced by the reviewed
[offset-admission image](development-20261212/board-a-rule-tim3-offset-admission-candidate.json).
The feature-off image remains a build comparison artifact. The
previous installed Board A guard baseline had SHA-256 prefix `b78fca1f` at
the start of this change; these are different artifacts. The install and
journal verification are in the [development record](development-20261212/board-a-rule-tim3-campaign-readback-verification.json).

| Artifact | SHA-256 | Bytes |
| --- | --- | ---: |
| `board-a/firmware/build/board-a.bin` (US feature off) | `56bca8ef7a9f6b819000a1f5d59054f40da5e7a6487019a8b0eab6747c8484ca` | 78064 |
| `board-a/firmware/build/board-a-us-dev.bin` (US feature on) | `285d7f17a10738c412f116be83936125eaad34d9ef5c1adaad1200839a476523` | 86844 |

Both were built from the same source tree with GNU Arm 14.3.1, strict C89
(`-std=c89 -pedantic-errors -Wall -Wextra -Werror`), and the `us-dev` image
alone defined `BOARD_A_FI_US_DEV=1`. The clean command was:

```text
make -B -C board-a/firmware CROSS_COMPILE=/Users/anon/Desktop/SideProjects/glitcharoo/unattended-2026-12-10/build-check/arm-gnu-toolchain-14.3.rel1-darwin-arm64-arm-none-eabi/bin/arm-none-eabi- all us-dev check
```

Result: pass. This includes host ASan/UBSan tests, ARM syntax/object checks,
clang-format, clang-tidy, cppcheck, C89/C11 compile compatibility checks, and
platform/control/waveform suites. Focused
`readability-braces-around-statements` on `fi_us_campaign.c` passed. The
native mocked TIM3 register test covers RULE sample ID, same-tick and 50 µs
rollover starts, expired handoff, two-tick lag, cancellation, exact event
count, and safe-off. RAM capacity regression verifies the minimal 33-record
configuration admits 46 attempts and rejects 47. See
`board-a/firmware/fault/FI_US_CAMPAIGN.md` for exact UART contract and limits.

Important review boundaries:

- The feature is one-point bounded RULE→TIM3 PWM duty on LINE. It does not
  provide an electrical edge timestamp or calibrated rail voltage.
- The 250 µs DWT handoff is a software RULE match→TIM3 age bound. A 1 ms RULE
  sample and an independent external SENSE response rule are required.
- US campaigns use only the 128-slot volatile RAM journal. Flash commit is
  rejected. The generic `fi_campaign` backend abort detail changes a shared
  source file also used by Board B; the resulting Board B image would need
  its own review before any reflash.
- Native checks cannot prove the physical LINE waveform, PA9 gate level, or
  Board B/Pico 2 observed response. Those need targetless bench measurements
  against this exact `board-a-us-dev.bin` hash before any production claim.
