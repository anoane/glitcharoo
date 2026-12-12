# Pico 2 W optional shape bridge: source-only candidate

Historical first-shape checkpoint. The later
[16-field shape-grid UF2](pico2-shape-grid-source-candidate.md) supersedes this
candidate; the byte-identical default-OFF observation below applies only to
this older source revision.

The [UF2](pico2-shape-source-candidate.uf2) is a reviewable RP2350 build of
`other-dev-boards/pico2` with `PICO_V61_A_PROFILE=weact-fi-dev-dual` and
`PICO_WEACT_FI_SHAPE_DEV=ON`. It adds typed Board A `FI_CAMP_SHAPE_*` requests.
It was **not flashed** or exercised on hardware. The Pico USB port is owned by
the physical watcher.

| Check | Result |
|---|---|
| Candidate UF2 | 296,448 bytes; SHA-256 `ec796f1d6add1329a926141bbbf76de70aaffef473fbf22b0c932f8dbb9e6a9b` |
| Copy integrity | Byte-for-byte equal to `/tmp/pico-shape-check-20261212/pico_weact_stm32g474ceu6_fi_dev_dual.uf2` (`cmp` exit 0) |
| Installed default image | [Pinned UF2](pico2-us-campaign-bridge-candidate.uf2) remains SHA-256 `f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3`; a clean default-OFF rebuild matched it byte for byte |
| Native bridge | 54 scenario groups and 5,000 malformed chunks passed with Clang AddressSanitizer and UndefinedBehaviorSanitizer |
| Static artifact validation | ARM ELF, RP2350 UF2 family IDs, and equal UF2/binary payload; `physical_validation=false` |

Build evidence: [full clean build log](pico2-shape-source-build.log),
[native test log](pico2-shape-source-native.log), and
[artifact validation JSON](pico2-shape-source-validation.json).

The build used Pico SDK 2.3.1, TinyUSB from the pinned SDK checkout, Arm GNU
14.3.1, `PICO_BOARD=pico2`, and `CMAKE_BUILD_TYPE=Release`. The build directory
was `/tmp/pico-shape-check-20261212`; the log records a full `--clean-first`
compilation. The opt-in CMake option is rejected for profiles other than
`weact-fi-dev-dual`. The UART grammar and safety gates are documented in
[Pico protocol](../../other-dev-boards/pico2/PROTOCOL.md#optional-shaped-microsecond-campaign-bridge).
