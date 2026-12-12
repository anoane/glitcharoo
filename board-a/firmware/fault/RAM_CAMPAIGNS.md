# Volatile Board A campaign storage

The WeAct STM32G474CEU6 Long Board A firmware has an explicit, targetless,
unwired campaign path. It uses the existing 128-record SRAM buffer. It does not
erase or append to the flash journal. The normal `FI_CAMP_COMMIT`,
`FI_CAMP_RUN`, and `FI_CAMP_RUN_UNWIRED` commands still select flash storage.

## Commands

Call `FI_LOG_CLEAR` before configuring the usual `FI_CAMP_*` plan, axes,
trigger, and predicate. Then run:

```text
FI_CAMP_COMMIT_RAM_UNWIRED 1
FI_CAMP_RUN_RAM_UNWIRED 1
FI_CAMP?
FI_LOG? 0
```

The literal `1` acknowledges the reduced protection of the unwired path.
`FI_CAMP_COMMIT_RAM_UNWIRED 1` validates the plan and returns the ordinary
campaign fields plus `storage=ram volatile=1 log_volatile=0`. It appends no
records, so `log_used=0`. `FI_CAMP_RUN_RAM_UNWIRED 1` revalidates the plan and
hardware guards, appends the complete configuration and campaign records to
SRAM, and returns `storage=ram volatile=1 log_volatile=1`. `flash_used` must
remain unchanged across a RAM run. `FI_LOG? <index>` returns each CRC-protected
record. A successful plan reset or `FI_LOG_CLEAR` resets the selected mode to
`storage=flash volatile=0`; `FI_LOG_CLEAR` also erases SRAM records. The RAM
records disappear on reset or loss of Board A power. `log_volatile=1` marks an
existing RAM campaign log even after a new plan resets the selected mode;
`FI_LOG_CLEAR` returns `storage=flash volatile=0 log_volatile=0`.
Flash commit remains blocked until `FI_LOG_CLEAR` removes that log; this
prevents mixing SRAM and flash provenance.

## Admission and safe failure

RAM commit requires an empty SRAM record buffer, a clean flash-journal status,
valid candidate plans, and the same PA10, protection, output, ADC, DAC, and
unwired start guards used at run. It also excludes active or pending clone
train and clone sweep logging, which could otherwise append to flash in the
background. Run repeats these checks immediately before logging and output.

For `C` exact configuration records and `N` possible sweep attempts, the
required capacity is `C + 1 + 2*N + 1 <= 128`. The two fixed records are the
campaign start and terminal. Each attempt can append a start and a result or
abort. A trigger fault appends a terminal in place of the ordinary terminal;
it does not add a per-match record. For example, `C=20` admits at most 53
attempts. A complete mixed trigger/response configuration can exceed the
buffer by itself and is rejected before output.

Configuration records receive monotonically increasing sequence numbers
starting at zero, and all records use the same 32-byte CRC format as flash.
If configuration append or campaign begin fails before output, partial RAM
records are erased. During a run, an append failure faults the campaign and
turns output off. `STOP` and `FI_CAMP_CANCEL` use the existing campaign
cancel path, which appends an abort when needed and a terminal record.

## Connected targetless evidence

The reviewed [73,284-byte Board A image](../../../qualification/development-20261212/board-a-ram-unwired-source-candidate.bin)
and the current [270,848-byte Pico 2 WATCH bridge](../../../qualification/development-20261212/pico2-watch-line-candidate.uf2)
are installed on the development rig. A four-candidate
[found run](../../../qualification/development-20261212/physical-ram-campaign-found.json)
and [exhausted run](../../../qualification/development-20261212/physical-ram-campaign-exhausted.json)
both downloaded 30 RAM records before reset. Board B captured each LINE
attempt and supplied or withheld a simulated SENSE response. The
[independent post-run full-flash check](../../../qualification/development-20261212/board-a-after-ram-found-exhaust-validation.json)
found the application exact and the 2,028-record journal byte-identical with
20 free slots. Board A and Board B ended off/passive.

A later three-node mixed PWM high/period AND SENSE rule ran in RAM-only mode.
The [offline adjudication](../../../qualification/development-20261212/physical-ram-mixed-rule-adjudication-py39.json)
qualifies one bounded LINE action on matching input and no action on a
nonmatching SENSE value. It checks 33 configuration records per case,
matching terminal records and independent Board B captures. The matching
raw runs retained `passed:false` because their strict capture oracle saw
one 794,117 ps shortened carrier handoff period and one 1,752,941 ps
lengthened period. The nonmatch raw run retained `passed:false` after a Pico
A session expired during final cleanup; a fresh exact-ID recovery found both
boards safe. Python 3.9 and 3.15 adjudications are byte-identical at SHA-256
`58a23ef354fa0b026d028dc488215be8e293657de5f239b1e1f5552ae7eb139b`.
The [later full-flash check](../../../qualification/development-20261212/board-a-after-ram-mixed-rule-validation.json)
found the installed application and all 2,028 journal records byte-identical,
with 20 free slots. Board B's aggregate capture has zero reported loss but
does not prove every carrier cycle. No target MCU or rail was connected; the
tests do not establish a regulator voltage glitch, target response or
electrical trigger-to-output latency.

A later [passing transition-centered run](../../../qualification/development-20261212/physical-ram-mixed-rule-match-watch.json)
used the same mixed rule with a 500 ms action delay. Board B captured 1,153
individual LINE period/high pairs around the action with zero reported loss:
126-tick armed baseline, 155–156-tick action for 674 periods (998.624 µs
by summed 170 MHz timer periods), and 76-tick passive bypass after disarm.
One 273-tick period at the action-to-bypass handoff remains in the raw
capture. Board A downloaded 37 RAM records and ended off; Board B ended
passive. The [post-run ST-LINK validation](../../../qualification/development-20261212/board-a-after-ram-watch-validation.json)
found the application and all 2,028 flash journal records byte-identical,
with 20 free slots. The [final safe readback](../../../qualification/development-20261212/physical-ram-post-watch-final-safe-readback.json)
reconfirmed both boards after reset. This selected transition capture does
not measure a target rail, a common electrical trigger-to-output delay, or
every cycle in the whole campaign.
