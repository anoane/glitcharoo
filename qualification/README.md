# Qualification evidence

The latest independently verified Board A checkpoint has 2,028 CRC-valid
journal records and 20 free slots. Its matching double ST-LINK readback,
validation, archive, and targetless physical checks are in the
[December 12 development record](development-20261212/). The 16-step
high-only and response-rule runs passed. The offset/predicate run produced
the expected physical results and safe cleanup, but its raw JSON reports
`passed:false` because its runner used the wrong enum in a postcheck; the
[offline regression](development-20261212/regression-new-features.json)
revalidates it and passes identically on Python 3.9 and 3.15. The
[retention procedure](JOURNAL_ARCHIVE.md)
requires an independent medium before journal rotation. The records below
remain historical V7.8 evidence.

The successful build and hardware records below predate the reorganization. The [December 12 C89 build log](unified-c89-build.log) records a failed build. See the [current review](../REVIEW.md).

The [qualification report](V78_QUALIFICATION.md) is the human-readable
summary. `results/` contains copies of the original physical JSON records,
the exact ST-LINK code readback, and the 64 KB flash archives. The JSON files
retain their original absolute archive paths as provenance; the
[portable release verifier](verify_release.py) reads the copies in this folder.

The acquisition and flashing scripts remain in the original
`unattended-2026-12-10` (historical sibling: `unattended-2026-12-10`) run directory,
including `run_v78_sweep_qual.py`, `run_v78_train_edge_probe.py`,
`run_v78_final_safe.py`, `stage_v78_measure_pico.py`, and the two journal
decoders. They were not executed during the project move. Their original
results and script context are preserved there; this folder is the canonical
V7.8 source, release and evidence package.

The logs here record fresh offline checks after the move: Board A and Pico 2
ARM builds, portable C quality, and Board B fixture build/tests. The rebuilt
Board A binary and Pico 2 UF2 matched the release artifacts exactly. The
rebuilt Board B development app differed from the earlier reported installed
Board B image, so it is not included in the release folder.
