# Board A flash journal retention

The HRTIM PWM-VID V4.3 Board A has a 512 KiB STM32G474CEU6 flash. Its last
64 KiB (`0x08070000` through `0x0807ffff`) is a 2,048-slot, 32-byte-record
append-only journal. The firmware does not expose a journal erase command. It
rejects an invalid or torn prefix and reserves the records needed by each
campaign before arming.

At an earlier December 12 checkpoint, 1,780 records were sequential and CRC-valid;
268 slots remain. The [epoch-zero archive](development-20261212/board-a-journal-epoch0-archive/manifest.json)
contains the exact 512 KiB flash image, the reviewed 60,684-byte application,
and a separate exact 64 KiB journal copy. Two full-flash reads were taken
through the identified ST-LINK V2 while Board A was halted. Both SHA-256
digests were `2df7359ddc61b15ae868436e8038b8695062c0c401e69760263cb206fc613307`,
equal to the prior [independent checkpoint](development-20261212/board-a-final-full-grid-full-flash.bin).
The archive ID is `e6f81655ea84c4272ba26a509fcc973664db85a40d3205928ce79cbd021806c8`.
The [verification result](development-20261212/board-a-journal-epoch0-verification.json)
and [post-read safe state](development-20261212/board-a-journal-epoch0-post-read-safe.json)
were read with Python 3.15. Board A was reset into the application and read
back disarmed with LINE and PA4 off; Board B was passive and high impedance.
No flash erase occurred. A later
[1,932-record archive](development-20261212/board-a-journal-epoch0-final-rule-run-archive/manifest.json)
contains the newly installed trigger/ADC image and leaves 116 slots free.
Its archive ID is `fd22b0f9fab2dd2fecceb426898c14b99c6c658cc0a236673040ac4cf348a146`.
The new controller's [read-only Tcl RPC acquisition](development-20261212/board-a-tcl-rpc-readonly-acquisition/acquisition.json)
then read that image twice through the exact ST-LINK while halted. Both
reads matched that archive byte for byte, and [the comparison](development-20261212/board-a-tcl-rpc-archive-match.json)
found all 1,932 records intact. Board A restarted disarmed, with LINE and
DAC off; Board B remained passive.

The latest [2,028-record archive](development-20261212/board-a-journal-epoch0-new-features-archive/manifest.json)
has ID `f324f38efd7f13093da515786dedb1d8569234f2c1b7445045145dc6bc62912e`.
It contains the current 67,076-byte application (SHA-256
`6f3e63868a6833f8904c06d6451f135450c9e7b48e5ce0206ad6c7ab1f3087b4`).
Two halted ST-LINK full-flash reads agreed at SHA-256
`dcacf1ab203d24790d334287a110a026253e587caa6f4b575608d81a42fbd49e`;
the [validation](development-20261212/board-a-post-new-features-validation.json)
found all 2,028 records CRC-valid and the previous 1,932-record prefix
byte-identical. Only 20 slots remain. The final [safe readback](development-20261212/final-new-features-safe-readback.json)
shows Board A disarmed with LINE and DAC off and Board B passive/high-Z with
its simulator off. No independent physical-media mirror or journal rotation
is recorded, so the existing archive does not authorize an erase.

## Archive a later checkpoint

1. Require a live, identified Board A `ST?` with `armed=0`, `out=0`,
   `dac_on=0`, `flt=0`, `pa9=1`, `pa10=1`, `prot_state=1`, `unwired=0`.
   Confirm Board B is passive and its source lease is inactive. Stop new
   campaigns while acquiring the archive.
2. With the STM32G474 halted through the exact identified ST-LINK V2 serial
   `000000000000000000000001`, acquire *two* 512 KiB `dump_image` files from
   `0x08000000` without resuming between reads. The controller's read-only
   `acquire` mode checks both boards' safe states before and after the
   capture, resets Board A into its application, and records the two files:

   ```sh
   python -m qualification.rotate_board_a_journal acquire \
     --output-dir NEW-READBACK-DIR
   ```

   This mode passed a physical read-only acquisition on the identified
   ST-LINK V2 with OpenOCD 0.12.0. The earlier 1,780-record archive used
   equivalent direct OpenOCD commands and a separate safe-state readback. The
   [OpenOCD command reference](https://openocd.org/doc/html/General-Commands.html)
   defines `dump_image` as an exact address-and-length memory read.
3. Use [the archive tool](archive_board_a_journal.py) with those two paths,
   the exact reviewed application, and the most recent full-flash checkpoint:

   ```sh
   python -m qualification.archive_board_a_journal create \
     --readback-a FIRST.bin --readback-b SECOND.bin \
     --application REVIEWED-BOARD-A.bin --previous PRIOR-CHECKPOINT.bin \
     --destination NEW-EPOCH-ARCHIVE
   python -m qualification.archive_board_a_journal verify NEW-EPOCH-ARCHIVE \
     --expected-id ARCHIVE-ID-FROM-CREATE
   ```

   The tool requires equal full reads, the exact application prefix, a
   contiguous journal with sequence zero at slot zero, valid CRCs and
   event headers, and a byte-identical prior occupied prefix. It writes
   the full image, application, journal and manifest to a new directory,
   syncs them to storage, and refuses to overwrite an existing archive.
4. Copy the complete archive to a separate durable storage location and
   verify it using `verify-mirror`. The command reports whether the two
   directories are on different mounted filesystems; different filesystems
   alone do not prove separate physical media.

   ```sh
   python -m qualification.archive_board_a_journal verify-mirror \
     NEW-EPOCH-ARCHIVE SECOND-STORAGE-COPY \
     --expected-id ARCHIVE-ID-FROM-CREATE
   ```

5. Before any future erasure, halt Board A again and use `compare-live` on a
   *fresh* 512 KiB readback. Any new record makes the comparison fail and
   requires a new archive. This command is a preparatory offline check;
   the rotation controller below performs its own fresh comparison while
   holding the MCU halted through any subsequent erase. The archive tool
   itself has no erase path.

   ```sh
   python -m qualification.archive_board_a_journal compare-live \
     NEW-EPOCH-ARCHIVE FRESH-HALTED-READBACK.bin \
     --expected-id ARCHIVE-ID-FROM-CREATE
   ```

## Guarded rotation controller

The [rotation controller](rotate_board_a_journal.py) now has
`acquire`, `plan`, `rotate`, and `resume` commands. It has **not** erased a physical
board. `plan` checks an archive and its exact mirror without connecting to
hardware. `rotate` requires that the mirror be on external physical media,
the externally recorded archive ID, a fresh identified Pico
bridge safe-state readback, and an exact match between two new ST-LINK
full-flash reads and the archive. One OpenOCD session keeps the STM32G474
halted across that comparison and the requested erase. It issues only
`flash erase_address 0x08070000 0x10000`, never an `unlock` command. It then
requires all 448 KiB outside the journal to remain byte-identical and all
64 KiB of the journal to read as erased before restarting the MCU. A fresh
UART readback must confirm Board A is safe with 2,048 free slots.

The controller durably writes `state.json` before the erase command. Its
`resume` path can continue after an interrupted transaction if the live
journal is still the archived image, fully erased, or a mixture of whole
4 KiB blocks that are exactly archived or erased. This conservative block
size covers both the 2 KiB dual-bank and 4 KiB single-bank erase modes
described in the [STM32G4 reference manual](https://www.st.com/resource/en/reference_manual/dm00355726-stm32g4-series-reference-manual-stmicroelectronics.pdf).
A block with any other content or evidence of new epoch records stops
automatic recovery. The archived full flash remains the recovery source.
If the application region differs, the controller stops without restarting
the board. The
[OpenOCD flash command reference](https://openocd.org/doc/html/Flash-Commands.html)
describes `flash erase_address`; it also warns that explicitly unlocking
locked STM32 flash can mass erase the device, which this controller avoids.

The [OpenOCD Tcl RPC reference](https://openocd.org/doc-release/html/Tcl-Scripting-API.html)
documents the `0x1a` framed command interface used to hold one session
across verification and erase. The command framing and all transaction
states are covered by fake-probe tests, and read-only Tcl acquisition passed
on the physical ST-LINK. The mounted
`/private/tmp/envytools-case-sensitive-20261123` volume has a distinct
filesystem ID but is a disk image whose backing file is missing at its
recorded `/tmp` path. The controller rejects this volume and other disk
images, internal volumes and shared physical disks as mirrors. No external
physical-media mirror is currently recorded, so `rotate` will refuse to
erase. A separate physical backup remains the prerequisite.

```sh
python -m qualification.rotate_board_a_journal plan \
  --archive NEW-EPOCH-ARCHIVE --mirror SECOND-STORAGE-COPY \
  --expected-id ARCHIVE-ID-FROM-CREATE
python -m qualification.rotate_board_a_journal rotate \
  --archive NEW-EPOCH-ARCHIVE --mirror SECOND-STORAGE-COPY \
  --expected-id ARCHIVE-ID-FROM-CREATE --transaction-dir NEW-TRANSACTION-DIR
# Only if an earlier transaction stopped without completing:
python -m qualification.rotate_board_a_journal resume \
  --archive NEW-EPOCH-ARCHIVE --mirror SECOND-STORAGE-COPY \
  --expected-id ARCHIVE-ID-FROM-CREATE --transaction-dir EXISTING-TRANSACTION-DIR
```

The archive is a retention checkpoint, not additional on-device space.
Long unattended campaigns remain bounded by the physical free-slot count
until a physical rotation passes all prerequisites and post-erase checks.

The archive tool and the stricter [flash validator](validate_board_a_flash.py)
are exercised against corrupted CRCs, nonzero starting sequences, divergent
reads, changed prior records, archive tampering, live/archive divergence and
successive epoch links under both Python 3.9 and 3.15. The rotation tests
also cover a successful fake erase, application damage, stale archives,
whole-block recovery, a partly changed block, new-epoch preservation, Tcl
RPC errors, and disk-image mirror rejection. All 17 focused tests pass on
each interpreter. Both live epoch-zero archive images were checked with
both interpreter versions.
