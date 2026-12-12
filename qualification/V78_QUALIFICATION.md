# Board A V7.8 qualification — 2026-12-11

## Scope and identities

V7.8 was exercised on the V4.3 Board A with all four switches reported right.
Board A had its separate USB charger and was programmed through the identified
ST-LINK V2 (USB `0483:3748`, serial `000000000001`). The identified Pico 2
(USB `2e8a:000a`, serial `B182FB16D12053F4`) carried the development bridge.
Board B supplied PWM-IN and SENSE stimulus and independently measured LINE.
The unrelated ESP32-S3 was not accessed. There was no target MCU, regulator,
target rail probe, or PA4 target lead in these runs.

The Board A [release image](../releases/v7.8/board-a-v7.8.bin) is 52,872 bytes,
SHA-256 `79b1adaf996323972bace94b32a9b832e8508b4b62263682e997b272ae6fad31`.
The [exact independent ST-LINK code readback](results/v78-board-a-image-readback-exact.bin)
matches byte for byte. Flash programming erased code pages only; the journal
region `0x08070000`–`0x0807ffff` was retained. The
[Pico 2 measurement UF2](../releases/v7.8/pico2-v7.8-measure.uf2) has SHA-256
`10c764df5e54970ce0dff011371c3bbc9f490d8bc04d1ad50185734adc7b75c9`.
It is a development instrument, not part of Board A's on-device sweep decision.

## Physical V7.8 results

| Check | Result | Evidence |
| --- | --- | --- |
| Board A sweep, condition found | Two candidates were configured; the first −400 HRTIM-count train completed, SENSE read 1001 mV inside the inclusive 900–1100 mV range, and Board A stopped after one attempt. | [Run](results/v78-sweep-found-physical.json) |
| Board A sweep, condition exhausted | The 1200–1300 mV condition was not met. Board A completed −400 and +400 count trains, reading 999 and 1001 mV, then ended after two attempts. | [Run](results/v78-sweep-exhausted-physical.json) |
| Sweep journal | Independent ST-LINK readback found 824 sequential CRC-valid records after the sweeps. All 788 V7.7 records were byte-identical. | [Raw flash](results/v78-board-a-journal-final.bin), [decoder report](results/v78-board-a-journal-verified.json) |
| +400 count train | Requested +73.529 ns high-time change; Board B measured +73.580 ns relative to the calibrated sync baseline. Each 100 ms capture had about 67,500 periods, with zero missing/extra edges, gaps or overflows. | [Capture](results/v78-train-edge-up-probe.json) |
| −400 count train | Requested −73.529 ns; Board B measured −73.884 ns on the same basis, with no missing/extra edges, gaps or overflows. | [Capture](results/v78-train-edge-down-probe.json) |
| Final journal and output state | The independent 64 KB archive has 834 sequential CRC-valid records, preserves all first 824 records, and has 1,214 free slots. Board A read back `armed=0,out=0,dac_on=0,flt=0,pa9=1,pa10=1`; Board B read back `out=Z`, source lease inactive. | [Archive](results/v78-board-a-journal-qualified-final.bin), [verification](results/v78-board-a-journal-qualified-verified.json), [safe readback](results/v78-final-safe-readback.json) |

Board B's high-resolution timer quantum is 5.88 ns per captured edge.
The picosecond figures above are averages over many edges, with the V7.5
[sync calibration](results/v75-b-sync-phase-probe.json) subtracted. They do
not imply a single-edge timing accuracy of a few picoseconds.

The V7.8 firmware prevalidates up to six unique sweep axes and 64 candidates,
reserves worst-case journal capacity before output, and samples Board A SENSE
after each completed train. A capture, guard, sensor, journal, or train failure
ends the sweep. `STOP` or cancel disarms. The output window scheduler has 1 ms
resolution; HRTIM follows individual stable PWM-IN edges. Interrupted sweeps
do not resume automatically after reset.

## Historical checks before the source reorganization

The December 11 snapshot of the [Board A source](../board-a/firmware/README.md) was rebuilt
from this project and produced the exact same SHA-256 as both the release
image and ST-LINK readback. The Pico 2 source was also rebuilt from this
project and produced the exact same UF2 SHA-256 as the release artifact.
Both ARM builds used `-Wall -Wextra -Werror`; the
[Pico ARM build log](pico-arm-build.log) is retained.
The portable fault core's `make quality` passed 17 C89 host binaries with
ASan/UBSan, ARM C89 compilation, clang-format, selected clang-tidy and
Cppcheck. The [quality log](core-quality.log) is retained. The V7.8 Pico
bridge's native test passed 38 scenario groups and 5,000 malformed chunks
under ASan/UBSan. The packaged host tests passed 178 cases on Python 3.9.25
and 178 cases plus 97 subtests on Python 3.15.3. The
[release verifier](verify_release.py) independently checks image hashes,
every journal record's magic, version, sequence and CRC, archive prefix
preservation, physical report summaries and final passive state; it passed
under both Python versions.

These are scoped quality gates. The Board A runtime is GNU C11, not C89, and
there is no full MISRA-C compliance assessment. The V7.8 physical runs prove
the measured digital LINE timing and on-board SENSE decision on this fixture.
They do not prove a voltage disturbance on an attached target rail, target
outcome detection, external PA4 accuracy, PMBus transactions, or direct USB
runtime control.
