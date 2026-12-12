# Low latency checkpoint quality

12 December 2026. The installed images are the [132,100-byte Board A C89
binary](board-a-low-latency-gated.bin) (SHA-256
`36b8c40be48e93c8395d9084972b00fe854f4e24c201e134e515505735c38e28`)
and the [319,488-byte shape-enabled Pico 2 UF2](pico2-shape-on-observer.uf2)
(SHA-256
`705d7ecb7ae84e5f2e88acc895cc1fba0bf23d6d91ad56418d878e0c1ada4bd4`).

| Check | Result |
|---|---|
| Board A Arm GNU C89 `live-port` build | Pass; rebuilt binary hash equals installed artifact |
| Board A `make check` | Pass: native sanitizer tests, C89/C11 compatibility checks, Clang Format, Clang Tidy, Cppcheck, control and waveform tests |
| Pico 2 shape-enabled Arm build and UF2/BIN/ELF static verification | Pass; `PICO_WEACT_FI_SHAPE_DEV=ON`; 94,440 bytes main SRAM before heap limit |
| Pico observer C89 native sanitizer test and Clang Format | Pass, including maximum sample count and dense transition-index truncation |
| Pico development bridge native sanitizer suite | 54 scenario groups passed; 5,000 malformed chunks checked |
| Ruff lint / format for the two new Python runners | Pass / 2 files already formatted |
| Pylint E/F, Bandit, mypy targeting Python 3.9 for the runners | Pass / pass / 2 files pass |
| Root Python 3.9 pytest (`PYTHONPATH=.:passive`) | 501 passed |
| Root Python 3.15 pytest (`PYTHONPATH=.:passive`) | 501 passed, 100 subtests passed |
| Physical no-output timing preview under Python 3.9 / 3.15 | Pass / pass; two-step and 32-step maximum COMMIT, PMBus dry run, safe status, unchanged journal |
| Physical maximum input snapshots under Python 3.9 / 3.15 | Pass / pass; full 150 and 75 MHz buffers completed with zero DMA/FIFO errors |
| Python 3.9 / 3.15 physical semantic fingerprints | Identical after excluding host round-trip clocks, wall timestamps, boot counters and other run-dependent diagnostics; timing `55f90257...`, snapshot `10238bc4...` |
| Physical shape-grid RAM COMMIT | Pass; four candidates, output off |
| Final 512 KiB ST-LINK readback | Byte identical to postflash image; 2,028 journal records preserved |
| Board B read-only open through Pico | Timed out after 2.5 s; active dual-board timing tests remain unavailable |

The C source follows the strict C89 build and static-analysis gates above.
There is no guideline-by-guideline MISRA C compliance assessment. The input
snapshots verify digital DMA capture and buffer accounting. They do not
calibrate the 150/75 MHz sample grids or measure active trigger-to-LINE delay;
Pico GP10 currently reads low while Board A reports PA9 high.

The timing fingerprint includes the two plan names, step/period counts,
preparation cycles and converted durations, plus final safe, flash and PMBus
statuses. The snapshot fingerprint includes both capture rates, durations,
word counts, completed summaries, first/last raw words, first edge pages,
gate-readback mismatch and final safe/flash statuses. Both projections use
sorted compact JSON before SHA-256.
