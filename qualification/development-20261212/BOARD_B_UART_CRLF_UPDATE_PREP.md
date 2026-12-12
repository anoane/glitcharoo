# Board B UART parser update preparation

12 December 2026. **Prepared, not installed by this review.** The current
Board B application in the connected targetless rig is the earlier
78,680-byte image (SHA-256
`1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab`).
The new image changes the shared USART3 receive path to reject overlong,
ring-overflowed and embedded-CR command lines. The first
`board-b-uart-safe-candidate.bin` was rejected by the independent UART review
and **must not be installed**. The reviewed final image is
[`board-b-uart-crlf-candidate.bin`](board-b-uart-crlf-candidate.bin).

| Check | Result |
| --- | --- |
| Exact app length | 79,208 bytes, 8-byte aligned |
| SHA-256 | `a7e46f3be8bef9d2933e1f22393f67e53ae1b289fa256d1e833c8a7b3fac6c85` |
| Fresh forced rebuild | Byte-identical to reviewed candidate |
| Loader image check | Pass: stack `0x20018000`, Thumb reset `0x08007799`, mark `0x32545354`, 79,200-byte payload and terminal CRC `0xd8cd71b1` |
| Native and static checks | [`make -B all check`](board-b-uart-crlf-final-build-check.log) passed with Clang 23.1.1 and Cppcheck 2.22.0; C89 target-emulator tests and MISRA addon passed |
| Host wrapper | [`install_board_b_uart_crlf.py`](install_board_b_uart_crlf.py) accepts no image or port override; Python 3.9/3.15 image validation, Ruff, mypy(py3.9), and a mutated-image rejection check passed |

The pinned [updater](install_board_b_uart_crlf.py) requires USB VID:PID
`2e8a:000a`, Pico serial `B182FB16D12053F4` and
`/dev/cu.usbmodem12401`. The existing loader routine checks Pico firmware
and both board profiles, Board A off and Board B passive before erase. It
keeps checking Board A while writing 48-byte chunks, verifies the complete
application CRC through the resident loader, starts the app, and checks its
identity twice. The wrapper saves progress, the Pico hello frame, raw serial
bytes, request frames and any error in a unique JSON report. After update,
take a separate Board A/B off-state readback and targetless capture regression.

Run only from the project root, after an exact-ID safe preflight:

```text
PYTHONPATH=. python3.15 qualification/development-20261212/install_board_b_uart_crlf.py --output qualification/development-20261212/board-b-uart-crlf-install.json
```

The surrounding Board B runtime still targets C11. A strict C89 probe of
`main.c` fails on C99 `bool` in the shared waveform header before reaching
the C99-style loop declarations in `main.c`; see
[`board-b-c89-gap-main.log`](board-b-c89-gap-main.log). The C89 target-emulator
core checks are narrower and do not establish whole-program C89 or MISRA
compliance. This review did not flash hardware or measure on-device UART
error recovery.
