# Pico 2 W optional shape-grid bridge

The [RP2350 UF2](pico2-shape-grid-source-candidate.uf2) was built from the
current Pico source with `PICO_V61_A_PROFILE=weact-fi-dev-dual` and
`PICO_WEACT_FI_SHAPE_DEV=ON`. It adds typed Board A staging/readback for all
16 shape-sweep fields, active and dormant anchors, exact grid readback, and
commit/run gates. This file records the earlier source build; the exact UF2
was subsequently flashed and `picotool` verified on RP2350 A2 chip ID
`0xb182fb16d12053f4`. It passed six [no-output COMMIT cases](shape-grid-commit-regression-py39.json).
No Board A LINE or target-rail waveform was qualified because Board B remained
silent on UART.

| Check | Result |
|---|---|
| Optional UF2 | 303,616 bytes, SHA-256 `0a1c23f3e71304ab34b78b0ad20fcedbbbb32d463d3141dac58dd995fd52c5f1` |
| Copy integrity | Archived UF2 byte-identical to clean SDK build (`cmp` exit 0) |
| Static artifact validation | ARM ELF, RP2350 UF2 family IDs, equal UF2/binary payload, `physical_validation=false` |
| Native bridge | 54 scenario groups and 5,000 malformed chunks under Clang AddressSanitizer and UndefinedBehaviorSanitizer |
| Default-OFF native bridge | 50 scenario groups and 5,000 malformed chunks under the same sanitizers, including rule kinds 16 and 17 |
| Host planner and log validator | 30 focused tests on both Python 3.9 and 3.15; Ruff lint/format, Pylint E/F, Bandit, mypy(3.9) pass; 3.9/3.15 preview SHA-256 identical `dc5f18877d277a5da3332126b513a71b9fc0383808d150a9e5f5c42f9a00c693` |

The clean optional and default-OFF builds used the same Pico SDK 2.3.1,
Arm GNU 14.3.1, `PICO_BOARD=pico2`, Release profile and current source. Their
target C compile definitions differ only by
`PICO_WEACT_FI_SHAPE_DEV_CONNECTED_A=1`. The clean default-OFF rebuild has
SHA-256 `6244b6dbd407b1f6cd252281961fc411ec1ac193bbfb199572b0c92278dcaac3`
and [is archived](pico2-shape-grid-default-off-rebuild.uf2). It differs from
the **historical installed** default image `f278c404...`; the `cmp` first
difference was byte 1,097. The current source also accepts PWM duty
trigger-rule kinds 16 and 17 in the default development profile under
`PICO_WEACT_FI_DEV_CONNECTED_A`, so the historical image is no longer a
byte-identity baseline for current default source. The optional shape command
strings `FI_CAMP_SHAPE_AXIS`, `FI_CAMP_SHAPE_GRID?`, and
`FI_CAMP_SHAPE_DORMANT_ANCHOR` are present in the shape-ON binary and absent
from the default-OFF binary. The shape-grid code itself is under the separate
optional definition. This evidence does not establish a byte-identical
replacement for the installed image.

The [manifest](pico2-shape-grid-source-candidate.json) records source and
artifact hashes and exact build commands. Other evidence: [optional clean
build](pico2-shape-grid-source-build.log), [default-OFF clean
build](pico2-shape-grid-default-build.log), [optional native sanitizer
test](pico2-shape-grid-source-native.log), [default-OFF native sanitizer
test](pico2-shape-grid-default-off-native.log), [optional static
validation](pico2-shape-grid-source-validation.json), and [default-OFF static
validation](pico2-shape-grid-default-off-validation.json).

Homebrew clang-format 23.1.1 completed on the edited ranges of `bridge.c`
and `bridge.h`. It did not complete on the full 5,287-line `test_bridge.c`
within 30 seconds; even a 45-line `--lines=1380:1425` request remained
running past 10 seconds, and those processes were stopped. The new native
tests use the surrounding C style and compile with `-Wall -Wextra -Werror`
plus sanitizers. A full clang-format result for that test file is pending.
An independent Apple clang-format 21.0.0 `--dry-run --Werror` check of the
same full file also timed out after 60 seconds (exit 124, empty
[captured output](quality-final-apple-clang-format-test-bridge.log)).
Apple clang-format 21.0.0 also timed out on the full file in an independent
15-second check.

The exact stalled checks were `clang-format --dry-run --Werror
other-dev-boards/pico2/tests/test_bridge.c` (stopped after more than 30 s)
and `clang-format --lines=1380:1425 --output-replacements-xml
other-dev-boards/pico2/tests/test_bridge.c` (stopped after more than 10 s).

The [Pico protocol](../../other-dev-boards/pico2/PROTOCOL.md#optional-shaped-microsecond-campaign-bridge)
describes the typed commands and guards. The [host shape planner](../../board_a_host/docs/shape_campaign.md)
describes the exact journal schema and saved-log validator. No measured LINE
timing, target rail voltage, or Board B response is claimed by this artifact.
