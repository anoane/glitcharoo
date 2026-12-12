# December 12 development installation and targetless checks

This directory records development images installed on the HRTIM PWM-VID
V4.3 Board A after the separate [passive diagnostic trial](../../passive/BENCH.md).
The operator authorized flashing all three development boards. Board A now
runs the [131,536-byte combined live-port C89 image](board-a-live-port-gated.bin),
SHA-256 `22ebc3e56b7df4f4da2e41884039fa4130ace60895967da80c86f66027be4bc3`,
and the identified Pico 2 W runs the
[309,760-byte shape-preserving period/PMBus preview bridge](pico2-period-pmbus-preview-candidate.uf2),
SHA-256 `b6c9039cc15a315902a96c0ff7bfcb05ca247d66c1f05686358a63ded227c041`.
Both passed exact-device programming verification. Board A's
[full-flash readback](board-a-live-port-postflash-validation.json) matches
its pinned image and keeps all 2,028 journal records byte identical, with 20
slots free. The [Python 3.9](physical-live-port-preview-only.json) and
[Python 3.15](physical-live-port-preview-only-py315.json) no-output previews
committed two-step and 32-step HRTIM period plans and compiled a three-event
synthetic PMBus plan. Both left `run_available=0`, `bus_open=0`, Board A safe,
the flash journal unchanged and the output-start request count at zero.
The [four-candidate RAM shape-grid COMMIT](physical-shape-grid-after-live-port.json)
also passed with the same installed images, zero output starts, safe final
status and unchanged journal counts. The [final full ST-LINK readback](board-a-live-port-final-validation.json)
after these tests was byte-identical to the immediate postflash image:
SHA-256 `eb80112643548015ca23af3cfccae3d0a756075a792549281cb446336057ddb7`.
The preceding shape-grid image passed six [no-output COMMIT cases](shape-grid-commit-regression-py39.json),
prevalidating 88 candidate settings and varying all 16 shape-axis field types;
those earlier decoded Pico USB requests also contained no output-start command.
Board B remained silent through a [two-hour watcher](unattended-rule-tim3-20261212T100829Z-2315673f.json),
so this installation has no new LINE, PMBus wire or target-rail waveform qualification.
The earlier
[live Board A-only status](physical-rule-campaign-a-only-readonly.json)
showed the mode inactive, all outputs off and the journal clean.
The previous 86,844-byte candidate's
[Board A-only impossible-trigger case](physical-rule-tim3-no-match-a-only-final.json)
passed with zero output events, a bounded RULE timeout and a complete RAM log.
Its [independent adjudication](physical-rule-tim3-no-match-a-only-adjudication.json)
checked 120 Pico frames, 111 UART operations, every RAM record and two equal
full 512 KiB reads; Python 3.9/3.15 results are byte identical.
The previous offset-admission image passed the same
[no-output case](physical-rule-tim3-no-match-offset-admission.json), with an
unchanged [full flash](board-a-after-offset-no-match-readback-verification.json)
and [independent Python 3.9/3.15 adjudication](physical-rule-tim3-no-match-offset-admission-adjudication.json).

Board B's last verified installation is the [80,584-byte strict-C89 target
emulator](board-b-c89-source-only-candidate.bin). It answered Pico UART and
reported passive immediately before the new Pico installation, then stopped
answering at both 921600 and 115200 baud. Reinstalling the
[previous Pico bridge](pico2-us-watch-candidate.uf2) reproduced the
[same B timeout](pico2-rollback-b-uart-diagnostic.json); the new bridge was
reinstalled and verified again. Board B-dependent new physical captures are
pending a responsive Board B. Its resident-loader CRC is not an independent
full-flash readback. The [prior response-guard checkpoint](../../REVIEW.md)
contains passing targetless positive/negative TIM3 shots and found/exhausted
RAM searches on all three boards. Neither those shots nor the new installation
measured a target rail or common electrical trigger-to-LINE latency. The
unrelated ESP32-S3 was not accessed.

## Image provenance

| Artifact | Size | SHA-256 | Meaning |
| --- | ---: | --- | --- |
| [Current combined Board A application](board-a-live-port-gated.bin) | 131,536 bytes | `22ebc3e56b7df4f4da2e41884039fa4130ace60895967da80c86f66027be4bc3` | Installed via exact ST-LINK; HRTIM period staging and PMBus synthetic preview are linked, but physical RUN is gated |
| [Current Board A full-flash readback](board-a-live-port-postflash-full-512k.bin) | 524,288 bytes | `eb80112643548015ca23af3cfccae3d0a756075a792549281cb446336057ddb7` | [Validation](board-a-live-port-postflash-validation.json) found an exact application prefix and byte-identical 2,028-record journal after programming |
| [Current Pico 2 W bridge](pico2-period-pmbus-preview-candidate.uf2) | 309,760 bytes | `b6c9039cc15a315902a96c0ff7bfcb05ca247d66c1f05686358a63ded227c041` | Installed and `picotool` verified on exact RP2350 A2, retaining shape grid and adding no-output period/PMBus requests |
| [Current no-output preview](physical-live-port-preview-only.json) | Python 3.9 and 3.15 runs | See JSON artifact identities | Two finite period COMMITs and one synthetic PMBus dry run; zero output-start requests, safe final status and unchanged journal |
| [Current shape-grid regression](physical-shape-grid-after-live-port.json) | Four RAM candidates | See JSON artifact identities | No-output COMMIT on both combined images; final safe status and unchanged journal |
| [Current final full readback](board-a-live-port-final-full-512k.bin) | 524,288 bytes | `eb80112643548015ca23af3cfccae3d0a756075a792549281cb446336057ddb7` | [Validation](board-a-live-port-final-validation.json) found it byte-identical to immediate postflash readback after preview and shape checks |
| [Board A preflash readback](board-a-before-dev-full-flash.bin) | 524,288 bytes | `7f0ea7d98596127bdd9ae1ac7b291b297964b9db04583c6d47af6ebd95ef07db` | Full flash backup, including the then-current passive application and journal |
| [Initial Board A development application](board-a-initial-dev-flashed.bin) | 54,376 bytes | `0fdab697aa28a5fa7d0ee5ffd18ad4221775292c076e1695d5e8cc2166408af5` | First `weact_stm32g474ceu6_fi_dev` image programmed at `0x08000000` |
| [Initial Board A postflash readback](board-a-after-dev-full-flash.bin) | 524,288 bytes | `f6ba3463c9e0cb09d0e767cd90094c920a035cab67fb32ba03a4e475f03f834f` | The application prefix matched the initial binary byte for byte; the `0x08070000`–`0x0807ffff` journal matched the preflash backup |
| [Before event fix readback](board-a-before-event-fix.bin) | 524,288 bytes | `0aa2da3f8b40c6710b2fd8338f443e3d597fa52860fff2ada679b766d40b3852` | Backup before the second Board A programming; 945 journal records were present |
| [Installed Board A event-fix application](board-a-event-fix-flashed.bin) | 54,420 bytes | `7f370b15c846dd8f6ffd7b36324624c7e1991b31cb7933e6b8de717ad3afd94b` | Event-tracking correction, programmed and verified through ST-LINK; a later source build may differ before its deliberate installation |
| [After event fix readback](board-a-after-event-fix.bin) | 524,288 bytes | `1fc449ceb53bcaa4b5eac532952c90e583549f75e81445dfab0e3d3973b5cb34` | Application prefix matched the 54,420-byte binary at that stage. All 945 pre-update journal records remained byte-identical; later runs brought this readback to 1,004 used records |
| [Initial Pico 2 W development UF2](pico-fi-dev-flashed.uf2) | 199,680 bytes | `1399ec62a6371fe71caff8078bdcaa11399ce70320be70c1d0f983dace3fa242` | Installed through the identified Pico's BOOTSEL volume before the target emulator work |
| [Board A backup before period-trigger update](board-a-before-period.bin) | 524,288 bytes | `8ac693272931057a28cb22209c4f8d39ee0b5be8449701a4048af1d975dbce17` | Full flash backup with 1,091 sequential CRC-valid journal records; the application prefix matched the prior event-fix image |
| [Earlier Board A period-aware application](board-a-period-pattern-reviewed.bin) | 54,800 bytes | `0bd6663f5ef3246d1ea59a4c5001042934a824a23804c01cffdc6c209a7a9bee` | Earlier strict-C89 Board A build, programmed through the exact identified ST-LINK V2 and verified by OpenOCD; later superseded |
| [Board A readback after period-trigger update](board-a-after-period.bin) | 524,288 bytes | `0e18d1769e3684d7c70185b63118a3cfa64fa0b380f6efab870327eb440381ca` | Independent full-flash readback with an exact application prefix and byte-identical 1,091-record journal region |
| [Earlier Pico 2 W target-simulator bridge UF2](pico-fi-target-sim-reviewed.uf2) | 216,576 bytes | `379ed16474def33bc1c76299a559f46d84077fad445d746ac86f2e0c1f405f45` | Installed after checking USB serial `B182FB16D12053F4`; later verified byte for byte with `picotool` before its replacement |
| [Earlier Board B target-simulator application](board-b-target-sim-reviewed-app.bin) | 77,512 bytes | `1a49b7b15e2862f09a11050456d911b1682a46672eb5065a9f52be4bc50918c1` | Resident-loader update checked every write acknowledgement, full-image CRC, and the exact new identity twice; later superseded |
| [Board A readback after the first connected tests](board-a-after-physical-tests.bin) | 524,288 bytes | `8660fa8f4e403455c42d21c3b69a6b78cba0d6899f3616414dfa8ce6d669a84b` | Application prefix remained exact, the 1,091 pre-update journal records remained byte-identical, and all 1,206 records then present were sequential and CRC-valid; five later repeat cycles appended records |
| [Board A readback after five repeat cycles](board-a-after-repeat-runs.bin) | 524,288 bytes | `7103d11edd97007dc96b337f8176ed0d4d13889909be8944db39d54b41d31f0b` | Independent full-flash checkpoint before the LINE waveform check, with an exact application prefix, all 1,206 prior records preserved, and 1,336 sequential CRC-valid records |
| [Board A readback after the LINE waveform check](board-a-final-full-flash.bin) | 524,288 bytes | `7e373a2eb401aafb04dd89e2f447f457ebe42573c6707fe1adbbc49e5a475392` | Independent checkpoint before the combined trigger/action run: exact installed application, all 1,336 prior records preserved, 1,384 sequential CRC-valid records and 664 free slots |
| [Earlier Board A readback after combined trigger/action run](board-a-final-combined-full-flash.bin) | 524,288 bytes | `5940c23ae0a3d20e08a18069bbd023d54e237bf3adf5f63030bfd95115efd2d0` | Independent full-flash checkpoint: exact earlier application, all 1,384 prior records preserved, 1,415 sequential CRC-valid records and 633 free slots |
| [Previous Board A mixed-rule application](board-a-rule-hash32-reviewed.bin) | 60,684 bytes | `66b72f57a21b48589d4afb2a58ed9c789e51e9ab7cf682de1e7bdcc63d381903` | Strict-C89 Arm build with full-width rule-hash readback and bounded active-campaign ADC conversions |
| [Earlier Pico 2 W development bridge UF2](pico-node-kind-reviewed.uf2) | 229,376 bytes | `c259febc26dca65429d2c8144f1de82d235ad89bffb0fe34841dd95df3ac8ceb` | `picotool` programmed and verified the RP2350 with exact chip ID `b182fb16d12053f4`; later superseded |
| [Previous Pico 2 W development bridge UF2](pico-attempt-capture-reviewed.uf2) | 230,912 bytes | `e9d13d04a36d93b0f61fb4dd8e24c123f036fbc7124335082951f28c122ef3e9` | `picotool` programmed and verified the exact RP2350; added typed Board B attempt readback and extended rule-node validation |
| [Previous Board B attempt-capture application](board-b-attempt-capture-reviewed-app.bin) | 78,664 bytes | `421861e2fac425b6a1dd313f4d56483bb062e6fed5175bf95a4cfc3e1d707ea5` | Resident loader verified all 78,664 image bytes by CRC and running identity; produced the four-candidate TIM2 capture evidence before the later configuration-state fix |
| [Earlier Board B attempt-capture application](board-b-attempt-capture-final-reviewed-app.bin) | 78,680 bytes | `1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab` | Resident loader verified the full-image CRC and running identity; a new emulator configuration clears prior attempt readback; [post-update safe readback](board-b-attempt-capture-final-safe-readback.json) confirms A off and B passive |
| [Board A checkpoint after earlier application update](board-a-after-hash32-full-flash.bin) | 524,288 bytes | `abf23cd6fc9608b16dd84caaf916819d0f74e4c03239a555a2d87c17f4105e89` | [Validation](board-a-after-hash32-validation.json) found the exact 60,684-byte application and all 1,549 pre-update CRC-valid journal records byte-identical, with 499 free slots before the later connected runs |
| [Board A checkpoint after mixed-rule tests](board-a-final-rule-full-flash.bin) | 524,288 bytes | `63db073c9af721ab77068cc9ae231a45d865fcb40383e547f716f980c146bae7` | [Validation](board-a-final-rule-validation.json) found the exact installed application, all 1,549 records from the previous checkpoint preserved, 1,724 contiguous CRC-valid records and 324 free slots before the two-axis search |
| [Board A checkpoint after the two-candidate search](board-a-final-two-axis-full-flash.bin) | 524,288 bytes | `678062b55b14328c5fb138a7a10b6fa214bea876eec4f4f03ef5e397331bcb9c` | [Validation](board-a-final-two-axis-validation.json) found the exact installed application, all 1,724 records from the prior checkpoint preserved, 1,750 contiguous CRC-valid records and 298 free slots before the full-grid search |
| [Pre-capture Board A full-flash readback](board-a-final-full-grid-full-flash.bin) | 524,288 bytes | `2df7359ddc61b15ae868436e8038b8695062c0c401e69760263cb206fc613307` | [Validation](board-a-final-full-grid-validation.json) found the exact installed application, all 1,750 prior records preserved, 1,780 contiguous CRC-valid records and 268 free slots after the full-grid search |
| [Previous Board A rule-run and ADC application](board-a-rule-run-adc-reviewed.bin) | 62,064 bytes | `84484847f282f720c04b50636c0dd62f2b1caaf36fc92254d0f12e62b5b5f726` | Exact-ST-LINK programmed, OpenOCD verified, and independently read back; added bounded passive ADC paths, sampled PWM/SENSE run and geometry rules, and three live event bits |
| [Previous Pico 2 W rule bridge UF2](pico-event-rule-reviewed.uf2) | 230,912 bytes | `9cea17367ce08dd621f105a7c8c96f6427e983235c1f2dd9568137453419c53e` | Exact-serial RP2350 ROM load and `picotool` verification; includes Board B attempt readback and typed rules through kind 15 plus event-mask bits 0–2 |
| [Board A pre-update readback after attempt capture](board-a-before-rule-run-adc-full-flash.bin) | 524,288 bytes | `22362042a78c5b77f3c6379052c9d3117880f43bbb421e6fa34f6946d18d8d6b` | [Validation](board-a-before-rule-run-adc-validation.json) found the previous application and 1,810 CRC-valid records, including the 1,780-record prior prefix |
| [Board A prior post-update readback](board-a-after-rule-run-adc-full-flash.bin) | 524,288 bytes | `47c571995fc4551012913431d4d786b810edd6151ff9b0fde07c480640e97b52` | [Validation](board-a-after-rule-run-adc-validation.json) found the exact then-current application and all 1,810 pre-update journal records byte-identical |
| [Previous double full-flash readback](board-a-post-rule-run-read-a.bin) | 524,288 bytes | `c5220df53c9f794b62d7173b9787dae51a7a9dfe64c4dfd509bbc5ac5c9a2eb9` | Both halted reads matched; [validation](board-a-post-rule-run-validation.json) found all 1,810 prior records preserved and 1,932 contiguous CRC-valid records with 116 free |
| [Previous Board A application](board-a-new-features-reviewed.bin) | 67,076 bytes | `6f3e63868a6833f8904c06d6451f135450c9e7b48e5ce0206ad6c7ab1f3087b4` | Programmed and independently read back through ST-LINK; offset, 16-step pattern and post-action response features |
| [Previous Pico 2 W bridge UF2](pico-new-features-reviewed.uf2) | 242,688 bytes | `511dab762dda09f7c5bc8f7c9e90338e9fea9aae7b5bd82ee9471ae90bffe3ab` | Exact-serial RP2350 ROM load and `picotool` verification; later superseded |
| [Previous double ST-LINK full-flash readback](board-a-post-new-features-second-full-flash.bin) | 524,288 bytes | `dcacf1ab203d24790d334287a110a026253e587caa6f4b575608d81a42fbd49e` | Both halted reads matched; [validation](board-a-post-new-features-validation.json) found 2,028 contiguous CRC-valid records, old 1,932-record prefix preserved, 20 free |
| [Verified journal archive](board-a-journal-epoch0-new-features-archive/manifest.json) | 524,288-byte flash | `f324f38efd7f13093da515786dedb1d8569234f2c1b7445045145dc6bc62912e` archive ID | Archive creation and independent Python 3.9/3.15 verification; journal rotation still requires an independent medium |
| [Previous Board A follower application](board-a-variable-duty-identity-follow.bin) | 69,436 bytes | `1b34face388dcd2fad551ba6ff7babfd4718eb41adcfba8980014982b507f676` | Installed and OpenOCD verified through the identified ST-LINK V2; variable-duty PWM-IN to LINE identity follower added |
| [Previous Pico 2 W bridge UF2](pico2-variable-duty-identity-follow-status-fix.uf2) | 248,320 bytes | `ec24c47e357c4fb58b0fc58c8f49837d28927e65d0b4a7730f2c85caf42a4e22` | Exact-serial RP2350 ROM load and `picotool` verification; accepts the follower's longer live status and STOP reply |
| [Previous double ST-LINK full-flash readback](board-a-post-follow-status-fix-second-full-flash.bin) | 524,288 bytes | `b8bbecf9e8de2c9b75c6f604a9dce1005943003d4c089fd1e61f85005e43373c` | Both halted reads matched; [validation](board-a-post-follow-status-fix-validation.json) found the exact application at that stage and the byte-identical 2,028-record journal, 20 free |
| [Previous Board A extension application](board-a-variable-duty-extend-tight-bound-source-only.bin) | 69,880 bytes | `0f7b86b9283a0055c0c6a7e29a2ab973dae0a7fcad4219600db517e922446bde` | Earlier installed image; bounded fixed positive high-time extension added to variable-duty follower |
| [Previous Pico 2 W extension UF2](pico2-variable-duty-extend-tight-bound-source-only.uf2) | 248,832 bytes | `267b89d270ed7cb7104ef2e45dfc147abc43e5b60528be00771876ca94fdc8c8` | Earlier exact-serial RP2350 ROM installation with typed extension command/readback |
| [Previous double ST-LINK full-flash readback](board-a-post-extend-400-second-full-flash.bin) | 524,288 bytes | `0410dad51a4606209dbed006c6be2f5efe2010368772360c230864a970e345f8` | Both halted reads matched; [validation](board-a-post-extend-400-validation.json) found the exact prior application and byte-identical 2,028-record journal, 20 free |
| [Previous Board A diagnostic application](board-a-fi-diag-unsigned-crc-reviewed.bin) | 72,380 bytes | `7e5cfee206999fbb83176b2fd9987a76621191bbe439b90654ad30dea90cff23` | Earlier exact ST-LINK installation; retained follower and added disarmed raw SENSE recording with full unsigned CRC readback |
| [Previous Pico 2 W diagnostic bridge](pico2-fi-diag-candidate.uf2) | 258,048 bytes | `4d49a7fb2c2ed2ed2f2ee8a2f8210ad28c8f342d2bc603769475b5540f83e00b` | Earlier exact-chip RP2350 ROM load and `picotool` verification; typed ordered pages and independent `FAD1` CRC check |
| [Previous double ST-LINK full-flash readback](board-a-fi-diag-final-full-flash-second.bin) | 524,288 bytes | `208c442a58804d8bf053b6be3454c73ec87195344b8b93661de04945e4d66a86` | Both halted reads matched; [validation](board-a-fi-diag-final-validation.json) found the exact earlier application and byte-identical 2,028-record journal, 20 free |
| [Earlier Board A RAM-campaign application](board-a-ram-unwired-source-candidate.bin) | 73,284 bytes | `e29011d0d9fb2b0ede5f41401dec9037ed3efcc64ab61b8ea2179bb84fb9c856` | Exact-ST-LINK installation and two matching full-flash reads; explicit unwired SRAM campaign path retains all prior fault and diagnostic functions |
| [Previous Pico 2 W RAM-campaign bridge](pico2-ram-campaign-candidate.uf2) | 260,608 bytes | `ee23669710643bf73462281ad927a8473516e4bee8aa837da9370a2cb7ae790e` | Earlier exact-chip RP2350 ROM load and `picotool` verification; typed RAM campaign calls and provenance checks |
| [Earlier Pico 2 W WATCH bridge](pico2-watch-line-candidate.uf2) | 270,848 bytes | `96e7a53780a9284b6ab91425a52dcf5d3c628ccb458838f25aaeee3ea3d1f2a0` | [Exact-chip ROM identification](pico2-watch-line-preflash-rom-info.log), [picotool verified install](pico2-watch-line-install.log), typed Board B LINE WATCH, and safe A/B [post-install readback](physical-ram-post-watch-install-safe-readback.json) |
| [Post found/exhaust ST-LINK full-flash readback](board-a-after-ram-found-exhaust-full-flash.bin) | 524,288 bytes | `e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5` | Matches both post-install reads byte for byte; [validation](board-a-after-ram-found-exhaust-validation.json) found the exact current application and unchanged 2,028-record journal, 20 free |
| [Post-mixed-rule ST-LINK full-flash readback](board-a-after-ram-mixed-rule-full-flash.bin) | 524,288 bytes | `e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5` | Matches the installed application and every journal byte; [validation](board-a-after-ram-mixed-rule-validation.json) found 2,028 contiguous CRC-valid records and 20 free slots |
| [Post-WATCH ST-LINK full-flash readback](board-a-after-ram-watch-full-flash.bin) | 524,288 bytes | `e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5` | [Validation](board-a-after-ram-watch-validation.json) found the exact Board A application and all 2,028 CRC-valid journal records byte-identical with 20 slots free |
| [Archived Pico V7.8 recovery UF2](pico-v78-archived-recovery.uf2) | — | `10c764df5e54970ce0dff011371c3bbc9f490d8bc04d1ad50185734adc7b75c9` | Recovery copy from the archived release, not an installed-flash readback |
| [Earlier Board A TIM3 image](board-a-tim3-urs-ccm-uart-safe-candidate.bin) | 81,652 bytes | `e220b7866693f410ddd21951734fc764324317017474a63e57f1a425b75ae996` | Strict C89 optional TIM3 build, UART admission fix, CPU-only CCM log, verified ST-LINK install and two targetless duty directions |
| [Earlier Pico 2 W bridge](pico2-us-watch-candidate.uf2) | 277,504 bytes | `e44256e9758635c6140021a1a07b5c7ce0d64a85dedbd9f040a721d447356494` | Exact-chip `picotool` verified install; typed bounded TIM3 shot admission and Board B LINE WATCH |
| [Earlier Board B UART CRLF image](board-b-uart-crlf-candidate.bin) | 79,208 bytes | `a7e46f3be8bef9d2933e1f22393f67e53ae1b289fa256d1e833c8a7b3fac6c85` | [Resident loader report](board-b-uart-crlf-install.json) verified full-image CRC and running identity twice; [post-update physical regression](physical-us-three-pulse-up-after-b-uart-crlf.json) passed |
| [Previous Board A RULE-to-TIM3 image](board-a-rule-tim3-campaign-candidate.bin) | 86,844 bytes | `285d7f17a10738c412f116be83936125eaad34d9ef5c1adaad1200839a476523` | Exact ST-LINK install, independent application/journal readback, passing no-output physical case |
| [Previous Board A offset-admission image](board-a-rule-tim3-offset-admission-candidate.bin) | 86,856 bytes | `bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e` | Independently reviewed strict-C89 rebuild, exact ST-LINK install and full readback; journal byte unchanged |
| [Previous Pico 2 W US campaign bridge](pico2-us-campaign-bridge-candidate.uf2) | 286,720 bytes | `f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3` | Exact RP2350 A2 verified install, typed Board A US campaign commands; B UART currently silent |
| [Current Board A connected shape-grid image](board-a-connected-shape-grid-c89-source-only.bin) | 100,680 bytes | `3cc327a2ef62e964bd0477721fc3c5caabd102572b262ee59033cde61a484aa6` | Exact ST-LINK install and [full readback](board-a-shape-grid-final-validation.json); all 2,028 journal records byte unchanged; six COMMIT-only cases passed |
| [Current Pico 2 W shape-grid bridge](pico2-shape-grid-source-candidate.uf2) | 303,616 bytes | `0a1c23f3e71304ab34b78b0ad20fcedbbbb32d463d3141dac58dd995fd52c5f1` | Exact RP2350 A2 chip ID and `picotool` programmed/verified install; Board B UART remains silent |
| [Last verified Board B strict-C89 image](board-b-c89-source-only-candidate.bin) | 80,584 bytes | `171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310` | Resident-loader write/full CRC and identity verification; source rebuild matched installed hash, current UART nonresponse unresolved |
| [Post-TIM3-shot Board A full-flash readback](board-a-after-tim3-urs-shots-full-flash.bin) | 524,288 bytes | `7e4e45f923bb402d6bc11fef251552cfa96f8848f04b8441bd02cc7631e5d41a` | [Validation](board-a-after-tim3-urs-shots-validation.json) found the exact current app and byte-identical 2,028-record journal, 20 free slots |

The [initial OpenOCD programming log](board-a-program.log) and
[readback log](board-a-readback.log) identify the ST-LINK V2J37S7 and STM32G4
target. The [earlier bridge identities](bridge-identities.txt) document the
old Board B `connected_b_v61` stage. The
[event-fix log](board-a-event-fix-program.log),
[period-update log](board-a-period-program.log), and
[independent period readback](board-a-period-readback.log) record those
Board A updates. The previous [Board A programming log](board-a-rule-hash32-program.log),
[full readback](board-a-after-hash32-full-flash.bin), and
[journal validation](board-a-after-hash32-validation.json) record that
application update. The [mixed-rule checkpoint](board-a-final-rule-full-flash.bin)
and [validation](board-a-final-rule-validation.json) cover the first later tests;
the [two-axis checkpoint](board-a-final-two-axis-full-flash.bin) and
[validation](board-a-final-two-axis-validation.json) cover the first two-axis search;
the [full-grid readback](board-a-final-full-grid-full-flash.bin) and
[validation](board-a-final-full-grid-validation.json) cover that search. The
[previous Board A programming log](board-a-rule-run-adc-program.log),
[post-update readback](board-a-after-rule-run-adc-full-flash.bin), and
[previous double-read validation](board-a-post-rule-run-validation.json) cover
the new rule/ADC image and live rule cases. The
[previous Pico programming log](pico-event-rule-program.log) records verified
installation on the exact RP2350 serial.
The [Pico programming log](pico-node-kind-program.log)
records verified programming followed by application reboot for the previous
Pico image. The [capture-stage Board B loader log](board-b-attempt-capture-update.log)
records the 78,664-byte CRC-verified update. The
[latest archived Board B loader log](board-b-attempt-capture-final-update.log)
records the subsequent 78,680-byte CRC-verified image and exact application
identity. The [historical post-update safe readback](board-b-attempt-capture-final-safe-readback.json)
confirms A off, B passive and the journal then unchanged at 1,932 used/116 free.
[Previous Board A programming](board-a-new-features-program.log),
[previous Pico programming](pico-new-features-program.log),
[post-run validation](board-a-post-new-features-validation.json), and
[A/B safe readback](final-new-features-safe-readback.json) document the
previous installation and 2,028-record checkpoint. The
[follower Board A installation](board-a-variable-duty-install.log),
[follower Pico installation](pico2-follow-status-fix-install.log),
[double full-flash validation](board-a-post-follow-status-fix-validation.json),
and [safe status](follower-final-independent-safe-readback.json) document that
earlier follower installation. The
[earlier Board A extension installation](board-a-variable-duty-extend-install.log),
[earlier Pico extension installation](pico2-variable-duty-extend-install.log),
and [its double full-flash validation](board-a-post-extend-400-validation.json)
document that checkpoint. The
[previous Board A diagnostic installation](board-a-fi-diag-unsigned-crc-install.log),
[previous Pico diagnostic installation](pico2-fi-diag-install.log),
[previous double full-flash validation](board-a-fi-diag-final-validation.json),
and [previous independent safe status](fi-diag-final-independent-safe-readback.json)
document that fault/diagnostic installation without journal rotation. The
[current Board A installation](board-a-ram-unwired-install.log),
[current Pico installation](pico2-watch-line-install.log),
[post-run full-flash validation](board-a-after-ram-found-exhaust-validation.json),
and [post-Pico safe readback](physical-ram-post-pico-install-safe-readback.json)
document the later RAM campaign stage.
[Pico staged readback](pico-staged-update-readback.json) and
[Board B post-update status](board-b-after-update-status.json) record the
three-board identities and off states. [Board B loader log](board-b-target-sim-update.log)
records 77,512 bytes verified by CRC before GO. Pico UF2 installation has
USB identity and `picotool` verify evidence, not an independent full-flash
readback. The journal is an
append-only prefix across campaigns; the whole region changes when new
records are appended.

Two additional halted, read-only ST-LINK full-flash snapshots were taken
after the 1,780-record checkpoint. Both matched that checkpoint byte for
byte. Their verified [epoch-zero retention archive](board-a-journal-epoch0-archive/manifest.json)
and the [journal retention procedure](../JOURNAL_ARCHIVE.md) preserve the
complete application and journal before any future rotation. Board A was
reset into the application afterward; the [post-read status](board-a-journal-epoch0-post-read-safe.json)
confirmed LINE and PA4 off, Board B passive, and 268 journal slots free.
No journal erase was performed.

## Bounded physical checks

1. [Idle readback](bench-status-after-flash.txt) showed Board A disarmed,
   `out=0`, `dac_on=0`, `flt=0`, PA9/PA10 high; Board B was high impedance,
   passive, with no source lease active.
2. The [SENSE predicate setup](clone-predicate-config.txt) accepted
   `outside 900 1100 50` and committed a two-candidate sweep while outputs
   stayed off. This checked the configuration path only.
3. The [PWM sequence setup](pwm-pattern-config.txt) committed three
   high-time steps with the outputs off. The subsequent
   [missing-input run](pwm-pattern-timeout.txt) ended with timeout error 7,
   zero output events, `dac_on=0`, `armed=0`, `out=0`, and `flt=0`.
   A cleanup cancel issued after the terminal timeout was rejected; the
   final off-state readback remained valid.
4. The [post-run journal](board-a-journal-after-pattern-timeout.bin) held
   860 sequential CRC-valid records. The first 834 preexisting records
   remained byte-identical. Its SHA-256 was
   `d3eed8aea021b89cb9b7f16bef6605367b108120d16dc1d997682a312e686312`.
5. A [one-step matching PWM pattern](physical-pattern-match.json) completed
   one finite PA4 DAC campaign attempt with `trig_n=1`, two scheduled action
   events, error 0, and no trigger loss. This ran on the first development
   image. The final Board A readback was disarmed with LINE and DAC off; Board B
   returned to high impedance with its source lease inactive.
6. With Board B supplying a stable PWM-IN carrier, a
   [three-step nonmatch](physical-pattern-reject.json) processed 607,082
   periods and timed out with error 7, zero attempts, zero output events and
   zero capture loss. Both boards returned to the same off/passive states.
7. An [eight-step matching pattern](physical-pattern-eight-step.json) on the
   corrected image completed one attempt with `trig_n=8`, two scheduled action
   events, error 0 and zero trigger loss. Board A ended disarmed with LINE
   and DAC off; Board B ended high impedance and passive with its source
   lease inactive.
8. The [outside-range SENSE run](physical-sense-outside-exhaust.json) used a
   constant Board B 1000 mV DAC S stimulus. Board A's `outside 900..1100`
   predicate exhausted two signed-shift candidates, read 998 mV at the end,
   and logged a terminal result without a fault. Both boards returned to
   their off/passive states.
9. The [at-least SENSE run](physical-sense-at-least-found.json) used the same
   stimulus. Board A's `at_least 900` predicate stopped after its first
   candidate, reading 999 mV, with final A/B outputs off. An earlier attempt
   reached the same physical found state, but a Pico status query rejected a
   UART reply and invalidated its A session. A fresh identified Pico session
   independently read Board A's completed found result and safe state before
   this clean rerun. The earlier failed host transaction has no raw capture,
   so its cause is unresolved.
10. The [at-most run](physical-sense-at-most-exhaust.json) exhausted two
    candidates against `at_most 900`, reading 988 mV. The
    [inside run](physical-sense-inside-found.json) stopped on the first
    candidate against `inside 900..1100`, reading 1001 mV. Both ended with
    the outputs off. Together with items 8–9, all four predicate modes were
    exercised on the targetless fixture.
11. The [Board B target-response emulator run](physical-target-sim-campaign.json)
    watched Board A's LINE timing and requested DAC S at 1000 mV until its
    second matching window, then at 1300 mV. Board A's internal SENSE result
    records read 1001 mV after candidate one and 1305 mV after candidate two;
    its 1200–1400 mV predicate stopped the autonomous sweep on candidate two.
    Board B reported two windows, a latched response and zero capture loss.
    Board A's six RAM run records matched its six new flash run records after
    20 flash configuration records. Cleanup returned both boards to off and
    passive states. The readings are internal and not externally calibrated.
12. The first [period-aware match attempt](physical-pattern-period-match-initial-failed.json)
    timed out safely with zero attempts and events because the test script
    reused Board B's prior compare value 4030; the observed high time was 132
    ticks, outside the intended 70–95-tick window. Its failure record remains
    available. The script now sets Board B's 8059-count period and 2418-count
    compare explicitly before starting.
13. The corrected [three-step period match](physical-pattern-period-match.json)
    used 70–95 high ticks and 240–260 period ticks at each step. Board A
    observed high 82 and period 252 ticks, completed one bounded action with
    two scheduled events and zero trigger loss, then returned off. The
    [period rejection](physical-pattern-period-reject.json) retained the
    matching high-time window but required period 300–320 ticks; Board A
    observed period 252 across 607,453 processed input periods, timed out
    with error 7 and zero attempts or output events, and returned off. Board B
    returned passive after both cases.
14. The [post-pattern full-flash readback](board-a-after-physical-tests.bin) and
    [journal validation](board-a-after-physical-tests-validation.json) show
    an exact 54,800-byte Board A application prefix, the 1,091 prior records
    retained byte for byte, and 1,206 sequential CRC-valid records with 842
    free. Nine new period-window configuration records carry flags
    `0xffd0`–`0xffd2`. The [post-pattern three-board status](final-safe-readback.json)
    shows Board A disarmed with LINE and PA4 off and Board B passive with
    its source lease inactive.
15. Five more [bounded target-emulator searches](physical-target-sim-repeat-summary.json)
    passed consecutively, with each cycle recorded in
    [01](physical-target-sim-repeat-01.json),
    [02](physical-target-sim-repeat-02.json),
    [03](physical-target-sim-repeat-03.json),
    [04](physical-target-sim-repeat-04.json), and
    [05](physical-target-sim-repeat-05.json). Board A stopped after candidate
    two and Board B counted two matching windows in every cycle. Each ended
    with Board A off and Board B passive, and each appended 26 campaign
    records. The journal's reported used count advanced from 1,206 to 1,336.
    The [post-repeat full-flash readback](board-a-after-repeat-runs.bin) and
    [validation](board-a-after-repeat-runs-validation.json) independently
    confirmed an exact application prefix, all 1,206 prior records intact,
    1,336 sequential CRC-valid records and 712 free slots.
16. The [independent LINE waveform run](physical-line-waveform-capture.json)
    completed a one-attempt finite PWM duty campaign with state 4, error 0
    and two action events. Board B captured 202,505 LINE periods over 300 ms
    with zero missing, extra, overflow or gap counts. Its reported period
    extrema were 1,476,470–1,488,235 ps and high-time extrema
    735,294–917,647 ps. The last 16 raw periods were 251–252 TIM2 ticks,
    with high times 155–156 ticks, at 5.88 ns per tick. The first 32 Board B
    ADC scope codes included zero and values near 2,300 at a nominal 352,941
    ps sample interval; those codes do not establish calibrated LINE amplitude.
    Board A and Board B ended off/passive. Two setup attempts are retained:
    [missing fresh A status](physical-line-waveform-capture-initial-rejected.json)
    was rejected by the Pico before output, and a
    [too-high ADC threshold](physical-line-waveform-capture-threshold-too-high.json)
    caused the script's scope oracle to fail after a loss-free capture. Both
    also ended off/passive. The [post-waveform full-flash readback](board-a-final-full-flash.bin)
    and [validation](board-a-final-full-flash-validation.json) show the exact
    installed application, all 1,336 prior records preserved, and 1,384
    sequential CRC-valid records with 664 free slots. The
    [post-waveform status](latest-safe-readback.json) confirms Board A
    disarmed with LINE and PA4 off, no fault, PA9/PA10 high, and Board B
    high impedance, passive, DACs off and target simulation inactive.
17. The [combined trigger/action capture](physical-pattern-action-capture.json)
    required three consecutive PWM-IN steps, each with high time 70–95 and
    period 240–260 TIM2 ticks. Board A observed high 83, period 252 and
    `trig_n=3` with zero capture loss. It then completed one finite LINE duty
    attempt with state 4, error 0 and two scheduled events. Board B captured
    202,505 LINE periods over 300 ms with zero missing, extra, overflow or
    gap counts. High-time extrema were 735,294–917,647 ps; the last 16 raw
    pairs were 251–252 period and 155–156 high TIM2 ticks. Its first 32 ADC
    codes contained both zero and values up to 2,323; amplitude is not
    calibrated. Board A and Board B ended off/passive. The journal's live
    status advanced from 1,384 to 1,415 records, leaving 633 free. This
    verifies the combined trigger decision and subsequent output on the
    targetless fixture; it does not measure electrical trigger-to-output
    latency. The [then-current independent full-flash readback](board-a-final-combined-full-flash.bin)
    and [validation](board-a-final-combined-validation.json) confirm the
    exact application, all 1,384 prior records byte-identical, and 1,415
    sequential CRC-valid records with 12 period-window configuration records.
    The [same-stage A/B safe readback](final-combined-safe-readback.json) confirms
    Board A disarmed with LINE and PA4 off, no fault, PA9/PA10 high, and
    Board B high impedance/passive with DACs off, source lease inactive and
    target simulation inactive.
18. On the first mixed-rule development image, exact indexed readback preceded
    output. The [high-only three-step match](physical-pattern-high-only-new-rule-image.json)
    and [period-aware match](physical-pattern-period-match-rule-image.json)
    each produced one finite attempt, two action events and zero trigger loss;
    the [wrong-period rejection](physical-pattern-period-reject-rule-image.json)
    processed 607,261 input periods, timed out and produced zero actions.
    These exercised the new readback gate before the later rule-hash fix.
19. The [eight-axis, two-point LINE run](physical-eight-axis-shape-hash32.json)
    on the then-current Board A application committed eight distinct candidate
    axes and two shape points. It completed one finite attempt with three
    action events. Board B captured 202,505 LINE periods over 300 ms with
    zero missing, extra, overflow or gap counts; the final A/B readbacks were
    off/passive. This is a one-candidate test of schema and actuation, not a
    physical sweep of every axis value.
20. The [mixed PWM/SENSE rule match](physical-mixed-rule-action-hash32.json)
    configured a three-node postfix `PWM high 70–95 ticks AND period 240–260
    ticks AND SENSE 900–1100 mV` expression. Pico verified each indexed
    node, the stage and the full 32-bit hash before RUN. Board A sampled high
    83, period 252 and SENSE 994 mV, matched after one rule sample, then
    completed one LINE action with two events and no trigger loss. Board B
    independently captured 202,505 LINE periods in 300 ms with zero reported
    capture loss. Both boards returned off/passive. The rule uses 1 ms latest
    PWM-period snapshots and does not prove electrical PWM/SENSE coincidence.
21. The [mixed-rule nonmatch](physical-mixed-rule-reject-hash32-repeat.json)
    kept matching PWM but supplied 1,500 mV on Board B DAC S. Board A read
    1,503 mV, processed 607,332 input periods and 870 rule samples, then
    timed out with error 7, zero attempts, zero output events and zero
    trigger loss. It appended a terminal journal record and both boards
    returned off/passive. The SENSE value is Board A's internal reading.
22. The [period-trigger LINE capture](physical-period-rule-image-capture.json)
    matched three consecutive high/period windows, observed high 83 and
    period 252 ticks, completed one finite LINE attempt and ended safely.
    Board B captured 202,505 LINE periods over 300 ms with zero reported
    missing, extra, overflow or gap counts. This confirms trigger decision
    and output in the same run, without an electrical trigger-to-output
    latency measurement.
23. A [two-candidate target-emulator search](physical-target-sim-campaign-hash32.json)
    repeated the response-driven stop after the bounded ADC change. Board B
    counted two matching LINE windows and changed its SENSE stimulus to
    1,300 mV; Board A stopped after candidate two, with six RAM run records
    matching six new flash run records and 20 configuration records. Cleanup
    reported no errors and both boards ended off/passive. The response is
    simulated and does not represent a target rail or MCU outcome.
24. Three retained setup failures did not arm a mixed campaign: the first
    [node readback](physical-mixed-rule-action-rule-image.json) used `kind`
    both as the reply status and node field; the next
    [summary readback](physical-mixed-rule-action-node-kind.json) clipped a
    32-bit hash to 2,147,483,647; the first
    [negative script setup](physical-mixed-rule-reject-hash32.json) omitted a
    required fresh A status query. The installed source now uses `node_kind`,
    emits the full unsigned hash, and performs the fresh query. Each case
    ended before RUN. The first and third evidence files include off/passive
    final A/B readbacks; the second lost its A host session during rejection,
    and a fresh identified session subsequently confirmed A and B safe.
25. The [post-mixed-rule full-flash readback](board-a-final-rule-full-flash.bin)
    and [validator report](board-a-final-rule-validation.json) confirm the
    exact 60,684-byte installed Board A application, all 1,549 records from
    the pretest checkpoint preserved byte for byte, and 1,724 contiguous
    sequential CRC-valid journal records with 324 free. The
    [same-stage A/B safe readback](final-rule-safe-readback.json) confirms Board A
    disarmed with LINE and PA4 off, no fault, PA9/PA10 high and the wired
    protection state restored; Board B is high impedance and passive with
    DACs off and its source lease inactive.
26. The [two-axis response-driven search](physical-two-axis-target-sim.json)
    configured `baseline_code` 2048 and 2096 and `delta_code` 480 and 512,
    for four bounded candidates. Board A executed candidate indices 0 and 1,
    then stopped when Board B's simulated response requested 1,300 mV on
    SENSE. The two executed candidates varied the baseline while delta stayed
    at 480; the early stop did not exercise the 512-code delta candidates.
    The run verified both encoded axes, the attempt indices, 20 configuration
    records and six RAM/flash campaign records, advancing the journal from
    1,724 to 1,750. It did not independently capture each candidate's LINE
    duty. The [same-stage independent full-flash readback](board-a-final-two-axis-full-flash.bin)
    and [validator report](board-a-final-two-axis-validation.json) show the
    exact installed application, all 1,724 prior records intact, 1,750
    sequential CRC-valid records and 298 free. The
    [same-stage A/B safe readback](final-two-axis-safe-readback.json) confirms
    Board A off and Board B passive with DACs and source lease off.
27. The [full-grid two-axis search](physical-two-axis-full-grid-target-sim.json)
    repeated the four-candidate plan with Board B's simulated success on its
    fourth matching LINE window. Board A attempted indices 0 through 3 in
    the configured order `(2048,480)`, `(2096,480)`, `(2048,512)`,
    `(2096,512)` for `(baseline_code,delta_code)`, then stopped at index 3
    when its SENSE reading entered the stop range. This exercised selection
    of both values on both axes; each candidate's LINE duty was not
    independently captured. The run verified 20 configuration records and
    ten RAM/flash campaign records, advancing the journal from 1,750 to
    1,780. The [latest independent full-flash readback](board-a-final-full-grid-full-flash.bin)
    and [validator report](board-a-final-full-grid-validation.json) confirm
    the exact installed application, all 1,750 previous records intact,
    1,780 sequential CRC-valid records and 268 free slots. The
    [latest A/B safe readback](final-full-grid-safe-readback.json) confirms
    Board A off and Board B passive with DACs and source lease off.
28. The [four-candidate attempt-capture rerun](physical-two-axis-full-grid-attempt-capture.json)
    used the same two-axis grid after updating Board B and Pico. Board B's
    TIM2 independently measured 16 LINE periods for each candidate. The
    mean high times were 155.81, 158.88, 157.88 and 160.75 ticks for
    candidate PWM codes 2528, 2576, 2560 and 2608 respectively; both axes
    produced ordered changes in measured duty. Board B reported four
    matched windows, zero capture loss and a simulated SENSE response on
    the fourth; Board A stopped after candidate index 3. The run checked
    20 configuration records and ten RAM/flash campaign records, advancing
    the Board A UART journal count from 1,780 to 1,810 with 238 free slots.
    Cleanup confirmed Board A disarmed with LINE and PA4 off and Board B
    passive with both DAC outputs off. The
    [attempt-capture regression report](regression-attempt-capture.json)
    anchors the before-run state to a double-read ST-LINK archive and
    rechecks the timing, journal and safe-state evidence. There is no
    after-run independent ST-LINK readback for this specific run.
29. Before replacing Board A, a [full-flash readback](board-a-before-rule-run-adc-full-flash.bin)
    and [validator result](board-a-before-rule-run-adc-validation.json)
    confirmed the previous 60,684-byte application and all 1,810 CRC-valid
    journal records, retaining the 1,780-record earlier prefix. OpenOCD then
    programmed and verified the 62,064-byte rule-run/ADC image. The
    [post-update full-flash readback](board-a-after-rule-run-adc-full-flash.bin)
    and [validation](board-a-after-rule-run-adc-validation.json) found the
    exact application and all 1,810 journal records byte-identical. Pico was
    updated through its exact serial and ROM identity to the matching rule
    bridge UF2, then re-enumerated as `2e8a:000a`.
30. Four [live observation-rule cases](physical-observation-run-rules.py)
    completed on the unchanged targetless bench. A [three-sample SENSE run](physical-sense-run-match-fixed.json)
    matched 993 mV and completed two LINE events; a
    [three-sample PWM run](physical-pwm-run-match.json) matched a latest
    completed PWM-IN period of 83/252 TIM2 ticks and completed two LINE
    events. A [TIM4 new-edge event rule](physical-event-edge-match.json)
    matched on its first 1 ms observation and completed two LINE events.
    The [nonmatching SENSE run](physical-sense-run-reject.json) observed
    1,503 mV for 877 samples, timed out with error 7 and produced zero
    output events. Board A and Board B ended off/passive after each case.
    The first [setup attempt](physical-sense-run-match.json) was rejected
    before RUN because the script omitted a fresh safe A status between
    configuration commands; the script was fixed and rerun successfully.
    These rules operate on sampled observations, not exact adjacent PWM
    carrier cycles or an electrical trigger-to-LINE latency measurement.
31. Two halted ST-LINK [post-rule full-flash reads](board-a-post-rule-run-read-a.bin)
    matched exactly at SHA-256
    `c5220df53c9f794b62d7173b9787dae51a7a9dfe64c4dfd509bbc5ac5c9a2eb9`.
    The [validator](board-a-post-rule-run-validation.json) found the exact
    installed application, the previous 1,810 records intact and all 1,932
    records sequential and CRC-valid, leaving 116 free. The
    [fresh archive](board-a-journal-epoch0-final-rule-run-archive/manifest.json)
    has ID `fd22b0f9fab2dd2fecceb426898c14b99c6c658cc0a236673040ac4cf348a146`
    and passed verification on Python 3.9 and 3.15. The
    [post-read safe query](post-rule-run-safe-readback.json) confirms Board A
    disarmed with LINE and PA4 off and Board B passive. No journal erase
    occurred; long physical campaigns remain capacity-limited.
32. The new journal controller's read-only
    [Tcl RPC acquisition](board-a-tcl-rpc-readonly-acquisition/acquisition.json)
    used the exact ST-LINK V2 serial and OpenOCD 0.12.0. It halted Board A,
    acquired two 512 KiB reads with SHA-256
    `c5220df53c9f794b62d7173b9787dae51a7a9dfe64c4dfd509bbc5ac5c9a2eb9`,
    reset the application and confirmed Board A off and Board B passive.
    The [archive comparison](board-a-tcl-rpc-archive-match.json) matched the
    complete readback to the fresh 1,932-record archive. Its
    [OpenOCD log](board-a-tcl-rpc-readonly-acquisition/openocd.log) shows
    two successful `dump_image` calls and no erase. The
    [rotation procedure](../JOURNAL_ARCHIVE.md) explains why the mounted
    disk-image volume is not an independent backup and why no physical
    journal rotation was performed.

## Offset, pattern and response-rule checkpoint

The earlier Board A image added `FI_CAMP_OFFSET` and an `offset_ms` sweep axis,
`FI_CAMP_PRED_MODE` with exact readback, a 16-step consecutive per-cycle
PWM-IN matcher, and a bounded post-action response expression. Its matching
Pico bridge has corresponding typed commands. These targetless physical runs
used exact Board A/Pico identities, fresh safe-state checks, Board B LINE
capture, flash and RAM record checks, and final output-off checks.

The [16-step high-only run](physical-sixteen-step-high-only-capture.json)
passed, adding 41 flash records (1,932→1,973). Board B independently captured
the finite LINE action after the complete pattern. Varying period bounds
across 16 steps and trigger-to-LINE latency were not measured.

The [offset/predicate raw run](physical-offset-predicate-smoke.json) added
26 records (1,973→1,999): 20 configuration records and six campaign records.
It logged two attempts. The first SENSE result was 999 mV, inside 900–1,100
mV with flags 2 (valid/no match); the second was 1,502 mV, outside with flags
3 (valid/match). Board B logged two attempts, one match, zero capture loss,
and valid LINE capture on both. All six RAM campaign records matched flash;
cleanup left A/B safe. The raw JSON reports `passed:false` solely because
its runner expected `FI_OBS_ANALOG_RANGE` to be 1 rather than the actual enum
value 2. The [offline regression report](regression-new-features.json) pins
the raw evidence hash, revalidates the run, and passes with identical
fingerprint `f8fbec9da932957317936c13d6f10127997b769a4af3e578673f9d5421937d41`
on Python 3.9 and 3.15. The configured offset axis
was read back, but its electrical timing difference was not measured.

The [response-rule run](physical-response-rule-smoke.json) passed, adding
29 records (1,999→2,028). Board A logged SENSE 999→1,301 mV (delta 302 mV)
after Board B simulated 1,000→1,300 mV; Board B independently captured LINE.
The [final safe readback](final-new-features-safe-readback.json) has Board A
disarmed with LINE and DAC off and Board B passive/high-Z with its simulator
off. Two halted ST-LINK full-flash reads agreed; the [validator](board-a-post-new-features-validation.json)
found all 2,028 records CRC-valid and the old 1,932-record prefix unchanged.
The [archive](board-a-journal-epoch0-new-features-archive/manifest.json) has
ID `f324f38efd7f13093da515786dedb1d8569234f2c1b7445045145dc6bc62912e`.
Only 20 journal slots remain. No rotation has occurred: an independent
medium is still required before erase.

## Variable-duty follower installation and physical check

The [targetless follower script](physical-variable-duty-follower.py) ran with
Board B supplying a finite two-level PWM-IN duty modulation. The
[successful report](physical-variable-duty-follower-status-fix.json) records
a Board A 3 ms input/LINE preflight, finite 2 s follower lease, explicit
STOP with cause 1, and safe final A/B readbacks. Board B's 170 MHz timer
captured 101,253 GPU periods and 101,255 LINE periods in separate 150 ms
windows, with zero missing, extra, overflow or gap counts. Their mean
periods both measured 1,481,433 ps; GPU high-time extrema were
329,411–588,235 ps and LINE extrema 364,705–641,176 ps. Separate paired
100 ms captures measured GPU-to-LINE rising-edge delays of 64.705–76.470 ns
and falling-edge delays of 105.882–123.529 ns, also with zero reported
capture loss. These are digital edge measurements on the targetless rig.

The retained [first report](physical-variable-duty-follower.json) says
`passed:false`. Its host postcheck imposed a fixed-duty period bound on the
falling-edge capture, although duty transitions naturally widened
falling-to-falling intervals. Pico prematurely issued STOP during a read-only
Board B status query and rejected a later valid Board A STOP reply during
cleanup. The first run's 11.8–17.6 ns paired delays likely measured the
V4.3 passive bypass after that STOP, not active HRTIM following. A
[fresh identified readback](follower-after-failed-smoke-safe-readback.json)
confirmed Board A output off, Board B passive and the journal unchanged
before Pico validation and the host check were corrected. The successful
run then confirmed all 2,028 flash records unchanged, with 20 free slots.
Two halted ST-LINK full-flash reads agreed at SHA-256
`b8bbecf9e8de2c9b75c6f604a9dce1005943003d4c089fd1e61f85005e43373c`;
the [validator](board-a-post-follow-status-fix-validation.json) found the
exact 69,436-byte Board A application and byte-identical journal.

The follower implements identity routing only, with bounded preflight and
edge-presence/lease checks. It does not enforce every live duty/period
envelope, add a voltage shift or arbitrary shape, or log each follower
cycle. Sequential source/LINE distributions and sampled edge delays do not
prove equality for every carrier cycle. No target rail or MCU outcome was
measured.

## Positive high-time extension and lease checks

The retained extension mode `FI_CLONE_FOLLOW_EXTEND_UNWIRED` holds LINE
high for a fixed positive number of HRTIM counts after each observed PWM-IN
falling edge. The [successful 400-count comparison](physical-variable-duty-extend-400-refresh.json)
ran separate identity and extension cases with a changing-duty PWM source.
Board B measured a 73,610 ps increase in mean GPU-to-LINE falling-edge
delay against the 73,529 ps extension expected from 400 HRTIM counts.
The mean rising-edge delay changed by −19 ps. Both cases' paired edge and
LINE captures reported zero missing, extra, overflow or gap counts; Board A
stopped explicitly, A/B ended off/passive, and the flash journal stayed at
2,028 records with 20 free slots. The measurements show a fixed digital
high-time extension on this targetless fixture; they do not establish a
voltage increase or decrease at any regulator or MCU rail.

The retained [first extension report](physical-variable-duty-extend-400.json)
has `passed:false`. Its runner let Board B source-status freshness age beyond
500 ms during serial captures, and Pico issued STOP before the runner's
planned stop. A [fresh identified safe readback](extend-after-failed-smoke-safe-readback.json)
confirmed Board A output off, Board B passive and journal 2,028/20 before
the runner was corrected and the successful comparison rerun.

The separate [normal lease test](physical-variable-duty-lease-expiry.json)
requested a 100 ms extension lease and waited 180 ms on the host. Board A
reported `active=0`, `out=0`, `cause=2`, and 66,548 observed source edges;
the final A/B readbacks were safe and the journal was unchanged. This tests
software-tick lease expiry; it does not prove that an independent watchdog
would stop LINE after a stalled tick. Two halted ST-LINK full-flash reads
agreed at SHA-256
`0410dad51a4606209dbed006c6be2f5efe2010368772360c230864a970e345f8`.
The [validator](board-a-post-extend-400-validation.json) found the exact
69,880-byte Board A application and byte-identical journal.

The extension still lacks per-cycle live input-envelope enforcement and an
independent physical target-rail measurement. Neither mode implements a
negative duty shift for arbitrary changing PWM-IN or an arbitrary voltage
shape. Whole-program MISRA compliance is unassessed.

## Active-image SENSE recorder and combined-image regression

The previous Board A image introduced the [disarmed-only `FI_DIAG` recorder](../../board-a/firmware/fault/FI_DIAG.md),
which the current image retains.
It stores 2–32 raw ADC3 SENSE codes at 10–100 ms intervals in SRAM, with
configured low/high code thresholds, actual millisecond ticks and a CRC-checked
paged readback. The [host reader](../../board_a_host/docs/ACTIVE_FI_DIAG.md)
derives threshold events and waveform statistics, applies report filters and
compares complete recordings with explicit code and tick tolerances. This is
distinct from the earlier `PAD1` passive trial and cannot resolve a short
glitch or measure target-rail voltage.

The initial [Board B SENSE-step capture](physical-active-diag-sense.json)
passed with 32 samples at 40 ms spacing: eight below code 600 and 24 above
code 800 as Board B DAC S changed from 800 to 1,400 mV. Its Board A CRC was
`1338352073`, all four pages were accepted by Pico and the journal stayed at
2,028 used/20 free. The first [repeat](physical-active-diag-sense-repeat.json)
completed the capture but failed final page verification because Board A
printed `2147483647` for a CRC above the signed 32-bit maximum. The
[failure analysis](diag-repeat-crc-failure-analysis.json) reconstructs the
actual CRC `2937270609` from all 32 raw samples. Pico rejected the mismatch;
an [independent postfailure readback](diag-repeat-failed-safe-readback.json)
found Board A off, Board B passive and the journal unchanged. The failure
remains in the record.

Board A's diagnostic `id` and `crc` replies were changed to the existing
full unsigned formatter, then rebuilt under strict Arm C89 and independently
reviewed before reflash. The [first corrected capture](physical-active-diag-sense-unsigned-fix.json)
passed with CRC `1094296054`; its
[repeat](physical-active-diag-sense-unsigned-fix-repeat.json) passed with CRC
`4150454448`, above the signed 32-bit maximum. Both captured 32 samples and
ended with A off/B passive and no journal writes. The
[physical regression report](physical-active-diag-regression-py39.json) passed
with a five-code limit and one-millisecond jitter limit: observed maxima
were three codes and zero milliseconds. Python 3.9 and 3.15 generated
byte-identical regression reports. A
[zero-tolerance comparison](physical-active-diag-regression-zero-tolerance.json)
correctly reported the three-code deviation. The
[filtered report](physical-active-diag-filtered-py39.json) selected the 24
high-level samples and logged one `threshold_above` event; its Python 3.15
output was byte-identical.

The [combined-image PWM follower regression](physical-variable-duty-extend-after-fi-diag.json)
also passed. Board B measured a 73,624 ps mean falling-edge shift for a
73,529 ps requested extension, with a −13 ps mean rising-edge difference,
zero reported capture loss, safe A/B cleanup and unchanged journal. Two
halted final ST-LINK full-flash reads matched SHA-256
`208c442a58804d8bf053b6be3454c73ec87195344b8b93661de04945e4d66a86`;
the [validator](board-a-fi-diag-final-validation.json) found the exact
72,380-byte application and all 2,028 prior journal records byte-identical.
The [final readback](fi-diag-final-independent-safe-readback.json) found
Board A off, the volatile recorder empty after reset and Board B passive.
The full Python suite passed 351 tests on Python 3.9 and 351 tests plus
100 subtests on 3.15. The Board A strict C89 build, native sanitizer,
formatting and selected static-analysis gates passed. No formal MISRA
certification, whole-program stack proof or calibrated analog measurement
has been completed.

## Volatile Board A campaign storage

The [RAM campaign mode](../../board-a/firmware/fault/RAM_CAMPAIGNS.md) stores
the complete configuration, attempt and terminal journal in Board A SRAM.
It requires the literal unwired acknowledgement `1`, a clean flash status,
an empty 128-record RAM buffer, safe output and PA10 state, and capacity for
all records before the first attempt. The [Board A installation log](board-a-ram-unwired-install.log),
[Pico installation log](pico2-ram-campaign-install.log), and
[post-installation readback](board-a-ram-unwired-postinstall-validation.json)
identify the reviewed applications. The exact Pico RP2350 A2 chip ID was
`0xb182fb16d12053f4`; the unrelated ESP32-S3 was not accessed.

The [found run](physical-ram-campaign-found.json) swept four PWM duty
candidates on LINE. Board B captured all four LINE attempt windows and
raised its simulated SENSE response from 1,000 to 1,300 mV only on the fourth;
Board A stopped with state 3, attempt index 3, error 0 and two scheduled
action events for the final candidate. The
[exhausted run](physical-ram-campaign-exhausted.json) used the same grid
while Board B withheld the response; Board A ended with state 4 after all
four candidates. Both runs reported zero Board B capture loss, safe final
Board A and Board B states, and 30 downloaded RAM records: 20 configuration
records plus one campaign, four start, four result and one terminal record.
The records are preserved in the raw JSON evidence files; a Board A reset
erases its SRAM copy.

After both runs, a halted full-flash read matched both post-installation
reads at SHA-256
`e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5`.
The [post-run validator](board-a-after-ram-found-exhaust-validation.json)
found the exact installed 73,284-byte application and a byte-identical
2,028-record CRC-valid flash journal, still with 20 free slots. Board B's
response was simulated through wired SENSE; these runs did not connect a
target MCU, measure a target rail or calibrate duty code to voltage. The
RAM path has a source-based stack estimate with approximately 756 bytes of
remaining headroom in its deepest reviewed campaign call chain, not a
formal whole-program bound.

## RAM mixed PWM/SENSE trigger adjudication

The [source runner](physical-ram-mixed-rule.py) configured three nodes:
PWM-IN high time in 70–95 TIM2 ticks, period in 240–260 ticks, and SENSE in
900–1,100 mV. A postfix AND rule required all three sampled conditions.
Board B supplied the PWM-IN carrier and either matching 1,000 mV or
nonmatching 1,500 mV SENSE. Both cases reserved 33 configuration records in
Board A's volatile 128-record journal, avoiding further flash writes.

Two matching [raw captures](physical-ram-mixed-rule-match-capture.json) and
[repeat captures](physical-ram-mixed-rule-match-capture-reviewed.json)
observed Board A state 3, error 0, two output events and SENSE 1,001 mV.
Board B independently measured 405,013 LINE periods in each 600 ms window,
zero reported capture loss and maximum high time 917,647 ps versus a passive
baseline of 447,058 ps. Their raw `passed:false` remains: the finite capture
oracle rejected one 794,117 ps shortened handoff period in the first run and
one 1,752,941 ps lengthened handoff period in the second. These anomalies
preclude a clean per-cycle carrier claim. The matching
[recovery](physical-ram-mixed-rule-match-capture-recovery.json)
downloaded all 37 RAM records: 33 configuration records and events
`[1, 2, 3, 5]`, with contiguous sequence numbers, a successful terminal
and safe Board A/Board B readback.

The [nonmatch raw run](physical-ram-mixed-rule-reject.json) observed Board A
state 6, error 7 after its 900 ms trigger timeout, zero output events, and
405,012 LINE periods with no high-time excursion or reported capture loss.
Its raw `passed:false` was a Pico A session expiry during final cleanup after
the core checks; a fresh [exact-ID recovery](physical-ram-mixed-rule-reject-recovery.json)
downloaded all 35 RAM records, events `[1, 5]`, and found both boards safe.
The [offline adjudicator](regression_ram_mixed_rule.py) pinned and checked
the raw reports, transport CRCs, record order, safe recoveries and
full-flash readback. Its [Python 3.9 report](physical-ram-mixed-rule-adjudication-py39.json)
and [Python 3.15 report](physical-ram-mixed-rule-adjudication-py315.json)
are byte-identical at SHA-256
`58a23ef354fa0b026d028dc488215be8e293657de5f239b1e1f5552ae7eb139b`.
Both qualify targetless action on match and no action on nonmatch while
preserving each raw failure. The [full-flash validator](board-a-after-ram-mixed-rule-validation.json)
found the 73,284-byte installed application exact and all 2,028 journal
records byte-identical and CRC-valid, with 20 slots free. No target MCU or
rail was connected. The aggregate capture does not establish every carrier
cycle or electrical trigger-to-output latency; `FI_LOG?` returns decoded
fields, so its RAM CRC bytes cannot be recomputed offline.

## RAM mixed-rule transition WATCH

The [reviewed Pico bridge](pico2-watch-line-candidate.uf2) adds typed Board B
`WATCH LINE` capture after Board A reports an active RAM campaign. The
[physical matching run](physical-ram-mixed-rule-match-watch.json) passed with
Board B stimulating PWM-IN and SENSE and a 500 ms Board A action delay. The
trigger-centered capture reported `tpos=1023`, 2,048 snapshot pairs and zero
missing, extra, overflow or gap counts. The host downloaded 1,153 raw
period/high pairs starting at snapshot offset 895, covering the action and
the return to passive bypass while staying within Pico's request budget.

The first 128 retained high times had a 126-tick median before action. The
action occupied 674 carrier periods at 155–156 high ticks; the sum of those
periods was 169,766 TIM2 ticks, or 998.624 µs at 170 MHz. After Board A
disarmed, the final 128 periods had a 76-tick high-time median, matching the
pre-run passive bypass. One period at the action-to-bypass handoff measured
273 ticks; it remains in the raw report. The run downloaded 37 contiguous
RAM records: 33 configuration records followed by events `[1, 2, 3, 5]`.
Board A ended off and Board B passive. The
[ST-LINK validation](board-a-after-ram-watch-validation.json) found the
73,284-byte Board A application exact and all 2,028 flash journal records
byte-identical with 20 free slots; a [later safe readback](physical-ram-post-watch-final-safe-readback.json)
confirmed both boards after reset.

This targetless capture resolves a selected LINE duty transition and its
handoff anomaly. It does not measure a target MCU or rail, electrical
trigger-to-LINE latency on a shared timebase, or every carrier cycle over the
whole campaign. The Board B WATCH firmware has no independent capture
timeout if Pico loses power; the Board B source lease still bounds its own
outputs and Board A retains its finite action lease.

The standalone [C89 microsecond schedule](../../board-a/firmware/fault/MICROSECOND_SCHEDULE.md)
uses a 1 µs deadline representation and validates the three-pulse
351 µs delay, −60 µs offset, 198 µs width and 150 µs gap example at
291/489, 639/837 and 987/1185 µs. Native sanitizer, Arm C89 and C11 builds,
format and selected static checks passed, and an independent source review
found no arithmetic or state defect in the tested core. It is not linked
into the installed image, flashed or timed electrically. The timer driver,
bounded output cutoff and physical latency check remain open.

The [ten-case regression manifest](regression-ten-cases.json) reports 10/10
named physical cases passing. It checks the hashes and outcomes of their
archived evidence, that stage's 1,780-record flash validation, and its
safe A/B readback; three cases used an earlier development image and seven
used the then-current image. This is a review of those physical runs, not ten
additional executions. The earlier [eight-case](regression-rule-campaigns.json)
and [nine-case](regression-nine-cases.json) manifests remain as checkpoints.
The final manifest identifies 46 intermediate journal records outside its
case-to-case record comparisons; the full-flash validator still checks all
1,780 records for contiguity, sequence and CRC.

These tests establish Board A's input-pattern decisions, finite action and
response-driven stopping on this development fixture. Board B's response is
simulated; no target rail, regulator input or MCU outcome was measured. The
campaign tests do not quantify trigger-to-output latency, independently measure the
short PA4 waveform, or establish whole-program MISRA compliance. The
[passive PAD1 reports](../../passive/README.md) analyze saved recordings
offline; the installed image publishes separate `FAD1` diagnostics and does
not publish PAD1 samples.
