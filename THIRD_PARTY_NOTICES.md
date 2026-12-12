# Component credits and retained notices

Glitcharoo's own code is licensed under the [MIT License](LICENSE). The
following credits apply only to the named components. The firmware modules
listed here implement Board A behavior in C89; they do not contain the
upstream projects' board drivers, GPIO assignments or target-specific control
values. The Python PWM-VID compiler adapts the upstream cumulative-period
planning method. See the [port map](docs/UPSTREAM_PORT.md) for the method and
hardware differences.

| Glitcharoo component | Method reference | Source treatment |
| --- | --- | --- |
| [`board_a_host/pwmvid_sequence.py`](board_a_host/pwmvid_sequence.py) | [kate-land/ga100vfi](https://github.com/kate-land/ga100vfi/tree/b71e3990cc652a07cdbb5c6d1192e3e8116692d2), commit `b71e3990cc652a07cdbb5c6d1192e3e8116692d2` | Adapted cumulative-period planning and measured-profile interpolation for Board A duty codes. Kate's MIT notice is retained below and [beside the module](board_a_host/third_party_licenses/kate-land-ga100vfi-MIT.txt). |
| [`fi_hrtim_period_sequence.c`](board-a/firmware/fault/fi_hrtim_period_sequence.c) | kate-land/ga100vfi at the commit above | Board A C89 implementation of the period-index and compare mapping method. No upstream MCU driver or timing constants are copied. |
| [`board_a_host/pmbus_timeline.py`](board_a_host/pmbus_timeline.py), [`fi_mp2888b_vid.c`](board-a/firmware/fault/fi_mp2888b_vid.c), [`fi_pmbus_us.c`](board-a/firmware/fault/fi_pmbus_us.c) | [dalzyu/pico-ga100vfi](https://github.com/dalzyu/pico-ga100vfi/tree/e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c), base commit `e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c`; [darkmaniac7/cmp170hx-8gb-vfi-tools](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools/tree/b0af266c849d65e129e933f3aedfa16c54a12316), commit `b0af266c849d65e129e933f3aedfa16c54a12316` | Rewritten offline PMBus pulse planning, GA100-reference VOUT_COMMAND codec and finite executor core. No upstream Pico driver or regulator unlock sequence is copied. |
| [`fi_pmbus_profile_guard.c`](board-a/firmware/fault/fi_pmbus_profile_guard.c) | darkmaniac7/cmp170hx-8gb-vfi-tools at the commit above | Rewritten reviewed-register snapshot and restore guard, informed by the CMP profile workflow. |
| [`board_a_host/attempt_receipts.py`](board_a_host/attempt_receipts.py) | kate-land/ga100vfi and darkmaniac7/cmp170hx-8gb-vfi-tools at the commits above | Rewritten, source-bound, one-use attempt ledger informed by their loop and attempt-recording methods. |

Each referenced project is MIT-licensed. These byte-exact upstream permission
notices are retained for the identified adapted or method-derived components:

| Upstream permission notice | SHA-256 |
| --- | --- |
| [Kate MIT LICENSE](third_party/attribution/kate-land-ga100vfi.LICENSE) | `6b2e30950cccbc47c2db0edbdf6b42d8b1ceffc6bb146ef8ec083c0172e45f2c` |
| [DaLZy MIT LICENSE](third_party/attribution/dalzyu-pico-ga100vfi.LICENSE) | `b840850ff930ccb17b077026d1cb52d2595d81f1c168aca147623874b7875ba9` |
| [CMP toolkit MIT LICENSE](third_party/attribution/darkmaniac7-cmp170hx-8gb-vfi-tools.LICENSE) | `c3d6b24bed0e4e0bc3d63f37a1e04451ea71895d0181f32ed1c9b635a0da032d` |

The upstream MIT terms require the applicable copyright and permission notice
with any copied or substantial adapted portions. Retaining these notices does
not imply that other Glitcharoo files derive from those projects.
