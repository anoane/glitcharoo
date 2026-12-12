# Board A SRAM stack budget and CCM log relocation

Status: source and link-map review only. The relocated image has not been installed or given a dynamic stack high-water test.

## Exact link-map evidence

Both builds target the WeAct STM32G474CEU6 with 96 KiB normal SRAM (`0x20000000`–`0x20017fff`) and 32 KiB CCM (`0x10000000`–`0x10007fff`). The stack starts at `_estack=0x20018000` and grows down. The static gap is `_estack - _enoinit`; it is capacity available to the stack, not proven worst-case headroom.

| Build | Before `_enoinit` | Before gap | After `_enoinit` | After gap | After CCM used |
| --- | ---: | ---: | ---: | ---: | ---: |
| Default C89 | `0x200175dc` | 2,596 B | `0x200165dc` | 6,692 B | 5,264 B |
| TIM3 development C89 | `0x200175f4` | 2,572 B | `0x200165f4` | 6,668 B | 6,080 B |

The 4,096-byte `fi_ram_log` is now at `0x10000660` in the TIM3 build. The linker assertion rejects either build if the static SRAM stack gap falls below 6,144 bytes. The exact candidate images and maps are `board-a-ccm-log-default-candidate.{bin,map}` (77,716 B; SHA-256 `79dde3c3031c12d9d35a1972df64e1ff5b0c375c291e6c6e9156fa3d8831b55a`) and `board-a-ccm-log-us-dev-candidate.{bin,map}` (81,512 B; SHA-256 `e7791aca2f3609915ccded373d6fc1b9f110a3f84bcf3e87c5ba517a09d131b6`). These hashes include the independent UART safety source changes already in the tree.

## Relocation review

- `board_a_fault.ld` places `.ccm*` at `0x10000000` and gives it a flash load address. `Reset_Handler` copies `_siccm` through `_eccm` in 32-bit words before calling `main`. The log has an explicit zero initializer and occupies a 4-byte-aligned, fully copied range. `fi_camp_clear()` then initializes all 128 records to `0xff` before commands are accepted.
- All log accesses are through `fi_ram_record_store_init`, append, truncate, or the `FI_LOG?` read in `app/main.c`. The campaign append callback is called from the main-loop campaign poll or command paths. Neither `TIM3_IRQHandler` nor `SysTick_Handler` refers to this log. No DMA register is given its address.
- The TIM2 DMA capture buffers `bufA` and `bufB` remain in normal SRAM at `0x2000e1e4` and `0x200061e4` (32 KiB each); the ADC scope aliases those buffers. [ST AN4296](https://www.st.com/resource/en/application_note/dm00083249.pdf#page=4) says STM32G47xx CCM at `0x10000000` has no DMA access. The STM32G4 alias at `0x20018000` is a different address and is not used by this linker layout.
- The relocated log raises the flash load image end from `0x08012e68` to `0x08013e68` in the TIM3 build, still below the reserved journal at `0x08070000`. The RAM log is volatile across reset as before; the flash journal is independent.

## High-water measurement before target-connected use

1. Install an exact candidate image, reboot, and issue Board A `INFO?` while disarmed. Record `stack_free`, firmware image length, CRC, and the map hash. `INFO?` already reports `stack_free` via `health.c`; a typed Pico bridge operation for Board A `INFO?` would make this accessible through the present wiring. The current Pico bridge has a Board B `v2_info`, but no Board A info operation.
2. Exercise the longest accepted campaign configuration, maximum capture buffer processing, RAM record fill, flash log operations, repeated UART commands, and cancellation/fault paths in bounded targetless tests. Query `INFO?` after each run while disarmed and retain the smallest `stack_free` value. The reset handler paints the free stack area with `0x5a5a5a5a`; `stack_free()` counts its untouched prefix starting at `_enoinit`.
3. Treat less than 2,048 B observed `stack_free`, a fault reset, or any mismatch in image/journal checks as a failed candidate. Also use compiler stack-usage files and an interrupt nesting review. The paint method records written stack memory during the paths actually exercised; it does not prove a bound for untested paths or stack reservations that are not written.

`make -C board-a/firmware check HOST_CC=clang` passed after the move, including C89 compatibility, formatting, native ASan/UBSan tests, clang-tidy and cppcheck. Both default and TIM3 ARM images rebuilt with `-std=c89 -pedantic-errors -Wall -Wextra -Werror`. No physical run or full MISRA compliance claim follows from these checks.

The linker still warns that the ELF has an RWX load segment because the existing `.ccm` output section contains both executable helpers and data. That warning predates this move; it remains a separate linker-layout review item.

## Subsequent TIM3 timer-start fix

The later [TIM3 update-event fix](TIM3_UG_RACE_FIX.md) adds 12 bytes of retained
fault diagnostics in CCM without changing the SRAM stack gap. Its combined
development candidate is `board-a-tim3-urs-ccm-uart-safe-candidate.bin` (81,652 B,
SHA-256 `e220b7866693f410ddd21951734fc764324317017474a63e57f1a425b75ae996`);
the corresponding map is `board-a-tim3-urs-ccm-uart-safe-candidate.map` (SHA-256
`dd3f14fac8e98535e267a23b67fc6d4753068522b171bfcd5e2fd4ea6c0c9ae9`).
Its `_enoinit=0x200165f4` leaves the same 6,668-byte static stack gap, and
`_eccm=0x100017cc` uses 6,092 bytes of CCM. The earlier hashes above remain
historical snapshots of the relocation alone.
