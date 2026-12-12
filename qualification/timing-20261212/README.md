# Low latency qualification, 12 December 2026

This directory records the combined Board A firmware and Pico 2 observer work.
The physical script uses the identified Pico 2 W USB device
`2e8a:000a/B182FB16D12053F4` and checks Board A through its typed development
bridge. It never requests Board A output, a PMBus transaction, or a target rail.
The unrelated ESP32-S3 is not opened.

Run the script from the repository root with Python 3.9 or 3.15 and pyserial:

```sh
PYTHONPATH=. python qualification/timing-20261212/physical_timing_preview.py \
  --board-a-bin qualification/timing-20261212/board-a-low-latency-gated.bin \
  --pico-uf2 qualification/timing-20261212/pico2-shape-on-observer.uf2 \
  --output qualification/timing-20261212/physical-timing-preview.json
```

The script stages two HRTIM comparison plans while output is off: a two-step
plan and the admitted maximum of 32 steps spanning 1,024 carrier periods. It
requires 1,025 prepared DMA words for the latter. Board A reports
`prepare_cycles` from its 170 MHz DWT counter. The report converts this to an
equivalent preparation duration, and records the USB command round trip
separately. **Preparation time is not trigger-to-LINE latency.** `CNT?`
high-water values are foreground/command/SysTick execution counters and are
not electrical edge measurements. The PMBus check is a synthetic dry run with
I²C pins closed. The script confirms safe output status and unchanged flash
journal before and after the checks. The final installed image passed under
[Python 3.9](physical-timing-py39.json) and
[Python 3.15](physical-timing-py315.json): the two-step COMMIT used **4,834
cycles (28.4 µs)** and the 32-step, 1,024-period COMMIT used **38,242 cycles
(225.0 µs)** in both runs. These are preparation costs before an action is
armed, not fault-response latency. The [four-candidate shape-grid regression](physical-shape-grid-final.json)
also passed with output off.

The gate-triggered observer waits for GP10 (the documented Board A PA9 lead)
to read high before arming. Board A reports PA9 high, but three Pico GPIO
reads found GP10 low, so that mode cannot capture a valid gate transition on
the present wiring. The [final snapshot report](physical-observer-snapshot-py39.json)
records the discrepancy. A later supervised pulse with a verified gate lead
is required for electrical gate-to-LINE timing qualification.

## Maximum-length input snapshots

After the Pico image with `pico_observer_snapshot` is installed, an independent
read-only physical check captures immediately, without waiting for a PA9 gate:

```sh
PYTHONPATH=. python qualification/timing-20261212/physical_observer_snapshot.py \
  --board-a-bin qualification/timing-20261212/board-a-low-latency-gated.bin \
  --pico-uf2 qualification/timing-20261212/pico2-shape-on-observer.uf2 \
  --output qualification/timing-20261212/physical-observer-snapshot.json
```

The two captures use the admitted maximum windows: 6,990 µs at 150 MHz
(65,532 packed words) and 13,981 µs at 75 MHz (65,536 packed words). The
script waits through bounded `capturing` and `analyzing` states, then checks
the DMA word count, decoded sample count, PA9 gate-edge count, first and last
raw words, and the first indexed edge page. It compares Pico GP10's PA9 level
and falling-edge count with safe Board A status and reports a wiring or
baseline mismatch explicitly. It also checks the flash journal and Board A
safe state afterward. Pico GP11 can show unrelated LINE activity, so its
edge count is recorded without requiring zero.

The snapshot sample spacing is configured from the Pico clock; it is not an
independent timebase calibration. With Board A output off, these captures do
not establish trigger-to-LINE latency, PWM edge quality, or target-rail
behavior. Only the first and last two raw words and up to eight indexed edges
are read back by this check; the on-device summary scans the full buffer.
The installed image passed the full-buffer snapshot under
[Python 3.9](physical-observer-snapshot-py39.json) and
[Python 3.15](physical-observer-snapshot-py315.json): **65,532 words / 1,048,512
samples at 150 MHz** and **65,536 words / 1,048,576 samples at 75 MHz**,
with no DMA/FIFO error, no observed edge, safe Board A output, and unchanged
flash journal. All sampled digital levels were low; this confirms data path
completion and buffer accounting, not the configured sample grid's electrical
accuracy. The final [512 KiB ST-LINK readback](board-a-final-validation.json)
matched the immediate postflash image byte for byte and preserved all 2,028
journal records.
