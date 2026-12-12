# Board A active-image SENSE recorder

`FI_DIAG` is a finite, read-only measurement path in the active Board A
development image. It samples the existing ADC3 SENSE channel into volatile
SRAM. The sample values are **raw 12-bit ADC codes**. They are not calibrated
volts, a target rail measurement, or an observation of sub-millisecond glitches.
No additional pin is configured and the recorder does not write flash.

This mode is separate from the dedicated, internal-temperature-only P1
passive image and its PAD1 qualification. The active image does not publish
PAD1 records. The `FAD1` CRC layout below exists only to protect this new
development telemetry over paged readback.

## Commands

All decimal arguments are exact integers. The commands enter over Board A's
existing USART3 link. The Pico 2 can provide a typed transport during bench
development; Board A owns sampling and storage.

| Command | Accepted result |
| --- | --- |
| `FI_DIAG_CFG SENSE interval_ms count low_code high_code` | `OK diag=cfg channel=SENSE interval_ms=N expected=N low_code=N high_code=N` |
| `FI_DIAG_START` | `OK diag=start id=N state=running count=0 expected=N interval_ms=N low_code=N high_code=N crc=0` |
| `FI_DIAG?` | `OK diag=status configured=0|1 id=N state=... count=N expected=N interval_ms=N low_code=N high_code=N below=N above=N crc=N armed=0 out=0` |
| `FI_DIAG_PAGE page` | `OK diag=page id=N state=... page=N first=N n=N total=N crc=N d=code:tick_ms,...` |
| `FI_DIAG_CANCEL` | `OK diag=cancel id=N state=cancelled count=N crc=N` |

`interval_ms` is 10–100, `count` is 2–32 and each threshold code is
0–4095 with `low_code <= high_code`. Codes below and above the inclusive
range increment the respective `below` and `above` **sample counters**.
Threshold crossing events are derived later from the unchanged raw sample
sequence; Board A never drops samples to satisfy a filter.

The first sample is due one interval after START. Every sample uses the
millisecond tick observed **after** two bounded ADC3 conversions. A main-loop
poll more than one millisecond late ends the capture as `stale` without
fabricating a sample. An ADC failure, bad code or loss of the disarmed
admission state ends it as `unavailable`. `complete` means all requested
samples were taken; `cancelled` preserves the valid prefix after
`FI_DIAG_CANCEL` or `STOP`. A raw code of zero is a valid observation if
the ADC conversion succeeded. It cannot prove the cable is disconnected.

PAGE accepts only terminal captures with a nonempty prefix. Pages are
numbered 0–3, hold at most eight samples, and repeat capture id, terminal
state, total count and CRC. `first` is the index of the first sample in
the page; the comma-separated `d` pairs give raw code and actual tick in
that order. A running or empty capture returns `ERR FI_DIAG_EMPTY`. A new
CFG or START replaces the previous volatile record. Reset or power loss
discards it. Host software must retain the full reply sequence, Board A
identity and image digest before comparing captures.

## CRC and integrity

The `crc` field is decimal IEEE CRC-32 (the same polynomial and final XOR
as Python `zlib.crc32`) over this canonical little-endian byte sequence:

1. Four ASCII bytes `FAD1`.
2. Seven unsigned 32-bit words: capture id, interval_ms, requested count,
   low_code, high_code, actual count, terminal state.
3. For each valid sample: unsigned 16-bit index, unsigned 16-bit code and
   unsigned 32-bit tick_ms.

State codes are `empty=0`, `ready=1`, `running=2`, `complete=3`,
`cancelled=4`, `stale=5`, and `unavailable=6`. A running capture reports
`crc=0`; terminal captures seal the valid prefix. The host must reject a
missing, duplicate, reordered, changed or CRC-mismatched page and must not
turn a partial capture into a passing regression.

## Resource and output boundary

CFG and START require the arm gate high, HRTIM LINE output disabled, DAC1
disabled, ADC healthy, no latched fault and no active campaign, waveform,
capture or pending train journal write. During capture, Board A accepts only
its diagnostic status/page/cancel, `ID?`, `ST?`/`STATUS`, `STOP` and `RESET`.
It rejects output starts, ADC and timer commands with `ERR FI_DIAG_BUSY`.
The recorder runs in the main loop, not SysTick, and uses the existing
bounded ADC conversion path. If its admission conditions cease to hold,
the record ends as unavailable.

The core has a compile-time C11 size check and remains valid under strict
C89. The linker reserves at least 2,048 bytes between static RAM and the
stack; the current build has 2,620 bytes. A physical stack high-water
measurement and calibrated SENSE comparison remain release gates. Offline
filters, event lists, waveform statistics and regression reports must
include the immutable raw recording and applied settings.

## Connected development evidence

The current 72,380-byte [Board A application](../../../qualification/development-20261212/board-a-fi-diag-unsigned-crc-reviewed.bin)
and matching [Pico 2 bridge](../../../qualification/development-20261212/pico2-fi-diag-candidate.uf2)
passed two targetless Board B SENSE-step captures of 32 samples at 40 ms.
The [second capture](../../../qualification/development-20261212/physical-active-diag-sense-unsigned-fix-repeat.json)
returned CRC `4150454448`, exercising the full unsigned decimal field, and
the [regression report](../../../qualification/development-20261212/physical-active-diag-regression-py39.json)
passed with three codes maximum difference and zero relative tick jitter.
The earlier [failed repeat](../../../qualification/development-20261212/physical-active-diag-sense-repeat.json)
is retained: the prior image clamped CRC `2937270609` to `2147483647`, which
Pico rejected on the final page. The full unsigned formatter corrected it;
the [final flash check](../../../qualification/development-20261212/board-a-fi-diag-final-validation.json)
found the exact application and unchanged 2,028-record journal.
