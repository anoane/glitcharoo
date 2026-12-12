# PMBus register profile guard · source only

`fi_pmbus_profile_guard.[ch]` is a portable strict-C89 snapshot, temporary
override and restore state machine for a **target-specific, reviewed PMBus
register allowlist**. It is not linked into the installed Board A image and
has not run against a regulator. It contains no MP2888B register table,
unlock operation, target voltage value or mode-switch command.

The design adapts the per-card profile capture and verified restore discipline
in the [CMP 170HX firmware patch series](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools/blob/b0af266c849d65e129e933f3aedfa16c54a12316/firmware/README.md).
That upstream series is MIT-licensed and applies to
[`pico-ga100vfi`](https://github.com/dalzyu/pico-ga100vfi) at commit
`e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c`. This module is a new,
target-neutral implementation; no upstream firmware file is copied into it.

## Contract

The caller supplies a seven-bit target address and an allowlist of one to
eight **unique** PMBus command bytes. Each entry declares its expected data
width (one or two bytes) and its temporary override value. A one-byte
override above 255 is refused. The caller also sets one to eight restore
attempts per touched register, a restore deadline of one to 60,000 ms,
and a maximum active lease of one to 600,000 ms measured from the first
possible write. A target-reviewed `restore_order` must be a permutation
of all allowlist indices. Only selected, touched entries are restored,
in that order.
The guard copies this configuration at begin, so later caller mutations
cannot change an admitted operation.

The bus callbacks handle an addressed raw PMBus write or repeated-START
register read and must have their own bounded transaction timeout. Every
write and read uses PEC when `use_pec=1`. The guard verifies read PEC and
constructs write PEC. Set `use_pec=0` only when the target profile confirms
the regulator's no-PEC operation. A readback is the regulator's own report;
it is not independent rail-voltage evidence. `now_ms` must be a monotonic
32-bit millisecond tick, allowing normal wraparound but no gap of 2^31 ms
or more between polls.

1. Zero-initialize a guard object and call `fi_pmbus_profile_guard_begin`.
   Begin validates the configuration without a bus transaction.
2. Poll until `FI_PMBUS_GUARD_SNAPSHOT_READY`. Each poll performs at most
   one register read, with a PEC check if enabled. A failed read or PEC check latches
   `FI_PMBUS_GUARD_CAPTURE_FAILED` with no register write.
3. Call `fi_pmbus_profile_guard_select` with a nonzero mask of the captured
   allowlist. A selected register already equal to its override value is
   refused as a potentially tainted baseline.
4. Poll until `FI_PMBUS_GUARD_OVERRIDE_ACTIVE`. Each selected register is
   re-read before writing; if its value differs from the
   captured value, the guard aborts and restores any registers already
   touched. A write is refused if the configured precheck-to-write gap
   expires; live use still requires exclusive bus ownership across this gap.
   Each selected register is then written once and immediately
   read back. The register is marked
   **touched before calling the bus**: a NACK or timeout may arrive after
   the target accepted the write. Any write, PEC or readback failure
   automatically starts restoration of every touched register. The active
   lease starts just before the first write and also covers partial apply.
   If a later poll sees it expired, restoration starts automatically.
5. After a normally completed bounded action, call
   `fi_pmbus_profile_guard_finish`. On cancellation, call
   `fi_pmbus_profile_guard_request_restore`. Poll through a terminal
   result. Only touched registers are rewritten to their exact captured
   values. Each one must read back correctly. Write or verify failures
   retry within the configured per-register count and shared deadline.

The public guard configuration and bus callbacks must remain unchanged after
`begin`. Every poll revalidates their bounded structure and checks a copied
configuration stamp, then latches an
unverified result if it is corrupted after a write. It cannot safely restore
using invalid register definitions.

The terminal results distinguish a normal verified restore, an apply or
cancel fault followed by a verified restore, a capture failure before any
write, and an **unverified restore**. The latter keeps the touched and failed
masks visible and latches the object; the caller must not report a safe rail
or reuse the object. No result from this module proves that the physical
rail followed a command. A separate target profile, independent rail probe,
external watchdog and regulator-side recovery path remain required. If the
CPU stops polling or the bus cannot restore its registers, software cannot
guarantee recovery. A separate PMBus master may change a register after the
pre-write check, or while an override is active. Live integration therefore
requires exclusive bus ownership or an equivalent target-reviewed arbitration
contract. The caller must choose restore order based on the regulator's
register dependencies and confirm that the original values are safe to
restore on that target.

## Source checks

The [fake-bus test](tests/test_fi_pmbus_profile_guard.c) exercises selected
one- and two-byte writes, untouched registers, exact restore, bad capture
PEC, an ambiguous write that applied but returned NACK, apply readback
mismatch, restore PEC retry, exhausted restore retries, deadline expiry,
mid-apply cancellation, active and partial-apply lease expiry, stale snapshot
rejection, target-specified restore order, no-PEC transfer, tainted baseline
refusal and malformed admission.
The native test is compiled with C89 pedantic diagnostics and ASan/UBSan.
These checks do not qualify a connected PMBus target or constitute MISRA
certification.
