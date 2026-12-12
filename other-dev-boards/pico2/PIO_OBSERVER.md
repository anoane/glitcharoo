# Passive Pico 2 timing observer

The `weact-fi-dev-dual` Pico 2 firmware can record the **digital** levels on
GP10 (Board A PA9 output gate) and GP11 (LINE), either after a GP10 high-to-low
event or immediately after a snapshot request. Both pins remain inputs with
pulls disabled. The trigger program contains only `wait` and `in`
instructions, and the snapshot program contains only `in`. Neither can change
a pin's output level. GP2 remains the separate high-impedance PWM-IN probe.

The observer uses one RP2350 PIO state machine and two DMA channels. The first
DMA channel copies packed 32-bit PIO RX words into a fixed 256 KiB SRAM buffer.
On the final word, it chains to a one-word DMA write that disables only its
own PIO state machine. Completion checks DMA bus-error flags and the PIO RX
FIFO stall flag before accepting a capture. Sampling runs independently of
the CPU while USB and UART service continues. The GPIO IRQ edge counters on
GP10 and GP11 are paused while PIO owns those pins, then restored; their
prior values are preserved. The PB15 heartbeat counter remains active.

| `rate_mhz` | Digital sample interval | Maximum `duration_us` | Buffer window |
|---:|---:|---:|---:|
| 150 | 6.667 ns | 6,990 | up to 6.99 ms |
| 75 | 13.333 ns | 13,981 | up to 13.98 ms |

The system clock must report exactly 150 MHz. A requested duration is rounded
up to complete 32-bit words. Each word contains 16 samples; sample `i` is in
bits `2*i..2*i+1`, with GP10 in bit 0 and GP11 in bit 1. This is a sample
grid, **not** a claim of analog rise time, target rail voltage, electrical
propagation delay, or sub-grid timestamp accuracy. In gate-triggered mode, the
initial gate falling edge occurs during the PIO `wait` instruction and is not
one of the recorded samples. Sample index zero follows that edge after PIO
synchronization and instruction delay; the exact offset needs physical
calibration. Snapshot mode starts sampling as soon as its PIO state machine is
enabled. Its sample zero has no external trigger timestamp or known offset
from the USB request. Transitions are reported at the first sample with the
new level.

The USB bridge exposes these local operations in the development profile:

| Request payload | Result |
|---|---|
| `{"op":"pico_observer_arm","rate_mhz":150,"duration_us":1000}` | Arm once for the next GP10 high-to-low event. The arm timeout is 5 seconds. |
| `{"op":"pico_observer_snapshot","rate_mhz":150,"duration_us":1000}` | Begin an immediate input-only capture, including when GP10 is low. |
| `{"op":"pico_observer_status"}` | `idle`, `armed`, `capturing`, `analyzing`, `complete`, `timeout`, `error`, or `canceled`; requested/received words, sample and transition counts, first transition indexes, error code. |
| `{"op":"pico_observer_cancel"}` | Stop and release PIO/DMA resources. |
| `{"op":"pico_observer_raw","offset":0,"count":16}` | Read 1–16 captured words per page as eight-digit hexadecimal strings. |
| `{"op":"pico_observer_edges","offset":0,"count":8}` | Read 1–8 transitions per page as `[sample_index, two_bit_level]` pairs. |

Raw and edge readback require `state=complete`; an incomplete or failed
capture is never represented as a valid waveform. The edge page `offset` is
a transition ordinal, while the raw page `offset` is a 32-bit word index.
`next` advances to the following page and the edge response includes `total`.
The edge page index holds the first 16,384 transitions in a 64 KiB table. If
the waveform has more transitions, status reports `edge_trunc=1`, edge pages
report `truncated=1`, and the entire raw sample buffer remains available.
Summary analysis runs in steps of at most 4,096 samples per main-loop pass,
so USB and UART service continues between steps. Edge pages use the index and
never rescan the full buffer during a USB request.
Only the stored sample window is analyzed; a transition after its last sample
cannot be inferred. The status `first_gate` and `first_line` values are `-1`
when no corresponding transition was recorded.

GP10 must read high when `pico_observer_arm` is accepted. A low gate is
rejected so the observer cannot silently wait for a later unrelated pulse.
`pico_observer_snapshot` has no gate-level precondition and does not change
the existing gate-triggered mode.

The SDK build and host decoder tests establish compilation, memory bounds,
word packing, and pagination. A live test with Board A output gated off can
confirm safe idle operation. Measuring active LINE edges requires a separately
reviewed finite Board A test; Board B is not required for this Pico digital
capture. Pico GP11 samples do not establish LINE voltage or regulator rail
behavior. The development ELF links a 262,144-byte observer buffer plus a
65,536-byte edge index. In the shape-enabled reviewed build, `.bss` ends at
`0x20068f18`, leaving 94,440 bytes in main SRAM before the linker heap limit.
Recheck the linked margin for each release; its core stacks reside in RP2350
scratch RAM.
