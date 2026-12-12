# Shared USART3 command admission fix

**Source-only candidates, not installed.** The first set below was rejected
by independent review because it still ignored an embedded carriage return.
That could join two fragments into a valid fault command. These files remain
as evidence of the rejected version; do not install them:

| Board and build | Bytes | SHA-256 |
| --- | ---: | --- |
| [Board A default](board-a-uart-safe-default-candidate.bin) | 73,544 | `b755e16412b37f4fd885907b3dd4c661af1d99056a3933fccf17968cc5235787` |
| [Board A TIM3 development](board-a-uart-safe-us-dev-candidate.bin) | 77,340 | `0890bd6161f74e41f67592d073e256965d19a8bf23eea3702c627e8f66acc4e9` |
| [Board B app](board-b-uart-safe-candidate.bin) | 79,096 | `b2ec203bf5feceda383b1590ba2f580319aaf7f3d33a2ccb6486dfa7185a905c` |

The revised parser accepts LF alone or one terminal CR immediately followed
by LF. An embedded CR, a second CR, or any byte after a pending CR rejects the
entire line through LF. It resets that state after newline, init, and a
poisoned-ring flush. Native tests reject `FI_US_R\rUN...\n`, `STOP\rJUNK\n`
and `STOP\r\r\n`, and accept a split `STOP\r` then `\n` plus a clean next
command. The revised source-only candidates are:

| Board and build | Bytes | SHA-256 |
| --- | ---: | --- |
| [Board A default](board-a-uart-crlf-default-candidate.bin) | 73,620 | `b832a556233b34a7660360a11feb358805176b96433f21c47b6117d4165f6126` |
| [Board A TIM3 development](board-a-uart-crlf-us-dev-candidate.bin) | 77,416 | `8bf653d6938c5489217a4f140926822d2e53b103a9ca78233f52faa8cd813697` |
| [Board B app](board-b-uart-crlf-candidate.bin) | 79,208 | `a7e46f3be8bef9d2933e1f22393f67e53ae1b289fa256d1e833c8a7b3fac6c85` |

The current targetless physical run uses a separately pinned Board A TIM3
image that predates this UART change. Board B still runs its earlier app.

The [shared UART source](../../board-a/firmware/platform/uart.c) reserves one
slot in its 256-byte RX ring and detects a full ring before writing. On a
ring overflow or USART overrun/framing/noise error, the ISR marks the queued
prefix invalid and drops new bytes through newline. The main parser discards
that prefix, an overlong line, or a line too large for its caller's buffer.
It resumes at the next complete line. A brief PRIMASK-protected reset occurs
only after an RX error; valid command traffic has no new interrupt-masking
path. Error counters are incremented for rejected lines. The protocol keeps
ordinary LF and CRLF commands.

The [native register test](../../board-a/firmware/platform/tests/test_uart_receive.c)
passed in both `UART_ON_BUS` and default pin configurations under strict C89,
ASan and UBSan. It tests a valid `FI_US_RUN_UNWIRED` prefix followed by
overlength bytes, a full ring, an interleaved partially consumed line,
127/128-character boundaries, a short caller buffer, a nonprintable byte,
a USART framing error, and recovery on the next line. The Board A full
`make check` passed including Clang Format, Clang Tidy, Cppcheck, native
fault/control/waveform tests and Arm compilation. Strict ARM C89 OFF and ON
builds passed. Board B `make -B all check` passed, including its C89 emulator
MISRA addon, Clang Format, Clang Tidy, Cppcheck and sanitizers. Build logs are
[A OFF](uart-crlf-board-a-off-build.log),
[A ON](uart-crlf-board-a-on-build.log),
[A checks](uart-crlf-board-a-check.log) and
[B checks](uart-crlf-board-b-build-check.log). Earlier rejected build logs are
preserved alongside this report.

These tests verify command admission in a register model and successful
builds. They do not prove on-device RX behavior under real UART timing, and
the new Board A/Board B binaries have not been independently reviewed or
flashed. No whole-program MISRA compliance claim follows from the selected
checks.
