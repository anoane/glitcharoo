# Board B strict C89 migration · source-only checkpoint

12 December 2026. **No C89 migration image in this record has been flashed.**
Board B still runs the previously installed UART-CRLF application, 79,208
bytes, SHA-256
`a7e46f3be8bef9d2933e1f22393f67e53ae1b289fa256d1e833c8a7b3fac6c85`.
Board A still runs its independently verified TIM3 development application,
81,652 bytes, SHA-256
`e220b7866693f410ddd21951734fc764324317017474a63e57f1a425b75ae996`.

The initial [all-source C89 audit](board-b-c89-audit-all-compat.log), with
CMSIS `inline` compatibility flags, found 112 diagnostics across the owned
Board B runtime and shared waveform core. Eighty-nine were repeated `_Bool`
uses from the interfaces; the remainder concerned C99 declarations, loops,
two designated initializers, one compound literal and one `//` comment.
The [post-edit audit](board-b-c89-audit-after-edits.log) found zero C89 syntax
errors across 21 translation units. The target [full C89 build](board-b-c89-full-build.log)
linked the complete Board B runtime with
`-std=c89 -pedantic-errors -Werror -Wdeclaration-after-statement`. A persistent
`make check-c89` gate now links the same source with those flags.

The single owned [compatibility header](../../board-a/firmware/include/compat_bool.h)
defines `unsigned char bool` for strict C89 and includes `<stdbool.h>` for
C99/C11. Board A control headers, shared `lab.h`, and Board B `acquisition.h`
all include it. C89 translation units therefore see one public `bool` type;
the former Board A cross-unit `_Bool`/unsigned-char declaration mismatch is
removed. C11 keeps `_Bool` and checks its one-byte width at compile time.
The C89 fallback preserves one-byte flag layout. The legacy `lab.c` waveform
core, Board B `main.c`, and Board B `startup.c` now use C89 declaration and
initializer syntax. The vector table uses explicit entries and checks that
`USART3_IRQn == 39` at compile time. Both C89 and C11 images retain nonzero
vectors at the same positions, including USART3 at vector 55.

| Source-only artifact | Size | SHA-256 |
| --- | ---: | --- |
| [Board B C89 app](board-b-c89-source-only-candidate.bin) | 80,584 B | `171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310` |
| [Board B C11 app](board-b-c89-migration-c11-source-only-candidate.bin) | 79,208 B | `ec36fd6c9d8f3e14d0e1a5023746fda1b4a1deaf6236698b6d300731f27668ce` |
| [Board A C89 default](board-a-unified-c89-source-only-default.bin) | 77,732 B | `d26de705f8d82aac9e95adeccf2f76cf5bbadab80549912e0f8882db4711c941` |
| [Board A C89 TIM3](board-a-unified-c89-source-only-us-dev.bin) | 81,668 B | `63c12dea7694c79e8455e77ce4e7602578531c4e0d3aa8b1e7a4ca5e6a328599` |

The [source and artifact manifest](unified-c89-source-only-manifest.json)
pins all four BINs with their ELF/MAP files and 155 owned source files. The
[exact-image install wrapper](install_board_b_c89.py) accepts no image or
port override. It was validated offline against the pinned C89 image; it has
not been run against hardware. The earlier Board A `20eb9bb...` and
`9877a59b...` copies were made before a concurrent `fi_plan.c` update and
are superseded by the hashes above.

The [Board B final dual-build check](board-b-unified-bool-final-build-check.log)
passed C11 and C89 target builds, Clang Tidy, Cppcheck/MISRA addon for the
target-emulator core, C11 native ASan/UBSan tests and C89-compiled acquisition,
DAC playlist and waveform code linked against the same C11 test oracles. The
[C89/C11 ABI check](board-b-c89-migration-abi-check.log) passed 363
acquisition assertions in each build, both DAC playlist tests, the
678,079-assertion waveform suite, policy and target-simulator suites. The
[Board A final check](board-a-unified-bool-final-build-check.log) passed strict
C89 default/TIM3 ARM builds and its full native/static gate. Touching only
`compat_bool.h` then running incremental Make rebuilt both [Board A
images](board-a-unified-bool-incremental-rebuild.log) and both [Board B ARM
images](board-b-unified-bool-incremental-rebuild.log); all four BIN hashes
remained identical. The Makefiles now list the shared bool and lab headers as
explicit ARM link prerequisites. An independent strict GCC 14.3 C89 syntax
pass also covered all 21 Board B/shared runtime translation units.

The [native ABI probe](../../other-dev-boards/board-b/firmware/tests/test_bool_abi.c)
produced byte-identical [C89](board-b-bool-abi-c89.txt) and
[C11](board-b-bool-abi-c11.txt) output (SHA-256
`388871dc611e329f9eadd7cbb373bf2eea4855c66819e3a7f99d22de7fd83e4f`):
`bool` is one byte; `lab_table` is
196 bytes with 4-byte alignment and offsets 128/192 for `written`/`length`;
`lab_gate` is 36 bytes with offsets 8/12 for `armed`/`deadline`;
`wave_bank`, `playback_segment`, `playback_program`, and `playback_state` are
204, 36, 1,120, and 24 bytes. Zero-filled sample structures with canonical
true/false fields had the same FNV32 byte fingerprint `884440557`. The
[ARM layout assertions](../../other-dev-boards/board-b/firmware/tests/test_bool_abi_target.c)
passed under both strict C89 and C11, including size, alignment and field
offsets. A source audit of `lab.c`, Board B `playback.c`, and `acquisition.c`
found boolean field writes use explicit `true`/`false`, zero initialization,
or C logical/comparison results (which are 0 or 1). No audited field write
relies on `_Bool` normalizing an arbitrary nonzero integer to 1. This is a
finite source and test check, not a proof over all future assignments.

The current Board A source images differ from the installed images by 16
bytes, and the Board B C11 source image differs from its installed predecessor
despite retaining the same byte length. Source changes include the unified
boolean header and current adaptive fault-injection work; image-size deltas
alone do not establish behavior. All four source images remain
**uninstalled**. The Board B C89 application is resident-loader valid: 80,584
bytes, application length 80,576, marker `0x32545354`, and stored/computed
CRC-32 `0x27e65fb9`. Native and target ABI probes confirm only the audited
boolean structures and test values; this is not physical equivalence. Board
A and B targetless electrical qualification, full owned-code MISRA assessment,
and third-party CMSIS/toolchain deviation review remain open. The Board B
C89 target build uses `inline` and `__PROGRAM_START` compatibility defines
for vendor headers; the owned runtime is compiled with `-std=c89
-pedantic-errors -Werror -Wdeclaration-after-statement`.
