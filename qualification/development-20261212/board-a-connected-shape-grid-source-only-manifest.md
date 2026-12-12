# Board A connected shape grid, source-only qualification record

Date: 2026-12-12. No firmware in this record was flashed or physically run.
After this source checkpoint, the exact C89 image was flashed to the identified
Board A, verified by [full readback](board-a-shape-grid-final-validation.json),
and exercised in six [no-output COMMIT cases](shape-grid-commit-regression-py39.json).
No LINE waveform or target rail was qualified.
The compiled optional image is `shape-dev`; default and `us-dev` builds remain
separate. The build toolchain was Arm GNU Toolchain 14.3.rel1 for Darwin arm64.
The final `app/main.c` SHA-256 is
`f6530865d3f80be1809c601739fda56ee26a2ac1f6d4a14c0410ab6cb67cbdd6`;
`fi_shape_sweep.c` is
`6afe5b8d654c7924ac78a43167862b56dbea33e38aa6c8cd3473b027c4e82e49`.

| Image | Standard | SHA-256 |
| --- | --- | --- |
| `board-a.bin` | C89 | `57dbf95ca810eb796413911a8c95067c6751ed35d6f90b40a58e3f2c09fc663d` |
| `board-a-us-dev.bin` | C89 | `38ab9bbe77586a47d58a1ba28b83854d6e57ec764f364046d10bb4cf38e1d3af` |
| `board-a-connected-shape-grid-c89-source-only.bin` | C89 | `3cc327a2ef62e964bd0477721fc3c5caabd102572b262ee59033cde61a484aa6` |
| `board-a-connected-shape-grid-c11-source-only.bin` | C11 | `3019fd407fe6621101430fed697875c139dc4a5eb3df91b6db9e005f1c47097b` |

`board-a-connected-shape-grid-c89-build.log` records a forced full rebuild of
default, `us-dev`, and `shape-dev`. `board-a-connected-shape-grid-c11-build.log`
records a forced full `shape-dev` C11 compile and link with the same warnings
as errors. `board-a-connected-shape-grid-c89-final-rebuild.log` records the
restored C89 build; its binary matches the saved C89 SHA-256. The saved map
files accompany both optional binaries.

`board-a-connected-shape-grid-check.log` records `make -C board-a/firmware
check` passing: native ASan/UBSan tests, strict C89 and C11 Arm fault-module
objects, Clang Format, Clang Tidy, Cppcheck, platform, control, and waveform
checks. The progress-hook test confirms a valid grid visits each candidate
and an invalid candidate stops the callback at the rejected index.

The C89 link map places `_enoinit` at `0x2001671c` and SRAM stack top at
`0x20018000`, leaving 6,372 bytes. The linker requires at least 6,144 bytes.
The saved Arm GCC `-fstack-usage` files were regenerated after the final
source edit, using the image's C89 target flags plus `-fstack-usage -c`.
The `main.su` record names `fi_camp_commit` at current source line 2003.
They report the largest visible foreground
admission path as 192 (`main`) + 432 (`connected_campaign_command`) + 648
(`fi_camp_commit`, including inlined grid prepare) + 912
(`fi_shape_sweep_init_progress`) + 480 (`fi_shape_sweep_get`) + 776
(`fi_shape_compile`) + 344 (`fi_us_schedule_prepare`) = 3,784 bytes.
This sum is a static estimate and excludes interrupt frames; physical stack
high-water and per-candidate timing under the 50 ms IWDG remain unmeasured.
The grid COMMIT feeds IWDG only at bounded candidate boundaries while output
is off. A stalled candidate stops the feed.

The exact UART and journal schema is documented in
`board-a/firmware/fault/CONNECTED_SHAPE_GRID.md`. Physical output timing,
trigger-to-LINE delay, Pico/Board B readback, and target behavior are pending.
