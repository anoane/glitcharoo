# Source-bound attempt receipts

[attempt_receipts.py](../attempt_receipts.py) is an **offline host ledger** for
either PWM-VID or PMBus plans. It adapts the one-use issue and read-only
reconciliation contract from the MIT-licensed
[Kate GA100VFI loop](https://github.com/kate-land/ga100vfi/blob/b71e3990cc652a07cdbb5c6d1192e3e8116692d2/glitch-loop/ALGORITHM.md)
and the [CMP toolkit](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools).
The retained permission notices are in [upstream attribution](../../THIRD_PARTY_NOTICES.md).
The ledger neither opens a device nor sends a waveform, PMBus command or
reset signal.

## Reservation and issue contract

| State | Meaning | Permitted next step |
| --- | --- | --- |
| reserved | Exact canonical JSON plan and target/boot/board/firmware/profile/calibration identities are durably stored. | Void before issue, or recheck identities and mark issuing. |
| issuing | The one-use slot has been spent **before** the caller receives its plan bytes. | Reconcile a durable device receipt, or hold uncertain on missing reply. Never issue again. |
| uncertain | An issue might have happened. | Read-only device/status acquisition and receipt reconciliation only. |
| complete | A supplied durable receipt resolved the issue. The outcome may be found, miss, fault or incomplete. | Inspect evidence. No reissue. |
| void | Reservation was cancelled before issue. | No reissue of that slot. |

The uniqueness key is the source fingerprint, exact plan SHA-256 and explicit
nonnegative **slot**. A campaign that intentionally repeats the same settings
must reserve a different slot. A different boot, firmware, profile or
calibration creates a different source context. Plan bytes must be canonical
JSON so formatting cannot create an accidental second identity. The caller
must run the PWM-VID or PMBus plan validator before reservation; this ledger
checks identity and durability, not electrical admissibility.

After reserving, the caller must read the live source identities again and
pass them to `issue`. The ledger commits ISSUING with SQLite WAL and
`synchronous=FULL` before returning the exact plan bytes. If the process
dies at any point afterward, the slot remains spent. After establishing
exclusive controller ownership on restart, call `recover_uncertain`; merely
opening the database does not alter an active other process's issue.

A lost or ambiguous reply is marked UNCERTAIN. Reconciliation accepts only a
separately acquired durable receipt naming the exact attempt ID, source and
plan fingerprints. A `found` classification additionally requires explicit
executed, output-off, nominal-restore, independent-rail and external-outcome
verification flags. Missing flags or a mismatched receipt cannot turn an
uncertain attempt into success. `miss` requires the same evidence checks.
Incomplete and fault receipts may still resolve the issue, but do not assert
safe hardware or a successful target response.

The database has a hash-linked transition record and validates source,
plan, reservation and completion hashes on read. This detects accidental
record drift; it is **not external authentication**. The caller must validate
the authenticity, completeness and independence of a device receipt before
passing it here. The ledger does not verify installed firmware bytes, timing,
rail voltage or a target response itself.

The tables are prefixed `fi_attempt_*` and can share an SQLite file with
[Store](../store.py). The [focused tests](../tests/test_attempt_receipts.py)
cover restart uncertainty, duplicate-slot refusal, source mismatch, void
semantics, receipt evidence, database sharing and tampering detection. They
use a synthetic target and fire no physical attempt.
