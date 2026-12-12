# Board A: capabilities, limits and benchmarks

Board A is the WeAct STM32G474CEU6 on the V4.3 Perma-Proto. This file describes it as it stands on the bench on
2026-12-08: only the step 9 leads are fitted, and `fw/dut_bus.bin` version 2 is loaded. It was compiled from the V4.3
design, board A's firmware, the bench report of 2026-12-07/08, the single-step measurements of 2026-12-08 and the
datasheets. No new measurements were taken for it.

## 0. How to read this file

Every number has a basis tag in brackets:

| Tag | Meaning |
|---|---|
| `[measured X11 2026-12-07/08]` | A bench reading from `reports/bench_run_2026-12-07.txt`. Its runs are on 2026-12-07 and 08, with appendices A (first full run, unfiltered), B (G/H re-run), C (final programs, unfiltered), D (final L/I/R/P, unfiltered) and E (final G/H/A with trip filter 5). The latest run is quoted unless another is named. The default conditions are in 8.0. |
| `[measured fine.json 2026-12-08]` | The single-step files `fine.json`, `fine2.json` and `fine3.txt`, kept with the scripts that made them in `reports/raw/2026-12-08/`. Test X46 repeats the measurement. |
| `[datasheet DS12288 T60 p.135]` | A manufacturer document, with table or section and page. Section 11 gives the names. |
| `[design page43.txt:241]` | The V4.3 page's own value, calculation or estimate. `[E]` in the page means an estimate. The line numbers refer to the plain-text dump of `hrtim-pwmvid-v4.3/src/page43.html`. |
| `[firmware hrpwm.c:46-50]` | What the code in `fw-src/` does. `hrpwm.c`, `comp.c`, `adc.c`, `inst.c` and `uart.c` are in `common/`; `main.c` is `dut/main.c`. |
| `[derived: ...]` | My own arithmetic, shown in the tag or next to it. |

Terms used:
- "Tester": the second WeAct.
- "Count": one HRTIM step at prescaler 0, 183.8 ps.
- tHRTIM: one 170 MHz clock, 5.88 ns.
- PER: the period in counts.
- "Rail" (when talking about SENSE): the voltage at the SENSE terminal, before the ÷2 divider.
- "1.8 V rail": U2's output.

---

## 1. Short answers

### 1.1 What voltages we drive, generate and manipulate

Board A sends one signal to a card: LINE. LINE is a logic signal with exactly two commanded levels: 0 V and the 1.8 V rail
from U2 [datasheet SCES382M §6.5; design page43.txt:446]. Nothing in between can be commanded. Measured on the bench:
- Driven by board A: 1.860-1.866 V high, 0.001-0.004 V low [measured V14 2026-12-07/08].
- Passing the GPU signal through: 1.835-1.840 V high, 0.000-0.001 V low [measured V04, V06 2026-12-07/08].

Board A manipulates timing, not level: the period and the falling edge of each pulse, in 184 ps steps [firmware hrpwm.c:10-12,23; datasheet DS12288 T59 p.134]. A voltage appears only as an average, duty × 1.8 V, which a PWM-VID regulator turns into the core voltage [datasheet NCP81274 p.12 eq.1-3; MP2888A eq.3].

Inside the board it also generates:
- DUMMY_V: a filtered copy of that average, 0.03-1.56 V [measured V28; derived 1.568 × 0.0119 + 0.0105 and 1.568 × 0.9881 + 0.0105].
- OUT: a 1.71-1.80 V copy of PA8 or of U1, for a scope [measured V33].
- The control line: 0, 1.8 or 3.3 V [design page43.txt:345].
- 3.3 V logic on PA9, PB15 and, in `dut_bus.bin`, PB10 (the SCL lead) [firmware uart.c:19-23; main.c:198].

It measures SENSE (the core rail through a ÷2 divider), LINE, PWM IN, DUMMY_V, the 1.8 V rail and the two bus leads, with its ADC and comparators.

With a firmware change it could also put an analog voltage on PB1 (the SDA lead), PB11, PA8 and PB12 through its op-amps: 0.1 V to VDDA − 0.1 V at ≤500 µA [datasheet RM0440 T204 p.778; DS12288 T80 p.164]. It can never do that on LINE.

### 1.2 Voltage ranges (details in section 4)

| Quantity | Range |
|---|---|
| LINE, driven | 0 V or 1.8 V [datasheet SCES382M §6.5]. 1.835-1.866 V high and ≤4 mV low measured [measured V04, V14]. |
| LINE, averaged | 0.02-1.78 V at 675 kHz, in 0.22 mV steps [derived: 1.805 V × 96/8059 = 0.0215 V; 1.805 × 7963/8059 = 1.7835 V; 1.805 V / 8059 = 0.224 mV]. At 21.25 MHz only 0.68-1.13 V, in 7.05 mV steps [derived: 1.805 × 0.375 and 1.805 × 0.625; 1.805 / 256]. |
| On a card | The regulator maps duty to voltage between a minimum and a maximum that the card sets. The V4.3 page's reference GA100 profile is 317 mV + duty × 978 mV, which is 0.12 mV per count at 675 kHz [design page43.txt:690, "for scale only"]. Its absolute window is 0.4-1.1 V [design page43.txt:670]. |
| DUMMY_V | 0.03-1.56 V, 0.195 mV per count [derived from V28]. |
| SENSE | Read 0-6.6 V on the rail scale (ADC range 0 to VDDA through ÷2) [derived: 2 × 3.3 V]. The project rule caps it at 4 V [CLAUDE.md:81]. |
| SENSE trip | Four fixed levels, 0.606/1.212/1.818/2.424 V nominal [datasheet DS12288 T20 p.87 × scaler × 2]. |
| PWM IN | −0.5 to 3.6 V absolute [datasheet SCES382M §6.1]. U3 switches at 0.84 V rising and 0.94 V falling [measured X16]. |
| Bus leads | −0.3 to 4.0 V absolute [datasheet DS12288 T14 p.82]. |

### 1.3 How fast we respond to a signal

The response is in nanoseconds, not picoseconds. 184 ps is edge **placement** resolution: where the timer puts an edge it
has already scheduled. It is not a reaction time.

| Path | Measured | Datasheet |
|---|---|---|
| PWM IN → U3 → LINE (pass-through) | 13.39 ns rising, 15.61 ns falling, at 0.9 V [measured X11 2026-12-07/08]. This includes the tester's comparator path; U3's own share is not isolated. | U3 tpd 0.7-2.5 ns at 1.8 V, 30 pF [datasheet SCES382M T6.7]. |
| Over-voltage on SENSE → COMP5 → HRTIM fault → PA8/PA9 → U1 off, U3 on → LINE handed back | 70 ns unfiltered (filter 0), 123 ns with filter 3, 164-176 ns with filter 5 [measured X36, X40, V23 2026-12-07/08]. Each figure includes about 20 ns of the tester's own comparator, an unmeasured figure. | Comparator pin to HRTIM pin: 16 ns typical, 31 ns maximum [datasheet DS12288 T60 p.135]. Buffer enable ≤2.6 ns, disable ≤3.1 ns [datasheet SCES382M T6.7]. |
| A comparator as a fast external event (COMP → EEV1-5 → PA8), e.g. reacting to a GPU edge | Not built (firmware change). | 19 ns typical, 31 ns maximum [datasheet DS12288 T61 p.135]. |
| A digital pin as fault input (PB10, PB11, PB0, PC10) | Not built. | 9 ns typical, 20 ns maximum: the fastest path on the chip [datasheet DS12288 T60 p.135]. |
| External event in synchronous mode (EEV6-10, or to keep 184 ps pulse width) | Not built. | 62 ns typical, 76 ns maximum, with 5.88 ns jitter [datasheet DS12288 T62 p.136]. |
| Firmware main loop: MOD changes, lease, GPU-stale check | MOD changes the compare at most once per 1 ms [firmware hrpwm.c:56-64; main.c:13]. The GPU-stale check trips between 6 and 16 ms (nominal 10 ms) [measured X34; firmware main.c:211]. | |
| Watchdog | 50 ms [firmware main.c:173]. The time to hand back after a hang was never timed. | |
| Serial command and answer | 2.0 ms median, 5.2 ms worst [measured X02 2026-12-07/08]. | |

So the fastest guaranteed-by-datasheet reaction is 9,000 ps typical (digital fault pin, unused). The fastest
measured full chain on board A is 70,000 ps (SENSE step to LINE handed back, unfiltered) [measured X36]. No minimum
latency is given in any datasheet [datasheet DS12288 T60-T62].

### 1.4 Can we hold a fixed voltage and add (or subtract) ~180 ps of higher (or lower) voltage?

No 184 ps pulse or excursion can exist at LINE or at the rail:
1. **The timer cannot make one.** Set and reset inside the same 5.88 ns clock give no pulse at all. The shortest pulse is 1 tHRTIM = 5.88 ns, and 184 ps placement holds only for pulses longer than 3 tHRTIM = 17.6 ns [datasheet RM0440 §28.3.7 p.923-924]. The firmware keeps every compare 96 counts (17.65 ns) from either end of the period [firmware hrpwm.c:46-50].
2. **LINE cannot show one.** It has only two levels [datasheet SCES382M §6.5]. Its 20-80 % edges take 7.55-8.39 ns on the bench [measured X11 2026-12-07/08], from 66-69 Ω of series resistors and about 67 pF [derived: τ 150 ns / 2247 Ω]. A pad edge alone takes up to 1.7-3.3 ns [datasheet DS12288 T56 p.131]. The narrowest commanded pulse (17.65 ns) arrives as 18.88-19.05 ns high or 17.05-17.12 ns low [measured fine.json 2026-12-08].
3. **The rail cannot follow one.** The regulator averages the PWM. In the MP2888A, for example, the PWM-VID filter is an RC of 10.4-655 µs or a slew of 0.12-125 mV/µs (50 mV/µs typical maximum), and its reference DAC has 6.25 mV steps [datasheet MP2888A DVID eq.8-9, EC "DAC"]. The CMP 170HX's regulator is not known [design page43.txt:513,751].

What is possible:
- **Move an edge by 184 ps.** One high pulse 184 ps longer or shorter. The waveform then differs from the unshifted one only inside that edge's 7.5-8.4 ns transition. It is a displaced edge, not a separate pulse.
- **Measured step:** through U1 at 675 kHz, 0.1816-0.1855 ns per count (single counts, four runs) and 0.1838 ns per count over 400 counts [measured X31 2026-12-07/08]. Through U3, 167-190 ps per count at 0.675-21 MHz [measured fine.json, fine2.json 2026-12-08].
- **Effect on the average, if held:** one count changes it by 1.805 V / PER: 0.224 mV at 675 kHz, 0.66 mV at 2 MHz, 7.05 mV at 21.25 MHz [derived]. On the reference GA100 mapping it is 0.12 mV of core voltage per count at 675 kHz [design page43.txt:690].
- **For one period only:** the change is an area of 1.805 V × 0.184 ns = 0.33 V·ns on LINE, or about 0.978 V × 0.184 ns = 0.18 V·ns of reference [derived]. Through a first-order filter of τ that is a peak of about area/τ: 17 µV at τ = 10.4 µs and 0.27 µV at τ = 655 µs [derived, using the MP2888A RC range]. That is far below the 6.25 mV DAC step of that part.
- **Today:** changes land at most once per 1 ms (about 675 periods at 675 kHz) [firmware hrpwm.c:56-64]. A single-period change needs per-period compare updates by burst DMA, a firmware change; whether the DMA keeps up at high PWM frequencies is not stated by ST [datasheet RM0440 §28.3.23 p.984-986].
- **Finer than one count on average:** `MOD DITH` alternates two adjacent counts once per ms. Half a count measured +88 ppm of duty (62 ppm expected; one count is 124 ppm at 675 kHz) [measured V26 2026-12-07/08].

---

## 2. Board A in one diagram

```
 3.3 V (WeAct 3V3) --W17--> U2 MCP1700 1.8 V --> 1.8 V RAIL: VCC of U1, U3, U4; R5/R5B pull-ups; RB1 1k bleeder;
                                                  C2 C3 C4 C5 C7; RT1 2.2k --> PB12 (ADC1_IN11)

 PWM IN (A56) ---+-------------------> U3.A     U3.Y --RS1A 22R--+--RS1B 47R--+------------------> LINE (G47)
 GPU / tester    |                     U3.OE = PT_EN             |            |
                 +--RS5 2.2k-- GND                               |            +--RS7 2.2k--> PA1  COMP1, ADC12_IN2, TIM2
                 +--RBP 2.2k ------------------------------------+            |
                 +--RS2 2.2k--> PA7  COMP2, ADC2_IN4, TIM4, TIM2              |
                                                                              |
 PA8 (HRTIM1 CHA1) ---> U1.A    U1.Y --R4 33R-- BUFO --SW4--[GPU]----R6 33R---+
   |                    U1.OE = OE_N            |          [DUMMY]--R8 270R-- DUMMY_V --+-- C6 1uF, RD1 2.2k to GND
   |                                            |                                       +-- PA0  COMP3, ADC12_IN1
   +--R1 220R--SW1--[PASSIVE] DIV node (R2 270R to GND)
                    [ACTIVE]  R3 10k to GND
 OUT (G32) = SW2 centre:  [PASSIVE] DIV node     [ACTIVE] BUFO

 PA9 (HRTIM1 CHA2, active low) --SW3--[ARM]-- OE_N = U1.OE, U4.OE; R5 10k + R5B 2.2k to 1.8 V (1.80 k together)
                                      [SAFE]-- open
 U4.A tied to 1.8 V;  U4.Y --> PT_EN = U3.OE;  RS4 1k PT_EN to GND

 SENSE (A36) --RS3 2.2k--+--> PB13  COMP5 -> HRTIM FLT6 (trip), ADC3_IN5
                         RS6 2.2k to GND
 SCL lead (I6) = PB10 direct  --RI1 2.2k--> PB0   COMP4, ADC1_IN15
 SDA lead (I9) = PB1  direct  --RI2 2.2k--> PB11  COMP6, ADC12_IN14
 Not led out: PA10 (interlock in), PB15 (heartbeat), PC10/PC11 (standard serial), NRST, control line, DUMMY_V, 1.8 V rail
```
Sources: [design netlist.txt:37-211; parts.csv; wires.csv; page43.txt:207-243].

The signal paths:

| # | Path | When active | Basis |
|---|---|---|---|
| P1 | Pass-through: PWM IN → U3 → RS1A + RS1B (69 Ω) → LINE | The control line is high or floating: SW3 at SAFE, MCU in reset, or firmware passive | [design netlist.txt:133-140,170-176] |
| P2 | Board A drive: PA8 → U1 → R4 → SW4 (GPU) → R6 (66 Ω) → LINE | Armed, with SW3 at ARM and SW4 at GPU | [design netlist.txt:81-106,155-164] |
| P3 | Bypass: PWM IN → RBP + RS1B (2.247 kΩ) → LINE | Always present; never switched | [design netlist.txt:137-140; derived 2200 + 47 Ω] |
| P4 | Dummy: U1 → R4 → SW4 (DUMMY) → R8 → DUMMY_V (1 µF, 2.2 kΩ) | Armed with SW4 at DUMMY | [design netlist.txt:142-153] |
| P5 | Read-backs: LINE → RS7 → PA1; PWM IN → RS2 → PA7; SENSE ÷2 → PB13; 1.8 V rail → RT1 → PB12; DUMMY_V → PA0; bus leads → PB0/PB11 | Always | [design netlist.txt] |
| P6 | Hand-back: COMP5 (SENSE) or COMP3 (DUMMY_V) → HRTIM fault → PA8 low, PA9 high → U1 and U4 off → RS4 pulls PT_EN low → U3 drives | On a trip, with no code involved | [firmware hrpwm.c:25-26; main.c:24-41; design page43.txt:625] |
| P7 | Control: PA9 → SW3 → OE_N → U1, U4 → PT_EN → U3 | ARM/disarm | [design netlist.txt:112-131] |

---

## 3. Terminal by terminal

### 3.1 LINE (hole G47, ground G-LINE in the top − rail at row 47)

| Item | Detail |
|---|---|
| Role | The PWM-VID signal to the regulator. It is board A's only output to a card. |
| Direction | Output (U3 or U1), read back by board A. |
| What drives it | **U3** (pass-through): 69 Ω + U3's output resistance [design netlist.txt:133-140]. **U1** (armed, SW4 at GPU): 66 Ω + U1's output resistance; the design estimates about 80 Ω at the terminal [design page43.txt:240,439-442]. Back-calculated from V15: 106-108 Ω [derived: R = s × 2247 / (1 − s), s = 0.04485-0.0457]. **Always** also PWM IN through RBP + RS1B = 2.247 kΩ [derived]. |
| What reads it | PA1 through RS7 2.2 kΩ: COMP1 (0.91 V by default, or 100-3200 mV from DAC3), ADC1/2 input 2, the TIM2 edge timer, and HRTIM EEV4/EEV6 via COMP1 [firmware main.c:59-66; comp.c:13-30; datasheet RM0440 T223 p.887]. On the bench, the tester's COMP2 and ADC. |
| Normal levels | 0 V / the 1.8 V rail [datasheet SCES382M §6.5]. |
| Measured, pass-through | High 1.835-1.840 V, low 0.000-0.001 V, 1 % of samples at a middle level [measured V04, V06 2026-12-07/08]. Overshoot 4.8 mV (6.5 mV in App A); undershoot 0 [measured X17]. X17 is a 7-sample median through the ADC, so the true overshoot is unknown. |
| Measured, armed | High 1.860-1.866 V (p99); single samples to 1.93-2.01 V (spikes after edges, true amplitude unknown); low 0.001-0.004 V; 0.5-0.75 % of samples at a middle level [measured V14, finding 3.2]. |
| Measured, other states | **Armed, U1 holding LOW (LEVEL 0), GPU high:** 0.148 V, i.e. 4.485-4.515 % of a nominal 3.3 V [measured V15]. **Armed at SW4 DUMMY (forbidden with a card):** 3.07-3.14 V high on the bypass alone, τ ≈ 150 ns [measured V29]. **Board A unpowered and back-fed through the SDA lead:** 1.505 V (PWM IN low), 2.05 V (undriven), 3.26 V (high); 0.69-0.91 V with the 30 % PWM [measured V36]. **Unpowered with GP0 released:** 0.037 V low, about 2.4 V high [measured finding 3.4]. |
| Four levels while armed | LINE ≈ 0.955 × U1 level + 0.045 × PWM IN [derived from V15]. With a 3.3 V source: 0 or 0.148 V for a low; 1.72 or 1.87 V for a high [derived: 0.955 × 1.805 = 1.724; + 0.148]. |
| Allowed | Never driven from outside (rule 1) [CLAUDE.md:75]. The test windows are 1.62-1.95 V high, ≤0.16 V low (≤0.21 V armed) [firmware demotest_v2.py:33-34,443]. The design health check is within 0.1 V of the rail and of zero [design page43.txt:650]. |
| Absolute max | −0.5 V to VCC + 0.5 V = 2.3 V while a buffer drives it. −0.5 to 3.6 V when both buffers are off or unpowered. ±20 mA continuous absolute, ±8 mA recommended [datasheet SCES382M §6.1, §6.3]. PA1 behind RS7: 4.0 V absolute, VDD + 0.3 V in operation [datasheet DS12288 T14 p.82, T17 p.84]. A short to ground while driven high draws 17-24 mA [derived: 1.8 V / (66 + 10 to 40 Ω)]. |
| Can do now | Pass the GPU signal through. Take over and drive any compare from 96 to PER − 96 counts at 83.05 kHz-21.25 MHz; only 0.1-2 MHz was measured through U1. The falling edge moves in 184 ps steps. `LEVEL 0/1` holds LINE at 0 V or the rail. `MOD STEP/RAMP/TRI/DITH`. Read back its duty, frequency, level and edges [firmware PROTOCOL.md:28-43]. |
| With firmware change | Per-period values (burst DMA). An independent rising edge. Re-timing the GPU's PWM. Prescalers for <83 kHz. PER < 256 (up to 28.3 MHz at 50 % only). Burst and chopper patterns. A trip on LINE itself (COMP1 → FLT4). |
| With hardware change | Another fixed amplitude: U2 at 1.2 or 2.5 V. A variable amplitude: U1 on its own supply. A third (middle) level. Faster edges: R6 and RS1B replaced by links. A fix for the unpowered back-feed. |

### 3.2 PWM IN (hole A56, ground G-PWM in the bottom − rail at row 56)

| Item | Detail |
|---|---|
| Role | The GPU's PWM-VID signal coming in. |
| Direction | Input. |
| What drives it | On a card, the GPU. On the bench, either the tester's HRTIM (PA8 joined with PA5) at 3.3 V push-pull, which board A reads as 3.258 V high [measured finding 3.1], or the tester's DAC G at 0-3.3 V [firmware tester/main.c:181-186]. It must have one source only (rule 2) [CLAUDE.md:77]. |
| Load it presents | U3 input (2.5 pF typical) [datasheet SCES382M §6.5]. RS5 2.2 kΩ to ground: 0.82 mA at 1.8 V, 1.5 mA at 3.3 V [derived]. RBP 2.2 kΩ to the RS1A/RS1B junction: about 0.7 mA into the 1.8 V rail from a 3.3 V high [design page43.txt:290]. RS2 2.2 kΩ to PA7. |
| What reads it | **U3:** switches at 0.836 V rising and 0.941 V falling [measured X16 App D]. Across runs, 0.824-0.840 / 0.940-0.946 V; the 0.824 V comes from an unreported run [measured X16, run3_lirp.log]. Guaranteed only above 1.17 V and below 0.63 V at 1.8 V; no hysteresis; input edges must be faster than 10 ns/V [datasheet SCES382M §6.3]. **PA7 through RS2:** COMP2 (0.91 V default; 1650 mV suggested for 3.3 V edges), ADC2 input 4, the TIM4 edge counter (GPU-stale protection), the TIM2 edge timer, and HRTIM EEV1/EEV6 and FLT1 via COMP2 [firmware main.c:51-58; PROTOCOL.md:41; datasheet RM0440 T223, T228]. Board A's COMP2 reads high from 0.95 V [measured V08]. PA7 sits behind an RC of about 40 ns, inferred from duty readings [measured V09; CLAUDE.md:106-107]. |
| Normal levels | 0 V and the GPU's high: 1.8 V logic on MP2888A-type parts [datasheet MP2888A pin 39]; 3.3 V on the bench. |
| Measured | 3.258 V high [measured finding 3.1]. DAC set to 0.3/1.0/2.0 V read back 0.297/0.997/2.001 V with RS5 loading it [measured X03]. Undriven: 0 V through RS5 [measured V04]. |
| Allowed | 3.3 V allowed (rule 1) [CLAUDE.md:75]. |
| Absolute max | −0.5 to 3.6 V at any VCC, including unpowered (U3 input) [datasheet SCES382M §6.1]. Input clamp current −50 mA maximum (VI < 0). PA7 4.0 V absolute [datasheet DS12288 T14]. |
| Can do now | Pass through. Measure the GPU's duty and frequency (5-95 % right; 2 % and 98 % under-read because 30 ns pulses are shorter than the RC) [measured V09]. Disarm when the GPU stops (PROT GPU) [measured V24, X34]. A DC level from DAC G while armed lifts both LINE levels by 0 to about +0.15 V; this was never measured as a trim (see 7a). |
| With firmware change | PA7 as a stand-in output through RS2 (high only about 1.10 V until U3 switches). React to GPU edges in hardware (COMP2 → EEV1). Re-time the GPU's PWM. Trip on the GPU signal (COMP2 → FLT1). |
| With hardware change | None needed for the above. |

### 3.3 SENSE (hole A36, ground G-SENSE in the bottom − rail at row 36)

| Item | Detail |
|---|---|
| Role | The core-rail sense input: it feeds the over-voltage trip and the rail measurement. |
| Direction | Input. |
| What drives it | On a card, the core rail at a capacitor near the regulator [design page43.txt:517]. On the bench, the tester's DAC S (PA4, buffered DAC1, 0-3300 mV setting) or its 0 → 3.3 V GPIO step for latency tests [firmware tester/main.c:25-43,89]. |
| Load it presents | RS3 2.2 kΩ + RS6 2.2 kΩ = 4.4 kΩ (0.25 mA at 1.1 V) [design page43.txt:243]. |
| What reads it | PB13 through the ÷2 divider (1.1 kΩ source): COMP5 → HRTIM FLT6 (the trip) and ADC3 input 5 [firmware main.c:24-41,62]. RS3/RS6 matching (1 % asked by the design) was never recorded [design page43.txt:505]. |
| Thresholds | 1/4, 1/2, 3/4 and 1 × VREFINT at the pin = 0.606 / 1.212 / 1.818 / 2.424 V nominal on the rail [datasheet DS12288 T20 p.87; derived × 2]. VREFINT is 1.182-1.232 V [datasheet DS12288 T20]. The design's trip band at the 1/2 threshold is 1.13-1.27 V [design page43.txt:749]. Trip filter 0-15: none, or 12 ns to 1506 ns [firmware PROTOCOL.md:39]. |
| Resolution | ADC: 0.8 mV at the pin, 1.6 mV of rail [derived: 3300 mV / 4096 × 2]. |
| Measured | Readings for 0.4-2.0 V applied are within ±6 mV [measured V22]. It still measures after 3.3 V applied (0.046 V with the DAC off) [measured V22]. Board A's own PWM puts ±53 mV on the pin (±2-6 mV with its output held) [measured finding 3.3]. Arming puts a spike of roughly 100-200 mV, 47-94 ns long, on it; this was inferred, never seen [measured finding 3.3]. The 675 kHz PWM IN beside it puts 530-1121 mV single samples on 0.8 V (mean 0.796 V) [measured X03]. Trip levels are in 8.5. |
| Allowed | Nothing above 4 V (rule 5) [CLAUDE.md:81]. The design's reference profile window is 0.4-1.1 V [design page43.txt:670]. |
| Absolute max | PB13 is 4.0 V absolute, VDD + 0.3 V in operation [datasheet DS12288 T14, T17], i.e. 8.0 V / 7.2 V on SENSE [derived × 2]. The ADC/COMP input range ends at 6.6 V on SENSE [derived: 2 × VDDA]. The design: survives 5 V, not 12 V [design page43.txt:748]. |
| Can do now | Measure the rail. Trip at 4 thresholds with any filter. The hand-back is 70 ns (filter 0) to 176 ns (filter 5) [measured X36, X40]. |
| With firmware change | Any trip level through a DAC on COMP5's minus input: DAC4_CH1 or DAC1_CH2, 1.61 mV rail steps [datasheet RM0440 T200 p.769; derived]. An external threshold on PB10 (the SCL lead). A window trip (OPAMP6 follower PB13 → PB11 → COMP6). An ADC analog watchdog → EEV7. A PGA ×2-×64 on the ripple. ADC sampling locked to the PWM phase. |
| With hardware change | 12 V survival: a dual Schottky clamp plus a 3.3 V zener, not designed in detail [design page43.txt:748]. A different RS3:RS6 ratio for another range [derived]. |

### 3.4 OUT (hole G32, ground G-OUT at G35)

| Item | Detail |
|---|---|
| Role | A bench output for a scope. Never connect it to a GPU [design page43.txt:221]. |
| Direction | Output; it must not be driven (rule 1) [CLAUDE.md:75]. |
| What drives it | **SW2 PASSIVE:** the divider node. With SW1 PASSIVE it is PA8 through R1 220 Ω, with R2 270 Ω to ground: 3.3 × 270/490 = 1.82 V high, from about 121 Ω plus PA8's own resistance [derived]. With SW1 ACTIVE only R2 remains, so 0 V. **SW2 ACTIVE:** BUFO, U1's output after R4 33 Ω. Behind it are PA0 through R8 (SW4 DUMMY) or PA1 through R6 + RS7 (SW4 GPU) [design netlist.txt:81-110,142-168]. |
| What reads it | The scope or tester on the bench. With SW2 ACTIVE, also PA0 or PA1 as above. |
| Measured (V33, App C, SW4 at DUMMY, 70 %, 675 kHz) | SW1 and SW2 PASSIVE: 1.76 V high, duty 0.69974-0.69982, high time 0.17-0.25 ns short of the compare value. SW1 PASSIVE, SW2 ACTIVE, armed: 1.799 V, +0.73 ns. SW1 and SW2 ACTIVE, armed: 1.707 V, +0.82 ns. Off levels: 0.049-0.098 V [measured V33 2026-12-07/08]. |
| Absolute max | SW2 ACTIVE: U1's output, 2.3 V while U1 drives and 3.6 V while it is off; PA0/PA1 4.0 V [datasheet SCES382M §6.1; DS12288 T14]. SW2 PASSIVE: forcing OUT lifts PA8, which is also U1's A input (3.6 V) [datasheet SCES382M §6.1]. |
| Can do now | Show PA8's raw PWM (184 ps steps, 3.3 V through the divider) or U1's output. |
| With firmware change | OPAMP5_VOUT on PA8 into the 490 Ω divider gives OUT ≤0.135 V: of no use [derived: 500 µA × 490 Ω × 270/490]. |

### 3.5 SCL lead (I6, ground G-BUS in the top − rail at row 7) and SDA lead (I9)

| Item | Detail |
|---|---|
| Role (design) | Probes on the card's I2C/PMBus: listen only by default [design page43.txt:679]. |
| Role (bench now) | The serial link of `dut_bus.bin`. SCL lead = PB10 = USART3 TX, 3.3 V push-pull. SDA lead → RI2 → PB11 = USART3 RX with pull-up. 921600 baud [firmware uart.c:19-23; CLAUDE.md:26-29]. The SDA lead goes to Pico GP0 and the SCL lead to GP1 [wiring_v2.csv:2-4]. |
| Wiring | SCL lead = PB10 directly (no resistor); RI1 2.2 kΩ → PB0 (COMP4, ADC1 input 15, HRTIM FLT5). SDA lead = PB1 directly; RI2 2.2 kΩ → PB11 (COMP6, ADC1/2 input 14, HRTIM FLT4). No pull-ups on board A [design netlist.txt:195-211]. |
| In `dut.bin` | PB1 and PB10 stay analog (reset state). COMP4 and COMP6 run at 1.21 V; `SNIFF` decodes I2C [firmware main.c:67-87,187-189]. The link moves to PC10/PC11, which have no leads here. |
| Measured | 300 commands, 0 lost; 2.0 ms median, 5.2 ms worst [measured X02]. Unpowered, the Pico's idle-high TX on the SDA lead back-feeds board A through RI2 into PB11 [measured V36, finding 3.4]. Bus levels were never measured. |
| Absolute max | PB0, PB1, PB10 and PB11 are TT_a: −0.3 to 4.0 V absolute, VDD + 0.3 V in operation [datasheet DS12288 T14, T17, T12]. 1.8 V or 3.3 V buses only, never 5 V; no isolation, no level shifter; each probe adds about 15-20 pF [E] [design page43.txt:220,486]. |
| Digital thresholds | VIH 2.31 V (tested) / 1.88 V (by design) at VDD 3.3 V, so 1.8 V logic is not guaranteed as a digital high [datasheet DS12288 T54 p.128; derived 0.7 × 3.3, 0.49 × 3.3 + 0.26]. That is why the comparators are used. |
| Can do now | Serial link. |
| With firmware change | Fault inputs: PB10 FLT3, PB11 FLT4, PB0 FLT5, at 9/20 ns; each replaces that channel's comparator source. PB1 as HRTIM SCOUT (94 ns pulse). Analog output from OPAMP3_VOUT on PB1 or OPAMP6_VOUT on PB11. COMP4_OUT on PB1. PB10 as an external threshold for COMP5 (SENSE). TIM2_CH3/CH4 captures [datasheet DS12288 T12-T13; RM0440 T199-T204, T228]. Every one of these collides with the UART and with the Pico on this bench. |
| With hardware change | Leads on PC10/PC11 to free the bus leads for `SNIFF`. A bit-banged master would also need them; the design's rules for it are read commands only and ≤100 kHz [design page43.txt:682-684]. |
| Impossible | A hardware I2C peripheral on these pins: PB0, PB1, PB10 and PB11 have no I2C alternate function [datasheet DS12288 T13 p.73-74]. |

### 3.6 DUMMY_V (internal node; test holes D45, G45, H19/I19 not fitted)

| Item | Detail |
|---|---|
| Role | An on-board stand-in for a regulator's averaging: a rehearsal of rail control and of the rail trip. |
| Path | U1 → R4 33 Ω → SW4 (DUMMY) → R8 270 Ω → node; C6 1 µF and RD1 2.2 kΩ to ground; PA0 direct [design netlist.txt:142-153]. |
| What reads it | PA0 only: COMP3 → HRTIM FLT5 (trip) and ADC1/2 input 1 [firmware main.c:24-41]. Only board A can read it on this bench [CLAUDE.md:48]. |
| Transfer | 1.568-1.571 V × duty + 9-10.5 mV, within 6.0-6.6 mV of a straight line [measured V28]. Calculated: 1.805 × 2200/2513 ≈ 1.58 V × duty [derived; R_U1 = 10 Ω]. |
| Range, step | 0.03-1.56 V at 675 kHz, 0.195 mV per count [derived: 1.568 / 8059]. 0.60-0.99 V at 21.25 MHz [derived]. |
| Dynamics | Rising τ ≈ 0.27 ms (−3 dB at about 580 Hz). Decay through RD1 alone τ = 2.2 ms [derived: 1 µF × 274 Ω; 1 µF × 2.2 kΩ]. Measured 0.001 V 0.1 s after disarm [measured V30]. |
| Ripple | Calculated RC ripple about 2-2.4 mV p-p at 50 % [derived]. Measured spread 52 mV p1-p99 and 79 mV max-min [measured V30]. That spread is mostly pickup or sampling; the true ripple is not measured. |
| Trip | Thresholds 0.30/0.61/0.91/1.21 V [datasheet DS12288 T20 × scaler]. At 0.91 V, the last reading before the trip was 0.861 V with filter 5 and 0.70-0.74 V unfiltered (early) [measured V32]. |
| Absolute max | PA0 4.0 V [datasheet DS12288 T14]. It cannot exceed the 1.8 V rail while U1 is its only source. |
| Can do now | Rehearse duty → voltage, MOD patterns and the trip, with no card (SW4 DUMMY, ARM). |
| With hardware change | A lead at D45, G45 or H19 makes it a slow, finely stepped 0.03-1.56 V source with about 274 Ω output resistance [derived]. |

### 3.7 Control line (OE_N; test hole A27 not fitted)

| Item | Detail |
|---|---|
| Path | PA9 (HRTIM1 CHA2, active low) → W20 → SW3. At ARM it connects to OE of U1 and U4, with R5 10 kΩ and R5B 2.2 kΩ to 1.8 V (1.80 kΩ together). At SAFE it goes nowhere [design netlist.txt:112-126]. |
| U4 / U3 enable | U4's input is tied to 1.8 V. Its output drives PT_EN (U3's OE), with RS4 1 kΩ to ground. With the control line low, PT_EN = 1.8 V and U3 is off. Otherwise RS4 pulls PT_EN low and U3 drives [design netlist.txt:128-131]. |
| Levels | 1.8 V at SAFE or with the MCU in reset; 3.3 V passive at ARM; 0 V armed [design page43.txt:345]. Never measured; there is no lead. |
| Currents | 0.83 mA into the 1.8 V rail with PA9 high at ARM; 1.0 mA sunk by PA9 when armed; 1.8 mA into RS4 when armed [derived: 1.5 V / 1803 Ω; 1.8 V / 1803 Ω; 1.8 V / 1 kΩ]. |
| Timing | Enable ≤2.6 ns, disable ≤3.1 ns [datasheet SCES382M T6.7]. U3 comes back 10-20 ns after U1 lets go [design page43.txt:451-452, E]. Each hand-over leaves 0-2 odd periods [measured X32]. Runts down to one 5.88 ns edge-timer count [measured X38]. |
| Firmware | On a fault, PA9 goes high by hardware. ARM uses the timer's software set. The pin is enabled last, so start-up gives no low pulse [firmware hrpwm.c:25-40]. The ROM bootloader drives PA9 as USART1 TX [design page43.txt:698]. |
| Absolute max | OE inputs 3.6 V [datasheet SCES382M §6.1]. PA9 is FT_fda: min(VDD, VDDA) + 4.0 V [datasheet DS12288 T14]. |
| With firmware change | COMP5_OUT on PA9 (AF8) would hand back at comparator speed without the HRTIM; PA9 is then no longer CHA2 [datasheet DS12288 T13]. |

### 3.8 1.8 V rail (bottom + rail row 2 test point not fitted)

| Item | Detail |
|---|---|
| Source | U2 MCP1700T-1802E/TT from the 3.3 V net; C2 1 µF, C3/C4/C7 100 nF, C5 1 µF; RB1 1 kΩ bleeder; RT1 2.2 kΩ → PB12 [design netlist.txt:64-79]. |
| Spec | 1.764-1.836 V at 25 °C, 1.746-1.854 V over −40 to 125 °C; 200 mA; 2.3-6.0 V in; no adjust pin [datasheet MCP1700 §1.0, product ID]. |
| Measured | 1.804-1.805 V (V02); V28 raw: mean 1.803 V, p1 1.798 V, p99 1.814 V [measured V02, V28]. At 2.5 ADC cycles it read 1.738 V (superseded) [measured finding 3.1]. |
| Loads | RB1 1.8 mA always. Armed adds 1.0 mA (R5/R5B) and 1.8 mA (RS4). Back-feed: up to 0.83 mA from PA9 plus about 0.7 mA from a 3.3 V PWM IN through RBP, about 1.5 mA in all, below RB1's 1.8 mA [derived]. Whether the LDO can sink current is not stated. |
| Role | It sets the amplitude of everything board A and U3 send. |
| Absolute max | Never driven (rule 1) [CLAUDE.md:75]. The buffers' VCC is 0.8-2.7 V recommended and 3.6 V absolute [datasheet SCES382M §6.1, §6.3]. |
| With hardware change | U2 at 1.2 V or 2.5 V; the 2.8-3.3 V versions exceed the buffers' 2.7 V [datasheet MCP1700 product ID; SCES382M §6.3]. |

### 3.9 Pins with no lead on this bench

| Pin | Use now | Could do |
|---|---|---|
| PA10 (C12, hole A12) | Interlock input with pull-up. It reads 1 (no wire), so ARM needs `PROT STATE 0` [firmware main.c:108,197; measured V02]. | Board B / outside interlock, with a lead. |
| PB15 (hole A8) | Heartbeat, 3.3 V push-pull, 500 Hz, silent for 3 s after reset [firmware main.c:198,218]. Never measured. | HRTIM1_CHD2: a second 184 ps output; or COMP3_OUT [datasheet DS12288 T13]. |
| PC10 / PC11 (A16/A17) | Unused in `dut_bus.bin`. In `dut.bin` they carry USART3 [firmware uart.c:19-23]. | PC10 = HRTIM FLT6 pin; PC11 = EEV2 [datasheet DS12288 T12]. The two sources disagree on whether EEV2 is on PC11 on 48-pin parts (section 10). |
| NRST (J20) | Reset button on the WeAct [measured V34]. | Outside watchdog reset, with a lead. |
| Free strips: PA2-PA6, PB2, PC4, PC13 (top); PB14, PC6, PA11, PA12, PA15, PB3-PB7, PB9 (bottom) | Nothing [design model.py:25-28]. | DAC1_OUT1/2 on PA4/PA5, DAC2_OUT1 on PA6; ADC on PA3, PA4, PA5, PB2; HRTIM1_CHD1 (PB14), CHF1 (PC6), CHB2 (PA11); COMP4_OUT (PB14), COMP6_OUT (PC6); fault and event pins PA12, PA15, PB3-PB9 [datasheet DS12288 T12]. The bootloader drives PA2, PA6 and PB14 [design page43.txt:698]. |

---

## 4. All voltage ranges in one table

| Quantity | Range / value | Step | Basis |
|---|---|---|---|
| **Generated or driven by board A** | | | |
| LINE commanded levels | 0 V or the 1.8 V rail | none (two levels) | [datasheet SCES382M §6.5] |
| LINE high, armed (U1) | 1.860-1.866 V p99; samples to 2.01 V | | [measured V14 2026-12-07/08] |
| LINE low, armed | 0.001-0.004 V; 0.148 V when PWM IN is high at 3.3 V | | [measured V14, V15] |
| LINE armed, four levels | ≈0 / 0.148 / 1.72 / 1.87 V | | [derived from V15] |
| LINE average, 675 kHz | 0.0215-1.7835 V | 0.224 mV per count | [derived: 1.805 V × count / 8059] |
| LINE average, 21.25 MHz | 0.68-1.13 V | 7.05 mV per count | [derived: 1.805 × 0.375..0.625; 1.805/256] |
| LINE average, 83.05 kHz | 0.0026-1.802 V | 0.028 mV per count | [derived: 1.805 × 96/65503; 1.805/65503] |
| DUMMY_V | 0.03-1.56 V at 675 kHz; 0.60-0.99 V at 21.25 MHz | 0.195 mV per count | [measured V28; derived] |
| OUT high | 1.76 V (divider), 1.707-1.799 V (through U1, into the dummy) | | [measured V33] |
| OUT off | 0.049-0.098 V | | [measured V33] |
| Control line | 0 / 1.8 / 3.3 V | | [design page43.txt:345] |
| PT_EN | 0 / 1.8 V | | [design netlist.txt:128-131] |
| PA8, PA9, PB15, PB10 logic | 0-3.3 V; VOH ≥ VDD − 0.4 V at 8 mA | | [datasheet DS12288 T55 p.130] |
| Op-amp outputs (firmware change) on PB1, PB11, PA8, PB12 | 0.1 to VDDA − 0.1 V, ≤500 µA | 12-bit DAC3/4 source, 0.8 mV | [datasheet DS12288 T80; RM0440 T204] |
| DAC1/DAC2 pins (hardware change) PA4, PA5, PA6 | 0.2 to VREF+ − 0.2 V buffered (≈0.2-3.1 V), ≥5 kΩ load | 0.8 mV | [datasheet DS12288 T74 p.153] |
| **Passed through** | | | |
| LINE, pass-through | 0.000-0.001 V / 1.835-1.840 V (3.3 V source) | | [measured V04, V06] |
| LINE, bypass only (armed at DUMMY) | up to 3.07-3.14 V high | | [measured V29] |
| **Measured by board A** | | | |
| SENSE (rail scale) | 0-6.6 V range; ≤4 V by rule | 1.6 mV | [derived; CLAUDE.md:81] |
| SENSE accuracy | ±6 mV for 0.4-2.0 V | | [measured V22] |
| PA1, PA7, PA0, PB12, PB0, PB11 at the pin | 0 to VDDA (3.3 V) | 0.8 mV, reported in 3.2 mV p1/p99 bins | [datasheet DS12288 T66; firmware PROTOCOL.md:40] |
| 1.8 V rail reading | 1.803-1.805 V | | [measured V02, V28] |
| VREFINT reading | 1.211 V | | [measured V02] |
| **Threshold ranges** | | | |
| SENSE trip, nominal | 0.606 / 1.212 / 1.818 / 2.424 V | 4 fixed levels | [datasheet DS12288 T20; derived × 2] |
| SENSE trip, measured, filter 5 | 0.585-0.590 / 1.19-1.196 / 1.764-1.802 / 2.369-2.402 V | | [measured V21, X35] |
| SENSE trip with a DAC (firmware change) | 0-6.6 V | 1.61 mV | [derived: 2 × 3300/4096] |
| DUMMY trip, nominal | 0.303 / 0.606 / 0.909 / 1.212 V | | [datasheet DS12288 T20] |
| COMP1 / COMP2 (LINE, GPU) | 0.30-1.21 V (VREFINT fractions) or 100-3200 mV (DAC3) | 1 mV command | [firmware PROTOCOL.md:41; comp.c:13-30] |
| COMP4 / COMP6 (bus, `dut.bin`) | 1.21 V; 0.91 V suggested for 1.8 V buses | | [firmware main.c:67-87; design page43.txt:681] |
| Comparator hysteresis (HYST = 1) | 4 / 9 / 16 mV min/typ/max; the code comment says 10 mV | | [datasheet DS12288 T79; firmware comp.c:8] |
| Comparator offset | −9 to +3 mV | | [datasheet DS12288 T79] |
| U3 switching point | 0.836 V up / 0.941 V down measured; 0.63 / 1.17 V guaranteed | | [measured X16; datasheet SCES382M §6.3] |
| Board A COMP2 on PWM IN | 0.95 V (0.91 V nominal) | | [measured V08] |
| Digital input, VDD 3.3 V | VIH 2.31 V tested / 1.88 V by design; VIL 0.99 V | | [datasheet DS12288 T54; derived] |
| **Bench stimulus (tester)** | | | |
| DAC S / DAC G | 0-3300 mV setting (refused above) | 0.8 mV code | [measured X06; firmware tester/main.c:43] |
| DAC accuracy | −5 to +1 mV | | [measured X03] |
| GPU stand-in | 0 / 3.258 V | | [measured finding 3.1] |
| **Card side** | | | |
| PWM-VID input thresholds | NCP81274 VIH 1.21 V min / VIL 0.575 V max; NCP81610 1.4 / 0.5 V; MP2888A 1.4 / 0.4 V (mid-state 0.9 V typical); uP9512 1.2 / 0.6 V (tri-state 0.9 V) | | [datasheet, via wuvw3a37u.output pwmvid 2] |
| Rail mapping (GA100 reference, for scale only) | 317 mV + duty × 978 mV | 0.12 mV per count at 675 kHz | [design page43.txt:690] |
| Absolute profile window | 0.4-1.1 V | | [design page43.txt:670] |
| Follow rule / slew (design, not in test firmware) | ±25 mV of the GPU's request; 1 mV per ms | ≈ ±206 counts; ≈ 8 counts per ms at 0.12 mV per count | [design page43.txt:671-672; derived 25/0.1214, 1/0.1214] |

---

## 5. Timing

### 5.1 Resolution

| What | Value | Basis |
|---|---|---|
| HRTIM edge step, prescaler 0 | 184 ps typical (1 / (32 × 170 MHz) = 183.8 ps); no min/max, linearity or jitter figure; characterisation only, not production-tested | [datasheet DS12288 T59 p.134; RM0440 T231 p.889] |
| Needs | fHRTIM = 170 MHz exactly (Range 1 boost); at 150 MHz the step is about 208 ps | [datasheet AN4539 T3; derived] |
| DLL calibration | Firmware: CALEN with CALRTE = 12 µs, no initial CAL (the RM asks for CAL first); board A reports `dll=1` | [firmware hrpwm.c:18-20; datasheet RM0440 §28.3.24 p.987; measured V01] |
| Measured through U1 (675 kHz only) | 0.18545 ns single count (runs 0.1816-0.1855); 0.1838 ns per count over 400; nine steps within 30-35 ps of a line | [measured X31 2026-12-07/08] |
| Measured through U3 | 0.1845 ns at 675 kHz (X12); 179.1-183.9 ps at 0.675-10 MHz (edge timer, method error several ps); 166.9 / 179.1 / 189.9 ps at 9.9 / 20.07 / 21.17 MHz (sampler, repeat noise 34-89 ps) | [measured X12; fine.json, fine2.json 2026-12-08] |
| Period step | PER + 1 = 184 ps longer period on LINE at all four tested frequencies | [measured fine.json 2026-12-08] |
| Duty step | 1/PER: 15.3 ppm (83 kHz), 124 ppm (675 kHz), 3906 ppm (21.25 MHz) | [derived] |
| Frequency step at 675 kHz | ≈ 83.8 Hz per count of PER | [derived: 675,014 Hz − 674,930 Hz] |
| Capture / counter read | 5.88 ns: no high resolution on capture | [datasheet RM0440 p.890] |
| Dead-time step | 0.735 ns, up to 48 µs | [datasheet DS12288 T59] |

### 5.2 Frequency range

| Limit | Value | Basis |
|---|---|---|
| Firmware accepts | PER 256-65503 = 83.05 kHz-21.25 MHz | [firmware hrpwm.c:70; derived 5.44 GHz / PER] |
| Board A through U1, measured | 0.1-2 MHz (duty within 0.0005) | [measured V17] |
| Pass-through U3, measured | 0.1-20 MHz (X15); pulses carried at 20.07 and 21.17 MHz | [measured X15; fine2.json, fine3.txt 2026-12-08] |
| Both edges at full resolution | PER ≥ 192: 28.3 MHz, and at that PER 50 % only | [derived: 6 × 5.88 ns = 35.3 ns] |
| Absolute PER minimum | 0x60 = 96 counts: 56.7 MHz, with no duty freedom and no high-resolution pulses | [datasheet RM0440 T232 p.893; derived] |
| Lower frequencies | Prescaler 1-7: 368 ps / 41.5 kHz down to 23.53 ns / 0.65 kHz; the prescaler can only be changed with the timer stopped | [datasheet RM0440 T231] |
| GPIO pad | 120 MHz at 30 pF, 180 MHz at 10 pF | [datasheet DS12288 T56 p.131] |
| Buffer | No guaranteed fmax ("over 250 MHz" at 15 pF) | [datasheet SCES382M §3] |
| PWM-VID regulators | NCP81274 / NCP81610: 400 kHz-5 MHz. MP2888A, uP9512: no frequency figure found | [datasheet NCP81274 T4 p.9; via wuvw3a37u.output] |

### 5.3 Duty range per frequency (firmware: compare 96 to PER − 96)

| f | PER | Duty min-max | One count = duty | One count on the LINE average (1.805 V) | One count on DUMMY_V (1.568 V) |
|---|---|---|---|---|---|
| 83.05 kHz | 65503 | 0.147-99.853 % | 15.3 ppm | 0.028 mV | 0.024 mV |
| 675 kHz | 8059 | 1.19-98.81 % | 124 ppm | 0.224 mV | 0.195 mV |
| 1.0 MHz | 5440 | 1.76-98.24 % | 184 ppm | 0.332 mV | 0.288 mV |
| 2.0 MHz | 2720 | 3.53-96.47 % | 368 ppm | 0.664 mV | 0.576 mV |
| 5.0 MHz | 1088 | 8.82-91.18 % | 919 ppm | 1.66 mV | 1.44 mV |
| 10 MHz | 544 | 17.6-82.4 % | 1838 ppm | 3.32 mV | 2.88 mV |
| 20.07 MHz | 271 | 35.4-64.6 % | 3690 ppm | 6.66 mV | 5.79 mV |
| 21.25 MHz | 256 | 37.5-62.5 % | 3906 ppm | 7.05 mV | 6.13 mV |
| 28.3 MHz (firmware change) | 192 | 50 % only | | | |

All rows are [derived: 96/PER, (PER−96)/PER, 1/PER, 1.805 V/PER, 1.568 V/PER]. Measured duties: 0.0117 at 96 counts and 0.9869 at
98.8 % at 675 kHz [measured V16]. 80 counts gave 9898 ppm (9927 expected) [measured V16].

### 5.4 Pulse limits

| Limit | Value | Basis |
|---|---|---|
| No pulse at all | Set and reset in the same 5.88 ns clock | [datasheet RM0440 §28.3.7 p.923-924] |
| Shortest pulse | 1 tHRTIM = 5.88 ns, or 2 tHRTIM = 11.76 ns, quantised | [datasheet RM0440 §28.3.7] |
| Shortest pulse with 184 ps placement | > 3 tHRTIM = 17.6 ns | [datasheet RM0440 §28.3.7] |
| Firmware shortest commanded pulse | 96 counts = 17.65 ns, high or low | [firmware hrpwm.c:46-50] |
| On LINE (through U3) | 96-count high arrives as 18.88-19.05 ns, low as 17.05-17.12 ns; none lost | [measured fine.json 2026-12-08; X12] |
| Pulse stretch through U3 | +2.25 to +2.32 ns across 5-95 % (0.9 V threshold) | [measured X10, X12] |
| Pulse stretch through U1 | +0.25 ns against the compare value | [measured X30] |
| Pulse stretch at 10-21 MHz (area-equivalent) | +1.5 to +1.7 ns | [measured fine2.json 2026-12-08] |
| Full compare range at 20.07 MHz | 17.65-32.17 ns set → 19.81-33.87 ns on LINE; offset +1.56 to +2.16 ns; slope 178.6 ps per count; worst point of the 8-count sweep 228 ps off a line | [measured fine3.txt 2026-12-08] |
| LINE edges (bench, 20-80 %) | rise 8.11-8.39 ns, fall 7.55-7.66 ns | [measured X11] |
| Hand-over runts | high or low pulses down to one 5.88 ns count; shortest period 52.9 ns (1 in 300, App B) | [measured X38] |

### 5.5 Latencies, measured against datasheet

| Path | Measured | Datasheet / design |
|---|---|---|
| PWM IN → LINE, rising, 0.9 V | 13.39 ns (13.32-13.39 over runs); single values only 11.764 or 17.647 ns | U3 tpd 0.7-2.5 ns [SCES382M T6.7] |
| PWM IN → LINE, falling | 15.61 ns (15.58-15.61) | same |
| Board A's own GPU input → terminal input | 27.9 ns, mostly the different 0.9 V crossing points on 3.3 V and 1.8 V edges behind ≈40 ns RCs [measured X18; derived] | |
| SENSE step → LINE, filter 0 | 70 ns, 20/20 identical, both paths [measured X36 App C, X40] | COMP → HRTIM out 16 / 31 ns [DS12288 T60] |
| filter 3 (47 ns) | 123 ns [measured X40] | |
| filter 5 (94 ns) | 164-176 ns [measured X36, V23] | |
| filters 1, 2, 4, 6-15 | never timed | 12-1506 ns filter [firmware PROTOCOL.md:39] |
| Board A's own share of the 70 ns | about 50 ns, if the tester's comparator is about 20 ns (not measured) | [derived: 70 − 20] |
| Hand-over (enable/disable) | 0-2 odd periods per arm/disarm | ten ≤2.6 ns, tdis ≤3.1 ns [SCES382M T6.7]; U3 back after 10-20 ns [design page43.txt:451-452, E] |
| Digital fault pin → output | not built | 9 / 20 ns [DS12288 T60] |
| Fast external event: pin / comparator | not built | 12/23 ns and 19/31 ns; output frozen 11 clocks (64.7 ns) afterwards; level-sensitive only [DS12288 T61; RM0440 §28.3.8] |
| Synchronous external event | not built | 62 / 76 ns, 5.88 ns jitter; pulse width after an event reset keeps 184 ps with no jitter [DS12288 T62; RM0440 T241] |
| Comparator alone | | 16.7 / 31 ns (100 mV overdrive, 50 pF) [DS12288 T79] |
| GPIO edge | | ≤3.3 ns at 30 pF, ≤1.7 ns at 10 pF [DS12288 T56] |
| Modulation update | once per 1 ms | [firmware hrpwm.c:56-64] |
| GPU-stale disarm | between 6 and 16 ms (10 ms nominal) [measured X34] | [firmware main.c:211] |
| Lease, watchdog, reset hand-back | checked to have happened within 0.05-0.5 s; never timed | 50 ms IWDG [firmware main.c:173] |
| Serial command | 2.0 ms median, 5.2 ms worst [measured X02] | |

### 5.6 Resolution of our instruments

| Instrument | Resolution / limit | Basis |
|---|---|---|
| Edge timer (TIM2, both boards) | 5.88 ns per count. Means over 100k+ periods resolve a few ps. The SD of a steady signal equals pure two-value quantisation (2.136 ns at PER 8059) | [firmware inst.c:65-80; measured X10; derived 5.882 × √(0.84375 × 0.15625)] |
| Edge timer coverage | Gapless to about 1.9-2.0 MHz with one input and 2.27 MHz with two; faster signals in runs of 4096 periods; nothing timed at 19.9 and 21.2 MHz | [measured X05; fine.json 2026-12-08] |
| Edge timer reference error | Several ps (184.7/183.7/180.7/180.8 ps read on PWM IN for 184 ps) | [measured fine.json 2026-12-08] |
| Tester sampler (`SCOPE`) | One sample every 352.94 ns = 1920 counts; folded over PER 8059 it covers one period in 184 ps phase steps. ADC aperture about 59 ns at the shortest setting | [firmware PROTOCOL.md:82; derived 2.5 cycles / 42.5 MHz] |
| Sampler repeatability at 10-21 MHz | 34-89 ps; it cannot resolve single steps there | [measured fine2.json 2026-12-08] |
| ADC | 12 bit, 0.8 mV at the pin; p1/p99 in 3.2 mV bins; 2.5 cycles read 2.4-3.7 % low (superseded) | [firmware PROTOCOL.md:40; measured finding 3.1] |
| ADC speed | Chip: 4.0 Msps at 60 MHz. Firmware clock 42.5 MHz: 2.83 Msps at 2.5 cycles; 2.2 kΩ sources need ≥47.5 cycles for 12-bit accuracy | [datasheet DS12288 T66-T67; firmware adc.c:31; derived] |
| Meter (MET) duty at high f | Counted in 5.88 ns steps: 3 % of a period at 5 MHz, 12 % at 20 MHz | [measured X15 note] |
| Crystals | Board A against the tester: 15-18 ppm | [measured X04, X18, X30] |
| Scope | None used. Edges, ringing and anything under about 10 ns are invisible to the rigs | [design page43.txt:745] |

---

## 6. Absolute limits and extreme capabilities

| Quantity | Hard ceiling | What sets it | Basis |
|---|---|---|---|
| Edge placement step | 184 ps (typical, no guarantee) | HRTIM DLL at 170 MHz | [datasheet DS12288 T59] |
| Shortest pulse | 5.88 ns (quantised); 17.6 ns for 184 ps placement | HRTIM | [datasheet RM0440 §28.3.7] |
| Shortest pulse on LINE, measured | 17.05-19.05 ns | firmware 96-count margin + U3 + RC | [measured fine.json 2026-12-08] |
| Highest PWM frequency | 21.25 MHz (firmware); 28.3 MHz (both edges at 184 ps, 50 % only); 56.7 MHz (PER 0x60, no duty freedom) | firmware; HRTIM | [firmware hrpwm.c:70; derived] |
| Highest frequency on LINE, measured | 21.17 MHz (U3); 2 MHz (U1) | not tried higher | [measured fine2.json; V17] |
| Lowest PWM frequency | 83.05 kHz at 184 ps; 0.65 kHz at 23.53 ns steps | prescaler | [datasheet RM0440 T231] |
| Useful PWM-VID frequency | 0.4-5 MHz on NCP81274/NCP81610 | regulator | [datasheet NCP81274 T4] |
| LINE levels | 0 and VCC; VCC 0.8-2.7 V recommended (3.6 V absolute) | buffer supply (U2) | [datasheet SCES382M §6.3] |
| LINE voltage while driven | 2.3 V absolute (VCC + 0.5) | buffer output | [datasheet SCES382M §6.1] |
| LINE drive current | ±8 mA recommended, ±20 mA absolute; short circuit 17-24 mA | buffer, series resistors | [datasheet SCES382M; derived] |
| LINE edge (bench) | 7.55-8.39 ns 20-80 % | 66-69 Ω × ≈67 pF | [measured X11; derived] |
| Fastest reaction | 9 ns typical, 20 ns maximum (digital fault pin); 16-31 ns (comparator) | HRTIM fault path | [datasheet DS12288 T60] |
| Fastest reaction, measured | 70 ns SENSE → LINE (filter 0) | full chain incl. tester comparator | [measured X36] |
| Single-shot time measurement | 5.88 ns | capture units | [datasheet RM0440 p.890; DS12288 T84] |
| Averaged time measurement | about 1 ps (mean of 100k+ periods); several ps method error | edge timer averaging | [measured X10, fine.json] |
| Duty modulation rate | 1 kHz now; per period with burst DMA (rate unstated by ST) | firmware; DMA | [firmware hrpwm.c:56-64; datasheet RM0440 §28.3.23] |
| SENSE measuring range | 6.6 V (rule 4 V); 7.2 V operating; 8.0 V absolute | PB13 TT_a ×2 | [derived; datasheet DS12288 T14, T17] |
| SENSE survival | 5 V yes, 12 V no | no clamp | [design page43.txt:748] |
| PWM IN | −0.5 to 3.6 V | U3 input | [datasheet SCES382M §6.1] |
| Bus leads, TT_a pins | 4.0 V absolute, 3.6 V operating | STM32 pad | [datasheet DS12288 T14, T17] |
| FT pins (PA8, PA9, PA10, PC10, PC11) | min(VDD, VDDA) + 4.0 V = 7.3 V absolute at 3.3 V | STM32 pad | [datasheet DS12288 T14; derived] |
| Injection current | −5 mA / 0 mA (no positive injection) | STM32 pad | [datasheet DS12288 T15 p.83] |
| ADC rate | 4.0 Msps (12-bit), 6.67 Msps (6-bit); 16-bit by 256× oversampling | ADC | [datasheet DS12288 T66; RM0440 §21.4.29; derived] |
| ADC accuracy | ENOB 10.6 typical; TUE 6.9 LSB max | ADC | [datasheet DS12288 T68 p.143] |
| Internal DAC3/4 | 15 Msps, 1 LSB settling 64-87 ns, no pin | DAC | [datasheet DS12288 T76; RM0440 T183] |
| Op-amp | GBW 13 MHz typical; slew 6.5 or 45 V/µs typical; ≤500 µA | OPAMP | [datasheet DS12288 T80] |
| 1.8 V rail | 1.764-1.836 V at 25 °C; 200 mA | MCP1700 | [datasheet MCP1700 §1.0] |
| Regulator follow speed (MP2888A example) | RC 10.4-655 µs or 0.12-125 mV/µs (50 mV/µs typical maximum); 6.25 mV DAC steps | regulator | [datasheet MP2888A] |
| Regulator protection (NCP81274) | OVP 400 mV over REFIN, UVP 300 mV under, 5 µs; OVP latches. A fast, large downward step could latch it off (inference) | regulator | [datasheet NCP81274 T4 p.7] |

---

## 7. Use cases

Sizes for firmware changes are my estimates: **small** means a few registers plus a command, **medium** a new peripheral
set-up (DMA, events, op-amps) plus tests, **large** new control logic.

### 7a. Works now with the current firmware

1. **Transparent pass-through** of a PWM-VID signal from 100 kHz to 21.17 MHz, measured with a 3.3 V source. Duty and frequency are kept [measured V05, V07, X15, fine2.json], every single period arrives one for one [measured X10, X13, X19], and long gaps are held exactly [measured X14]. Delay is 13.4 / 15.6 ns and pulses are stretched by about +2.3 ns at 675 kHz [measured X10, X11].
2. **Take over LINE** at any duty from 96 to PER − 96 counts and any frequency from 83.05 kHz to 21.25 MHz, with the falling edge in 184 ps steps [firmware hrpwm.c:46-50,70]. Measured from 0.1 to 2 MHz, duty within 0.0005 [measured V17], and 1.2-98.8 % at 675 kHz [measured V16].
3. **Hold LINE at 0 V or the rail** while armed (`LEVEL 0/1`). The change lands on a period boundary [firmware hrpwm.c:7-13].
4. **Duty patterns** at 1 ms steps: `MOD STEP`, `RAMP`, `TRI` [measured V26].
5. **Sub-count average duty** by dithering (`MOD DITH`): +88 ppm for half a count [measured V26].
6. **Hand back** to the GPU by:
   - command (cause 1);
   - lease expiry (cause 2);
   - PA10 interlock (cause 3);
   - SENSE trip (cause 4);
   - DUMMY trip (cause 5);
   - stale GPU signal (cause 6);
   - software reset, watchdog, NRST;
   - SW3 to SAFE, which wins over any firmware state.

   All were checked except PA10 [measured V11, V19, V20, V24, V32, V34, V35; firmware PROTOCOL.md:56].
7. **Hardware over-voltage trip on the core rail** at 0.606/1.212/1.818/2.424 V nominal. It is latched until `FLTCLR` [measured V20]. The hand-back takes 70-176 ns depending on the filter [measured X36, X40].
8. **Measure**:
   - SENSE: 1.6 mV rail steps, ±6 mV measured [measured V22];
   - DUMMY_V, the 1.8 V rail, VREFINT, LINE, the GPU level and the bus leads (`ADC`);
   - frequency and duty (`MET`);
   - every period and edge-to-edge delays with the 5.88 ns edge timer (`CAP`, `DLY`). It is gapless to about 1.9 MHz and resolves a few ps in the mean [measured X18, X39];
   - comparator states (`CMP?`), pin modes (`PINS?`) and memory (`RD`) [firmware PROTOCOL.md].
9. **Rail-control rehearsal on the dummy load**: 0.03-1.56 V in 0.195 mV steps, straight to within 6 mV [measured V28].
10. **Scope output** of PA8's raw PWM or of U1's output on OUT [measured V33].
11. **Serial link** on the bus leads at 921600 baud. The firmware accepts up to 4 Mbaud (untested) [measured X02; firmware PROTOCOL.md:46].
12. **Constant upward offset of both LINE levels while armed**, by putting a DC level on PWM IN from the tester's DAC G. The offset is 0 to about +0.15 V (+9 to +140 mV within the DAC's buffered range). Bench only, with PROT GPU off. U3's input then sits at a middle level, which TI advises against. Never measured as a trim [derived from V15].

### 7b. Needs a firmware change

| Use case | Size | Limits | Basis |
|---|---|---|---|
| **Per-period compare values** (one period 184 ps longer then back, or a stored sequence) via burst DMA or a repetition-event DMA | medium | Values land on period boundaries; ST gives no burst-duration figure; at 21.25 MHz one word per 47 ns is needed; the edge timer verifies periods only up to about 1.9 MHz | [datasheet RM0440 §28.3.11, §28.3.23] |
| **Independent rising edge** (set on CMP2, reset on CMP1) | small | Both edges in 184 ps steps; 17.6 ns minimum pulse; compares ≥ 0x60 | [datasheet RM0440 §28.3.4 Fig.217; firmware hrpwm.c:10-12] |
| **Re-time the GPU's PWM**: reset timer A on the GPU edge (COMP2 → EEV, synchronous mode) and emit each pulse with its width set in 184 ps steps | medium | 62-76 ns latency; 5.88 ns start jitter; width jitter-free; ≥17.6 ns | [datasheet RM0440 T241; DS12288 T62] |
| **Hardware reaction to a GPU or LINE edge** (COMP2 → EEV1, COMP1 → EEV4, fast mode) | medium | 19-31 ns plus the ≈40 ns input RC and U1; level-sensitive; set or reset only; 64.7 ns lockout | [datasheet DS12288 T61; RM0440 §28.3.8] |
| **PWM below 83 kHz** (prescaler 1-7) | small | 368 ps to 23.53 ns steps | [datasheet RM0440 T231] |
| **PWM above 21.25 MHz** (PER < 256) | small | At most 28.3 MHz with both margins (50 % only); untested; above the regulators' 5 MHz | [derived; datasheet RM0440 T232] |
| **Any SENSE trip level** via DAC4_CH1 or DAC1_CH2 on COMP5's minus input | small | 1.61 mV rail steps; a DAC is one more thing firmware must get right | [datasheet RM0440 T200; design page43.txt:749] |
| **Window trip** on SENSE (OPAMP6 follower PB13 → PB11 → COMP6 → FLT3/EEV3) | medium | PB11 then drives the SDA lead through 2.2 kΩ; conflicts with the UART | [datasheet RM0440 T199, T204, T228] |
| **ADC analog watchdog on SENSE → EEV7** | medium | One conversion per decision (≥0.25 µs); EEV7 is not a fault source | [datasheet RM0440 T223, T228] |
| **Sampling SENSE/LINE locked to the PWM phase** (HRTIM ADC triggers) | medium | 2.2 kΩ sources need ≥47.5 cycles; the aperture blurs edges | [datasheet RM0440 §28.3.20; DS12288 T67] |
| **PGA on SENSE ripple** (OPAMP ×2-×64 → internal ADC) | medium | Bandwidth 13 MHz / gain; offset ±3 mV × gain | [datasheet DS12288 T80] |
| **Moving threshold** (DAC3/4 sawtooth on a comparator, stepped by the HRTIM) | medium | One DAC update per 41.2 ns; 64-87 ns settling | [datasheet RM0440 T191; DS12288 T76] |
| **Trip on LINE or on the GPU signal** (COMP1 → FLT4, COMP2 → FLT1) | small | 16-31 ns; behind ≈40 ns RCs; a LINE trip also sees board A's own drive | [datasheet RM0440 T228; DS12288 T60] |
| **Hand-back at comparator speed**: COMP5_OUT on PA9 | medium | PA9 then stops being HRTIM CHA2; arming must go through the comparator set-up | [datasheet DS12288 T13] |
| **Burst and chopper patterns** on LINE | medium | Burst counts whole periods; chopper 0.66-10.6 MHz, first pulse ≥94.1 ns | [datasheet RM0440 §28.3.15-16] |
| **Dead time between PA8 and PA9** to sequence a hand-over in 735 ps steps | medium | Only if the two outputs run complementary | [datasheet DS12288 T59] |
| **Board A as its own GPU stand-in**: PA7 as a timer output through RS2 | medium | 5.88 ns steps; high ≈1.10 V until U3 switches (below the guaranteed 1.17 V), then ≈1.70 V; only with nothing else on PWM IN; loses the GPU capture | [derived; datasheet SCES382M §6.3] |
| **Fault inputs on the bus leads** (PB10 FLT3, PB11 FLT4, PB0 FLT5) or SCOUT on PB1 | small | Replaces COMP6/COMP1/COMP3 as sources; conflicts with the UART and the Pico | [datasheet RM0440 T228] |
| **Analog voltage on the SDA lead** (OPAMP3_VOUT on PB1, OPAMP6_VOUT on PB11) | medium | 0.1 to VDDA − 0.1 V, ≤500 µA; fights the Pico's TX here and a bus's pull-ups on a card | [datasheet RM0440 T204; DS12288 T80] |
| **Read the internal temperature sensor** | small | 2.5 mV/°C, ±2 °C linearity | [datasheet DS12288 T81] |
| **Design follow rule and slew limit** (±25 mV of the GPU's request, 1 mV/ms) | large | Not in the test firmware | [design page43.txt:671-672] |
| **Drive PA1 to nudge LINE through RS7** | small | Breaks rule 1; shifts LINE by 4.4 % of the difference (≈ +0.145 V on a low); loses the read-back; not recommended | [derived; CLAUDE.md:75] |

### 7c. Needs a hardware change

| Use case | Change | Limits | Basis |
|---|---|---|---|
| I2C/PMBus listening (`SNIFF`) | Leads on PC10/PC11 for the link; load `dut.bin` | 100 kHz comfortable, 400 kHz needs DMA capture [E]; no 5 V buses; never tested | [design page43.txt:680; firmware main.c:67-87] |
| I2C/PMBus master (bit-banged) | As above plus new firmware | Read-only commands, ≤100 kHz; a PMBus write bypasses every protection except the rail trip; SW3 does not cover the bus | [design page43.txt:682-684] |
| Another fixed LINE amplitude | U2 → MCP1700 1.2 V or 2.5 V | At 2.5 V, U3 needs ≥1.7 V for a high and edges faster than 3 ns/V | [datasheet SCES382M §6.3; MCP1700] |
| A continuously variable LINE amplitude | U1 VCC from its own source (0.8-2.7 V); lift pin 5 from the strip that also feeds U3/U4 | Timing unspecified between table rows; R5 holds OE at 1.8 V, a thin margin above VIH at 2.3-2.7 V | [datasheet SCES382M §6.3; design wires.csv W30/W31] |
| A third (middle) level, about 0.9 V | U3's enable on its own pin; U1 and U3 driven in opposite states | 8-13 mA fight (above ±8 mA); breaks the never-two-drivers rule. A 0.9 V level is the mid-state/tri-state level of MP2888A/uP9512 (boot voltage); not tested | [derived; datasheet SCES382M; MP2888A, uP9512] |
| Faster LINE edges, smaller bypass leak | R6 and RS1B replaced by links | τ ≈ 2-5 ns; leak ≈ 3.2 %; short-circuit current 25-56 mA, above the 20 mA absolute maximum | [derived; datasheet SCES382M §6.1] |
| Extra 184 ps outputs | Leads on PB14 (CHD1), PC6 (CHF1), PA11 (CHB2), or PB15 (CHD2, the heartbeat strip) | 3.3 V swing; a 1.8 V PWM-VID needs another buffer; the bootloader drives PB14; PA11 is USB D− | [datasheet DS12288 T12-T13] |
| Board A's own DAC outputs | Jumper from PA4/PA5/PA6 to SENSE or PWM IN | 0.2-3.1 V buffered, ≥5 kΩ load (SENSE 4.4 kΩ, RS5 2.2 kΩ are below it); on PWM IN only with no other source | [datasheet DS12288 T74] |
| Spare measurement inputs | Leads on PA3, PA4, PA5, PB2, with your own divider | 0-3.3 V at the pin; 4.0 V absolute | [design page43.txt:501] |
| DUMMY_V as an outside analog source | Lead at D45/G45/H19 | 0.03-1.56 V, 0.195 mV steps, ≈274 Ω, follows changes up to about 580 Hz | [derived; measured V28] |
| SENSE that survives 12 V | Dual Schottky clamp + 3.3 V zener | Not designed in detail | [design page43.txt:748] |
| Transparent when unpowered | Block the back-feed through RI2/PB11 (and probably RI1/PB10) | No fix in the sources; untested | [measured V36; finding 3.4] |
| Interlock, heartbeat, outside watchdog | Leads at A12 (PA10), A8 (PB15), J20 (NRST) | Still firmware on the same supply, so no independent interlock | [design page43.txt:743] |
| Comparator outputs on a scope | PB14 (COMP4_OUT), PC6 (COMP6_OUT) | 16.7-31 ns plus pad edges | [datasheet DS12288 T12, T79] |

### 7d. Impossible with this board, and why

| Request | Why not | Basis |
|---|---|---|
| A ~180 ps pulse, or a 180 ps step up or down, on LINE or the rail | The timer has no pulse under 5.88 ns; LINE has two levels and 7.5-8.4 ns edges; the regulator averages over µs | [datasheet RM0440 §28.3.7; measured X11; datasheet MP2888A] |
| Any LINE level other than 0 V and the rail (an arbitrary analog level on LINE) | The buffers are digital; output ≤ VCC. Only the bypass mixing gives fixed side levels | [datasheet SCES382M §6.5] |
| Reacting to a signal in picoseconds | Best typical path 9 ns; measured full chain 70 ns | [datasheet DS12288 T60; measured X36] |
| Timing one edge to 184 ps in a single shot | Capture resolves 5.88 ns only | [datasheet RM0440 p.890] |
| Hardware I2C on the bus leads | No I2C function on PB0/PB1/PB10/PB11 | [datasheet DS12288 T13] |
| LINE above 2.7 V driven, or 3.3 V into LINE | Buffer VCC 2.7 V recommended; rule 1 | [datasheet SCES382M §6.3; CLAUDE.md:75] |
| 184 ps resolution on pulses shorter than 17.6 ns | HRTIM rule | [datasheet RM0440 §28.3.7] |
| Measuring SENSE above 6.6 V (and above 4 V by rule) | Divider ÷2 into a 0-3.3 V ADC | [derived; CLAUDE.md:81] |
| Moving a card's rail faster than its regulator's DVID path | Regulator filter / slew | [datasheet MP2888A; NCP81274] |
| PWM-VID above 5 MHz on NCP81274/NCP81610 regulators | Their input spec ends at 5 MHz | [datasheet NCP81274 T4] |
| A rail step of 0.12 mV on an MP2888A-type regulator | Its reference DAC steps 6.25 mV; finer only if its averaging dithers, which the datasheet does not state | [datasheet MP2888A EC] |
| Running on a card safely as built | No independent interlock: "no card" is the design's own verdict; and never with `dut_bus.bin` | [design page43.txt:743; CLAUDE.md:79-80] |

---

## 8. Benchmarks

### 8.0 Default bench conditions
- The tester makes the GPU stand-in on PWM IN from its own HRTIM: 3.3 V, 675 kHz (PER 8059), 30 %.
- Board A runs at 675 kHz, 70 %.
- The tester's meter reads LINE at 0.91 V. Its ADC takes 400 samples, levels as p1/p99.
- The edge timer counts 5.88 ns.
- Switch positions:
  - Pass-through tests: SW1/SW2 ACTIVE, SW3 SAFE, SW4 GPU.
  - Armed tests: SW3 ARM, SW4 GPU (G/H) or SW4 DUMMY (A).
- Board A runs `dut_bus.bin` v2.

Basis: [firmware demotest_v2.py:35-55; host/rig.py; PROTOCOL.md; wiring_v2.csv]. All tests are from 2026-12-07/08. Result:
62 of 63 pass. V36 fails; unfiltered, V21 and V32 fail and V20 can fail [measured bench_run:9-20].

### 8.1 Link, instruments, rest state (App D)

| Test | Reading | Limit |
|---|---|---|
| V01 | All programs answer; both on HSE; board A `dll=1` | = |
| V02 | 1.8 V rail 1.805 V; VREFINT 1.211 V; DUMMY 0.001 V; PA10 = 1 | 1.75-1.85; 1.17-1.25; ≤0.05 |
| V03 | DUTY 50, DUTY 8009 and DUTY 5500 outside LIM are refused; 4500 accepted | = |
| X01 | Tester supply 3.298 V; tester VREFINT 1.208 V | 3.2-3.4; 1.15-1.25 |
| X02 | 300 commands, 0 lost; board A 2.0 / 5.2 ms (median/slowest); tester 2.2 / 5.5 ms | 0 |
| X03 | DAC on SENSE 0.2/0.8/1.6/2.4/3.0 → 0.196/0.795/1.597/2.399/3.001 V; on PWM IN 0.3/1.0/2.0 → 0.297/0.997/2.001 V; SENSE 0.8 V beside the PWM: mean 0.796 V, samples 530-1121 mV | ±2-3 % |
| X04 | Tester on its own signal −0.48 ppm; board A on it +15.14 ppm | ±5; ±100 |
| X05 | 337,513 periods in 0.5 s; mean period −0.00082 ns (integer-ps rounding); single periods within 4.963 ns; high time −0.763 ns; 1.8 MHz share 1.00001; 2 MHz one input 1.0003, two inputs 1.00005 | |
| X06 | Unknown words, out-of-range values and threshold 7 are refused | = |

### 8.2 Pass-through levels and duty (App D)

| Test | Reading | Limit |
|---|---|---|
| V04 | PWM IN low → 0.0 V; high → 1.835 V; undriven → 0.0 V | ≤0.16; 1.62-1.95 |
| V05 | 5/25/50/75/95 % → 0.05076/0.2509/0.5011/0.75109/0.95111 | ±1.14 % |
| V06 | high 1.837 V, low 0.001 V, middle share 0.01 | ≤0.03 |
| V07 | 50 % at 100 k/300 k/675 k/1 M/2 MHz → 0.49997/0.50041/0.5011/0.5/0.49412; f ratio 0.99994-1.00003 | |
| V08 | LINE goes high at PWM IN 0.90 V (50 mV steps); board A COMP2 at 0.95 V | 0.55-1.25; 0.80-1.05 |
| V09 | Board A reads GPU 30 % as 0.29784, 5 % as 0.04507, 95 % as 0.9521, 60 % at 150 kHz as 0.5995, 40 % at 1.5 MHz as 0.39519; 2 % as 0.00485, 98 % as 0.99157 (info); terminal vs GPU ≤0.0112 | |
| V10 | GPU off / stuck high / stuck low detected | = |
| V11 | SW3 SAFE with firmware armed: LINE 0.30092 | ±1.14 % |
| V12 | Duty jumps 20/80/45 % followed: 0.20087/0.80112/0.45104 | |

### 8.3 Pass-through timing (App D unless noted)

| Test | Reading | Limit |
|---|---|---|
| X10 | 675,024 periods in 1 s, none lost; mean period −0.00082 ns; high time +2.322 ns; single periods and highs spread 5.882 ns; SD 2.136 ns | 2 counts |
| X11 | Delay 13.394 ns rising / 15.607 ns falling (App A 13.335/15.587); rise 8.393 ns / fall 7.66 ns (App A 8.251/7.597); SD 2.619/2.803 ns (pure quantisation) | 2-30; 0.5-15 |
| X12 | Stretch 5-95 %: +2.312/+2.313/+2.287/+2.292/+2.247 ns; 96-count high: share 1.00002, +2.225 ns; 96-count low: share 1.00002, +1.217 ns; one count 0.1845 ns, residual 0.011 ns (App A 0.18387 ns) | 0.156-0.211; ≤0.06 |
| X13 | 3 wide, 1 low and 1 high odd periods arrive one for one, within 0.84/0.31/0.33 counts | ≤2 counts |
| X14 | 2000 µs low → 2002.452 µs; 300 µs high → 301.176 µs | 1998-2004; 298.5-304 |
| X15 | 100 k-1.8 MHz: mean period within −0.0007-0 ns, share 0.99997-1.00016; 5/10/20 MHz: f ratio 1.0; duty 0.50/0.529/0.471 (5.88 ns counting) | |
| X16 | Rising 0.836 V, falling 0.941 V, band 0.105 V, spreads 2/7 mV | 0.55-1.25 |
| X17 | High 1.835 V, low 0.0 V, duty 0.30066, overshoot 4.8 mV (App A 6.5 mV), undershoot 0, rise 8.64 ns (= 47 sampler steps; includes about 59 ns ADC aperture) | |
| X18 | Board A timed 202,510 periods in 0.3 s; period −15.53 ppm; high time +2.823 ns; GPU→terminal 27.947 ns | |
| X19 | 20.006 s, no period lost; spreads 5.882 ns; mean period −0.00082 ns | |

### 8.4 Board A armed on LINE (App E, trip filter 5)

| Test | Reading | Limit |
|---|---|---|
| V13 | ARM but passive: LINE 0.30093 | |
| V14 | Armed 70 %: 0.70004; high 1.866 V, low 0.001 V, middle 0.005 (0.0075 in App C); back to 0.30092 after disarm. App B with max-based reading 2.001 V failed | 1.62-1.95; ≤0.21; ≤0.03 |
| V15 | Bypass share 0.04485 (0.04515 in A/B): 148 mV with GPU high | 0.02-0.05 |
| V16 | 1.2/10/30/50/70/90/98.8 % → 0.0117/0.10021/0.30021/0.50021/0.70009/0.90014/0.9869; 80 counts → 9898 ppm | |
| V17 | 60 % at 100 k/300 k/675 k/1 M/2 MHz → 0.60004/0.60008/0.60012/0.60025/0.60049 | |
| V18 | Board A reads its own drive 0.7016 and the GPU 0.29789 while armed | |
| V25 | 50 arm/disarm cycles, 0 wrong readings | 0 |
| V26 | STEP 0.29998-0.70027; RAMP 0.31382 → 0.70025; TRI spread 0.34057; DITH half count +88 ppm (62-88 over runs); out-of-limit MOD refused | DITH 17-107 ppm |
| X30 | Period +15.64 ppm; high time +0.248 ns vs compare; period spread 11.765 ns (2 counts, cause unknown); high 5.882 ns; none lost | |
| X31 | One count 0.18545 ns (other runs 0.18155/0.18353/0.18233); residual 0.0326 ns; 400 counts 0.1838 ns per count | 0.156-0.211; ≤0.06; 0.182-0.1857 |
| X32 | 3 arms + 3 disarms: 0-2 odd periods each; longest 1.489 periods (App C 1.537); none lost | ≤3; ≤2.2 |
| X33 | Blips, gaps and a jump to 1 MHz on the GPU do not reach LINE; 20 ns trigger never fired | |
| X38 | 300 hand-overs: 0 lost, 0 over-captures; longest 1.663 periods; minima per run 82.4 / 5.9 / 29.4 ns (period/high/low, separate periods). App B: 52.9 / 17.6 / 11.8 ns with one over-capture | ≤2.6 periods |
| X39 | Own period −0.00082 ns; high vs tester +2.403 ns (runs +2.215 to +3.057); GPU high time −3.26 ns | |

### 8.5 Trips and protection

| Test | Reading | Limit / note |
|---|---|---|
| V19 | Disarm cause 1; lease cause 2; SW reset; watchdog (IWDG): LINE back each time | Not timed |
| V20 | Armed at 0.8 V, step to 1.6 V → LINE 0.30114, cause 4, latched, ARM refused with `fault` until FLTCLR. Once failed unfiltered (App B) | |
| V21, filter 5 | 0.585 / 1.19 / 1.764 / 2.369 V (−3.5/−1.8/−3.0/−2.3 %). Test does not arm board A | ±7 % |
| V21, filter 0 | ≤0.485 / ≤0.97 (both the sweep's first point) / 1.554-1.564 / 2.119-2.139 V: fails | |
| V22 | SENSE readings within ±6 mV; 0.046 V after 3.3 V | |
| V23 | 170 / 176 ns (filter 5) | 250 / 350 ns |
| V24 | GPU stopped → disarm, cause 6 | |
| X34 | 6 ms silence held; 16 ms trips (cause 6), stuck low and stuck high | |
| X35, filter 5 | 0.590 / 1.196 / 1.802 / 2.402 V, spread 12/10/14/7 mV | ≤30 mV |
| X35, filter 0 | 0.533 / 1.155 / 1.743 / 2.344 V (App C), spreads up to 23 mV | |
| X36 | Filter 5: 164/164/176 ns falling, 164/170/176 ns rising (min/median/max of 20). Filter 0: 70 ns in every try | 250 / 350 ns |
| X37 | Filter 5: no trip 40 mV below (0.556/1.162/1.762/2.358 V), trip 40 mV above. Unfiltered needs 80 mV | |
| X40 | Threshold 3: filter 0 2.08-2.12 V, filter 3 2.30-2.31 V, filter 5 2.364-2.369 V. Threshold 0: filters 0 and 3 trip at arming; filter 5 0.580-0.585 V. Hand-back 70 / 123 / 170 ns | |
| Finding 3.3, static | Unfiltered, disarmed, output held high: heartbeat on 527/1129/1731/2333 mV; heartbeat off 547/1149/1746/2343 mV | nominal 606/1212/1818/2424 |
| Finding 3.3, filt.py | PWM running, thr 0 / thr 3 (mV): f0 490/2279; f1 505/2324; f2 540/2349; f3 570/2364; f4 575/2364; f5 580/2369; f6, 7, 9 580-585/2364-2369. Filters 8, 10-15 not measured | |
| Finding 3.3, armspike.py | Trips at arming in 40 tries: SENSE 1000 mV thr 1: f0 40, f3 3, f5 0; 520 mV thr 0: 40, 40, 0; 800 mV thr 1: 0 for all | |
| Finding 3.3, noise | ±53 mV at the pin with the PWM running, ±2-6 mV held; heartbeat moves a static trip 10-20 mV | |

### 8.6 Dummy load (App E)

| Test | Reading | Limit |
|---|---|---|
| V27 | Passive at DUMMY: 0.0 V; pass-through 0.30125 | ≤0.05 |
| V28 | Slope 1.56833 V per unit duty, max deviation 6 mV, offset 10.5 mV. Raw means for 10-90 %: 0.162/0.323/0.481/0.641/0.799/0.957/1.110/1.263/1.416 V | 1.483-1.672; ≤0.03; ≤0.03 |
| V29 | Forbidden combination: LINE high 3.135 V (bypass alone); board A reads 0.30469 at mid-swing; DUMMY 1.109 V | |
| V30 | 0.798 V at 50 %; spread p1-p99 52 mV, max-min 79 mV; 0.001 V 0.1 s after disarm | ≤60 mV |
| V31 | Spread 3 mV from 100 kHz to 2 MHz at 50 % | ≤40 mV |
| V32 | Filter 5: last reading 0.861 V before the trip, cause 5, 0.001 V after, no re-arm. Unfiltered 0.70-0.74 V (fails) | 0.78-1.0 V |

### 8.7 OUT (V33, App C)
See 3.4. Readings: 1.76 V (divider), 1.799 V and 1.707 V (through U1), off-levels 0.049-0.098 V. App A, with max-based
readings, failed with 1.871 V and 0.116-0.117 V spikes [measured V33].

### 8.8 Manual tests

| Test | Reading |
|---|---|
| V34 (App A only) | NRST while armed: LINE back to 0.30092, cause PIN |
| V35 (App A only) | SW3 to SAFE while armed: LINE back to 0.30094; firmware still believes it is armed |
| V36 (FAIL) | Unpowered: LINE 1.505 V (PWM IN low), 2.048 V (undriven), 3.260 V (high); with the 30 % PWM: mean 0.76 V, p1 0.69-0.70 V, p99 0.87-0.91 V, the meter counted 1.30 MHz at 0.75 % (no clean edges). The test's duty read 1.0, high 3.176 V. After power-up: POR, disarmed |
| Finding 3.4 | LINE = 1.58 V + 0.51 × PWM IN (unpowered). GP0 idle high 1.58 V; released 0.037 V; held low 0.037 V; held high 1.58 V; released with the 30 % PWM: follows at 675 kHz, high about 2.4 V, 40 % at 0.91 V |

### 8.9 Findings-only measurements
- **ADC (finding 3.1):** 2.5 cycles read VREFINT 1182 against 1211 mV, the rail 1738 against 1805 mV and the GPU input 3139 against 3258 mV. The first sample after VREFINT was 60 mV off. Fixed by using ≥24.5 cycles [measured bench_run:54-58].
- **Firmware race (cause 7 instead of 4):** fixed [measured bench_run:37-38].
- **ST-LINK:** it did not re-enumerate after its USB was out while board A stayed powered [measured bench_run:100-101].

### 8.10 Measurements of 2026-12-08 (tester's HRTIM through U3, SW3 SAFE)

| File | f (PER) | Reading |
|---|---|---|
| fine.json | 0.675 MHz (8059) | LINE 180.8 ps per count, residual 14.1 ps; PWM IN 184.7 / 4.4 ps; narrow high 18.88 ns, low 17.12 ns; 202,509 periods, 0 gaps |
| fine.json | 1.9993 MHz (2721) | 183.9 / 20.0 ps; PWM IN 183.7 / 1.5 ps; 18.88 / 17.12 ns; 0 gaps |
| fine.json | 4.9954 MHz (1089) | 181.1 / 28.4 ps; PWM IN 180.7 / 8.4 ps; 18.96 / 17.09 ns; 205 gaps (timed in pieces) |
| fine.json | 9.9817 MHz (545) | 179.1 / 23.7 ps; PWM IN 180.8 / 2.8 ps; 19.05 / 17.05 ns; 445 gaps |
| fine.json | 19.93 / 21.17 MHz | Edge timer timed nothing |
| fine.json | all | Period step for PER + 1: 184 ps |
| fine2.json | 9.945 MHz (547) | Sampler 166.9 ps per count, residual 57.2 ps, repeat 56.4 ps; edge timer 178.1 ps; LINE 51.88 ns vs 50.18 ns set |
| fine2.json | 20.074 MHz (271) | 179.1 ps, residual 52.5 ps, repeat 33.8 ps; 26.56 vs 24.82 ns |
| fine2.json | 21.167 MHz (257) | 189.9 ps, residual 27.4 ps, repeat 89.1 ps; 25.06 vs 23.53 ns |
| fine3.txt | 20.07 MHz (271) | Compare 96-175 counts: 17.65-32.17 ns set → 19.809-33.873 ns on LINE (11 points, 8-count steps); slope 178.61 ps per count; worst point 228 ps off a line; offsets +1.56 to +2.16 ns |

### 8.11 Never measured
- **Board A's own drive (through U1):**
  - above 2 MHz, and between 83 and 100 kHz;
  - single 184 ps steps anywhere but 675 kHz;
  - PA8 → LINE delay and U1's edges;
  - any single-edge or single-period placement.
- **Edges, ringing, overlap of U1 and U3, U3's re-enable time and anything under about 10 ns.** No scope was used [design page43.txt:745]. The true size of the 1.93-2.01 V spikes is not known.
- **Edge jitter.** The edge timer shows none beyond its 5.88 ns counting. The cause of X30's two-count period spread is unknown.
- **Hand-back:**
  - filters 1, 2, 4 and 6-15;
  - small or slow over-voltages (only a 0 → 3.3 V step was used);
  - the exact time to hand back after a watchdog reset, NRST, lease, SW3 move or power loss.
- **Unfiltered trip levels at thresholds 0 and 1.** The sweeps stopped at their first point.
- **Points without a lead:** the control line, PT_EN, the far end of the 1.8 V rail, board A's 3.3 V/VDDA, PB15, PA10 and DUMMY_V from outside.
- **The bus probes:** bus levels, `SNIFF`, a 1.8 V bus, and back-feed through the SCL lead.
- **SENSE above 3.3 V.** It has never been on a real core rail.
- **A real GPU or regulator.** PWM IN was always a 3.3 V push-pull source; a 1.8 V GPU output was never tried.
- **Multimeter checks:** grounds, check 28 (bypass when unpowered) and the values of RS3, RS6 and RD1.
- **Other conditions:** power-up glitch on LINE; the effect of the DLL recalibration; temperature; supply variation; current draw; LINE output impedance; stability beyond 20 s.
- **Firmware features that do not exist yet:** per-period modulation, an independent rising edge, prescalers other than 0 and PER below 256.

---

## 9. Safety rules that bound all of this

1. **Never put 3.3 V (or anything) into LINE, OUT or the 1.8 V rail.** They are only read. 3.3 V may go into PWM IN, SENSE and MCU pins [CLAUDE.md:75].
2. **PWM IN has one source**: the tester's A8 joined with A5. Nothing from the Pico goes to PWM IN or LINE [CLAUDE.md:77].
3. **SDA lead to Pico GP0, SCL lead to GP1.** Swapped, two outputs fight [CLAUDE.md:78].
4. **LINE goes to the tester only.** Never connect board A to a card with `dut_bus.bin` loaded: PB10 drives the SCL lead push-pull at 3.3 V. Load `dut.bin` first [CLAUDE.md:79-80; firmware uart.c:19-23].
5. **Nothing above 4 V on SENSE** [CLAUDE.md:81]. SENSE survives 5 V but not 12 V [design page43.txt:748]. Check the point with a multimeter first: about 1 V, not 12 V [design page43.txt:517].
6. **ST-LINK and CH343: connect no 3V3/5V pin** to a board with its own USB power [CLAUDE.md:81].
7. **Plug and unplug leads with the USB cables out.** SW3 back to SAFE after a run [CLAUDE.md:82].
8. **Trip filter choice.** As built (`TRIP_FILT=0`), the trips fire on board A's own spikes, up to 12-20 % early and at the moment of arming. Filter 5 (94 ns) fixes every trip test, but the hand-back takes 164-176 ns instead of 70 ns [measured finding 3.3, X36, X40]. The default stays 0 by the owner's choice [CLAUDE.md:110-111].
9. **Unpowered back-feed.** A high on the SDA lead (the Pico's TX here, I2C pull-ups on a card) feeds board A through RI2 into PB11. LINE's low then sits at 1.5 V, which an NCP81274-type input reads as a constant high. The GPU signal does not pass the bypass [measured V36; derived with NCP81274 VIH 1.21 V].
10. **Forbidden combination:** SW3 at ARM, SW4 at DUMMY and armed while a running card is connected. LINE then carries only the bypass [design page43.txt:347,643; measured V29].
11. **SW3 does not cover the bus.** A stuck-low PB1 or PB10 hangs the card's bus even at SAFE [design page43.txt:684].
12. **SAFE before every flash, debug or bootloader session.** The bootloader drives PA9, and a halted core does not stop the HRTIM [design page43.txt:697-698].
13. **Switch handling:**
    - SW1 and SW2 only with no GPU attached;
    - SW4 only at SAFE;
    - SW3 at any time.

    Slides bounce for about 1 ms [E] [design page43.txt:390-393,406-411].
14. **LINE short circuit:** 17-24 mA, around the buffer's 20 mA absolute maximum [derived].
15. **No independent interlock.** A firmware fault that keeps the timer running and the duty inside its limits drives the card, and only SW3 stops it. The design's verdict is "no card" [design page43.txt:743]. The design's follow rule (±25 mV) and slew limit (1 mV/ms) are not in the test firmware [design page43.txt:671-672; firmware main.c:1-4].
16. **No 5 V buses on the probes**, and no level shifter or isolation [design page43.txt:220,486].
17. **Do not write registers of an armed board** through the ST-LINK [CLAUDE.md:119-120].
18. **On a card,** a fast, large downward duty step could trip a regulator's latched OVP (NCP81274: 400 mV over REFIN, 5 µs) [datasheet NCP81274 T4 p.7; inference].

---

## 10. Open points and contradictions

| Topic | Sources disagree | Status |
|---|---|---|
| Pass-through delay and edges | README.md:68 / CLAUDE.md:98 say 11.3/14.0 ns, 3.9/4.4 ns edges, +2.7 ns stretch, 0.186 ns per count. demotest_v2.py:273 says 3.8/4.2 ns, 1.9 ns. The final runs give 13.4/15.6 ns, 7.55-8.39 ns, +2.2-2.4 ns. | The README figures have no raw log; the final runs are used here. |
| ~30 MHz oscillation inside the U3 threshold band | README.md:70-71, CLAUDE.md:99 | No test record. |
| Crystal offset | CLAUDE.md:99 "~20 ppm"; measured 15-18 ppm | Measured used. |
| Hand-over runt | CLAUDE.md:101 "~53 ns runt"; X38 latest minima 82.4/5.9/29.4 ns (separate periods); 52.9 ns only in App B | Both shown. |
| V21 armed or not | X40's comment says V21 is armed; V21's code sends no ARM | V21 treated as disarmed. |
| "Up to 19-20 % early" | README/CLAUDE.md; V21 values at 80 % of nominal are the sweep's first point | Shown as a floor; 12-15 % resolved at thresholds 2-3, 19 % at threshold 0 in filt.py. |
| LINE high above the rail | Pass-through 1.835-1.840 V and armed 1.866 V vs rail 1.805 V | RBP lift of 21-40 mV explains it [derived], but the readings come from two different ADCs; not settled without a meter. |
| OUT armed high | 1.799 V (SW1 PASSIVE) vs 1.707 V (SW1 ACTIVE), though SW1 does not touch BUFO | Unexplained. |
| Comparator hysteresis | comp.c:8 comment "10 mV"; DS12288 T79 4/9/16 mV for HYST = 1 | Datasheet used. |
| DLL start | Firmware sets CALEN without CAL; RM0440 §28.3.24 asks for CAL first | 184 ps measured anyway; effect unknown. |
| EEV2 on PC11 | RM0440 T223: comparator only on 48-pin parts; DS12288 T13 lists HRTIM1_EEV2 on PC11 | Untested. |
| Card step size | The earlier answer gave 0.09 mV per count from the 0.4-1.1 V window | The window is a limit, not the mapping; the page's GA100 mapping gives 0.12 mV per count [design page43.txt:690]. |
| Regulators' 400 kHz-5 MHz | Stated earlier for "the regulators checked" | Only NCP81274/NCP81610 give it; MP2888A and uP9512 give no frequency figure. |
| Board A's share of 70 ns | About 50 ns rests on an unmeasured 20 ns tester comparator figure | Not isolated. |
| PA7 RC | About 40 ns inferred; 5 pF pin × 2.2 kΩ gives 11 ns | Unexplained. |

---

## 11. Sources

**Design (V4.3), in `/Users/anon/Desktop/SideProjects/glitcharoo/hrtim-pwmvid-v4.3/`:**
- `src/page43.html`; its text dump `/private/tmp/claude-501/s/214231675688/scratchpad/page43.txt` (line numbers above).
- `src/out/netlist.txt`, `src/out/parts.csv`, `src/out/wires.csv`, `src/model.py`.
- `wiring.html`, `src/out/png/05_circuit.png`.
- `rig/host/sim/board.py` (the simulation's levels).
- `index.html` (sec T5, the switch truth table).

**Bench project, in `/Users/anon/Desktop/SideProjects/glitcharoo/hrtim-demotest-v2/`:**
- `CLAUDE.md`, `README.md`, `PROTOCOL.md`, `demotest-v2.html`, `demotest_v2.py`, `wiring_v2.csv`.
- `fw-src/dut/main.c` (board A).
- `fw-src/common/hrpwm.c`, `comp.c`, `adc.c`, `inst.c`, `uart.c`, `sys.c`.
- `fw-src/tester/main.c`.
- `reports/bench_run_2026-12-07.txt` (all bench readings; appendices A-E).

**Raw data, kept in this folder:**
- `reports/raw/2026-12-08/`: `fine.json`, `fine2.json`, `fine3.txt` and the scripts `fine.py`, `fine2.py`, `fine3.py` that made them.
- `reports/raw/2026-12-07/`: the raw run logs `run_all.log` (App A), `run4.log` (B), `run5.log` (C), `run5_F.log` (D), `run6.log` (E), `run3_lirp.log` (unreported).

**Datasheets** (local copies in `/private/tmp/claude-501/s/214231675688/scratchpad/dl/`):

| Short name | Document | Sections used |
|---|---|---|
| DS12288 | ST STM32G474 datasheet, Rev 6 | T11-T15, T17, T20, T54-T56, T59-T62, T66-T68, T74, T76, T79-T81, T84 |
| RM0440 | ST STM32G4 reference manual, Rev 9 | §21 (ADC), §22 (DAC), T183, T191, T199-T204 (COMP, OPAMP), §28 HRTIM: §28.3.3-28.3.24, T223, T228, T231, T232, T241, §28.5.75 |
| AN4539 | ST HRTIM cookbook, Rev 5 | T3, §1.5.3 |
| SCES382M | TI SN74AUC1G125 | §1, §3, §6.1, §6.3, §6.5-6.7, §8.1-8.3 |
| MCP1700 | Microchip MCP1700, DS20001826 | §1.0, product ID |
| NCP81274/D | onsemi NCP81274, Rev 15 | T2, T4 p.7-9, p.12 eq.1-4 |
| NCP81610/D | onsemi NCP81610, Rev 6 | PWM_VID buffer, eq.1-3 |
| MP2888A | MPS MP2888A, Rev 1.1 | DVID eq.8-9, EC "PWM-VID" and "DAC", eq.3 |
| uP9512 | uPI uP9512-DS-F0001 | p.8, EC p.25 |

The earlier verified check of the HRTIM, buffer, LDO and PWM-VID limits:
`/private/tmp/claude-501/-Users-anon-Desktop-SideProjects-glitcharoo/f0713158-5c6a-44d8-ae1c-0755436a4fe6/tasks/wuvw3a37u.output`.
