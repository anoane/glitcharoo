"""Electrical model of board A (V4.1), steady state.

A signal is a rectangular wave between two levels: Sig(lo, hi, duty, f). A constant level is a Sig with
lo == hi. None means "nobody drives it". The model follows the netlist in ../../src/out/netlist.txt and is
only as good as the part values in that netlist; it knows nothing about edges, ringing or delays."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any

R1, R2, R4, R6, R8 = 220.0, 270.0, 33.0, 33.0, 270.0
RS1A, RS1B = 22.0, 47.0  # V4.2: kit resistors (the kit has no 33 Ohm)
RBP = RD1 = RS5 = RS3 = RS6 = 2200.0
R_BUF = 10.0  # output resistance of an SN74AUC1G125 at 1.8 V [E]
R_PIN = 25.0  # output resistance of an STM32 pin at 3.3 V [E]
V33 = 3.3
VIH_AUC, VIL_AUC = 0.65, 0.35  # fractions of VCC [S]


@dataclass
class Sig:
    lo: float = 0.0
    hi: float = 0.0
    duty: float = 0.0  # fraction of time at hi
    f: float = 0.0  # Hz, 0 for a constant level
    lo2: float | None = None  # second low / high level when another source is mixed in
    hi2: float | None = None
    mid: float = 0.0  # fraction of time spent at a middle level (two drivers fighting)
    dmean: float = 0.0  # what the mixed-in source adds to the average

    @staticmethod
    def level(v):
        return Sig(v, v, 1.0, 0.0)

    @property
    def mean(self):
        return self.lo + (self.hi - self.lo) * self.duty + self.dmean

    @property
    def vmin(self):
        return min(self.lo, self.lo2 if self.lo2 is not None else self.lo)

    @property
    def vmax(self):
        return max(self.hi, self.hi2 if self.hi2 is not None else self.hi)

    @property
    def const(self):
        return self.f == 0 or abs(self.hi - self.lo) < 1e-9 or self.duty in (0.0, 1.0)

    def scaled(self, k):
        return Sig(self.lo * k, self.hi * k, self.duty, self.f)


FAULTS = {
    # name: what is wrong on the board
    "W20_open": "wire W20 (PA9 to SW3) missing",
    "W19_open": "wire W19 (control line to SW3/U4) broken",
    "W32_open": "wire W32 (U4 output to U3 enable) broken",
    "W34_open": "wire W34 (pass-through to LINE) broken",
    "W17_open": "wire W17 (3.3 V to regulator U2) missing: no 1.8 V",
    "U3_dead": "pass-through buffer U3 does not drive",
    "U1_dead": "gate U1 does not drive",
    "U1_stuck": "gate U1 always enabled",
    "U4_dead": "inverter U4 does not drive",
    "R5_both_open": "both pull-ups of the control line missing",
    "RS4_open": "pull-down RS4 on the U3 enable missing",
    "RBP_open": "bypass resistor RBP missing",
    "RS5_open": "PWM IN pull-down RS5 missing",
    "R8_2k7": "R8 is 2.7 kOhm instead of 270 Ohm",
    "C6_missing": "dummy capacitor C6 missing",
    "RD1_open": "dummy bleed RD1 missing",
    "RS3_short": "sense divider top RS3 shorted (no division)",
    "RS6_open": "sense divider bottom RS6 missing (no division)",
    "RS7_open": "read-back resistor RS7 missing",
    "RS2_open": "GPU PWM sense resistor RS2 missing",
    "U2_low": "1.8 V regulator gives 1.5 V",
    "SW4_swapped": "SW4 wired the wrong way round",
    "SW3_swapped": "SW3 wired the wrong way round",
    "R2_open": "divider resistor R2 missing",
    "RI1_open": "SCL probe resistor RI1 missing",
    "SCL_SDA_swapped": "bus probe wires swapped",
    "RT1_open": "1.8 V monitor resistor RT1 missing",
}


@dataclass
class Board:
    sw1: str = "ACTIVE"  # PASSIVE | ACTIVE
    sw2: str = "ACTIVE"  # PASSIVE | ACTIVE
    sw3: str = "SAFE"  # SAFE | ARM
    sw4: str = "DUMMY"  # DUMMY | GPU
    power: bool = True
    faults: set = field(default_factory=set)
    # what the MCU pins do: pa8 is a Sig at 3.3 V logic or None (pin floating); pa9 is 'low', 'high' or 'z'
    pa8: Sig | None = None
    pa9: str = "z"
    gpu: Sig | None = (
        None  # what drives the PWM IN terminal (None: nothing connected or source Hi-Z)
    )
    sense: float | None = None  # volts on the SENSE terminal, None: open
    sense_jumper: bool = False  # jumper from DUMMY_V (hole I45) to SENSE (hole A42), used in the Pico rig
    scl: float = 3.3
    sda: float = 3.3

    def has(self, f):
        return f in self.faults

    def solve(self):
        n: dict[str, Any] = {}
        v18 = (
            0.0
            if (not self.power or self.has("W17_open"))
            else (1.5 if self.has("U2_low") else 1.8)
        )
        n["V18"] = v18
        sw3 = (
            self.sw3
            if not self.has("SW3_swapped")
            else {"SAFE": "ARM", "ARM": "SAFE"}[self.sw3]
        )
        sw4 = (
            self.sw4
            if not self.has("SW4_swapped")
            else {"DUMMY": "GPU", "GPU": "DUMMY"}[self.sw4]
        )
        pa9 = self.pa9 if self.power else "z"
        pa8 = self.pa8 if self.power else None
        # ---- control line
        connected = sw3 == "ARM" and not self.has("W20_open")
        pulled = not self.has("R5_both_open")
        ctrl: float | None
        if connected and pa9 == "low":
            ctrl = 0.03
        elif connected and pa9 == "high":
            ctrl = 3.27 if v18 else 3.3
        else:
            ctrl = v18 if pulled else None  # None: floating
        n["CTRL"] = ctrl
        ctrl_low = ctrl is not None and ctrl < VIL_AUC * max(v18, 0.1)
        ctrl_float = ctrl is None
        u1_en = (
            v18 > 1.0 and not self.has("U1_dead") and (ctrl_low or self.has("U1_stuck"))
        )
        # U4 sees the control line at its own end of W19
        u4_ctrl_low = ctrl_low and not self.has("W19_open")
        u4_drives = v18 > 1.0 and u4_ctrl_low and not self.has("U4_dead")
        if u4_drives and not self.has("W32_open"):
            u3_en = False
        elif self.has("RS4_open") and not self.has("W32_open"):
            u3_en = False  # enable floats: assume the worst
        else:
            u3_en = True
        u3_en = u3_en and v18 > 1.0 and not self.has("U3_dead")
        if ctrl_float:
            u1_en = False
        n["U1_EN"], n["U3_EN"] = u1_en, u3_en
        # ---- PWM IN terminal and what U3 makes of it
        g = self.gpu
        if g is None:
            g = Sig.level(0.0) if not self.has("RS5_open") else None
        n["PWM_T"] = g

        def logic(s, vcc):  # an AUC buffer's view of an input signal
            if s is None:
                return None
            hi, lo = s.hi > VIH_AUC * vcc, s.lo > VIH_AUC * vcc
            if s.const:
                v = s.hi if s.duty >= 0.5 else s.lo
                return Sig.level(
                    vcc if v > vcc / 2 else 0.0
                )  # the real threshold lies somewhere between 0.35 and 0.65 of VCC
            if not hi:
                return Sig.level(0.0)
            if lo:
                return Sig.level(vcc)
            return Sig(0.0, vcc, s.duty, s.f)

        u3_out = logic(g, v18) if u3_en else None
        u1_out = logic(pa8, v18) if u1_en else None
        if u1_en and pa8 is None:
            u1_out = Sig.level(0.0)  # R3 or the divider holds PA8 low
        # ---- dummy load
        rd = RD1 if not self.has("RD1_open") else 1e9
        if self.sense_jumper:
            rd = 1 / (1 / rd + 1 / (RS3 + RS6))
        r8 = 2700.0 if self.has("R8_2k7") else R8
        if sw4 == "DUMMY" and u1_out is not None:
            k = rd / (rd + r8 + R4 + R_BUF)
            dv = (
                Sig.level(u1_out.mean * k)
                if not self.has("C6_missing")
                else u1_out.scaled(k)
            )
        else:
            dv = Sig.level(0.0)
        n["DUMMY_V"] = dv
        # ---- LINE terminal
        strong = []
        if sw4 == "GPU" and u1_out is not None:
            strong.append((u1_out, R4 + R6 + R_BUF, "U1"))
        if u3_out is not None and not self.has("W34_open"):
            strong.append((u3_out, RS1A + RS1B + R_BUF, "U3"))
        byp = g if not self.has("RBP_open") else None
        rb = RBP + RS1B
        line: Sig | None
        if len(strong) == 1:
            s, rs, who = strong[0]
            if byp is None:
                line = Sig(s.lo, s.hi, s.duty, s.f)
            else:
                w = rs / (rs + rb)
                if who == "U3" or byp.const:  # same waveform, or a constant: two levels
                    bl, bh = (byp.lo, byp.hi) if who == "U3" else (byp.mean, byp.mean)
                    line = Sig(
                        s.lo * (1 - w) + w * bl, s.hi * (1 - w) + w * bh, s.duty, s.f
                    )
                else:  # unrelated waveforms: four levels
                    line = Sig(
                        s.lo * (1 - w) + w * byp.lo,
                        s.hi * (1 - w) + w * byp.lo,
                        s.duty,
                        s.f,
                        lo2=s.lo * (1 - w) + w * byp.hi,
                        hi2=s.hi * (1 - w) + w * byp.hi,
                        dmean=w * (byp.mean - byp.lo),
                    )
            n["LINE_BY"] = who
        elif len(strong) == 2:
            a, b = strong[0][0], strong[1][0]
            p_hh = (
                a.duty * b.duty
                if not (a.const and b.const)
                else float(a.mean > 0.9 and b.mean > 0.9)
            )
            differ = a.duty * (1 - b.duty) + b.duty * (1 - a.duty)
            if a.const and b.const:
                differ = float((a.mean > 0.9) != (b.mean > 0.9))
            line = Sig(0.0, v18, p_hh + differ / 2, max(a.f, b.f), mid=differ)
            n["LINE_BY"] = "U1+U3"
        else:
            line = byp
            n["LINE_BY"] = "bypass" if byp is not None else "nobody"
        n["LINE"] = line
        # ---- bench output
        out: Sig | None
        if self.sw2 == "PASSIVE":
            if self.sw1 == "PASSIVE" and pa8 is not None:
                r2 = R2 if not self.has("R2_open") else 1e9
                out = pa8.scaled(r2 / (r2 + R1 + R_PIN))
            else:
                out = Sig.level(0.0) if not (self.has("R2_open")) else None
        else:
            if u1_out is not None:
                if sw4 == "DUMMY":
                    k = (R4 + R_BUF) / (R4 + R_BUF + r8)
                    out = Sig(
                        u1_out.lo + (dv.mean - u1_out.lo) * k,
                        u1_out.hi - (u1_out.hi - dv.mean) * k,
                        u1_out.duty,
                        u1_out.f,
                    )
                else:
                    out = line
            else:
                out = dv if sw4 == "DUMMY" else line
        n["OUT"] = out
        # ---- what the MCU pins see
        sv = dv.mean if self.sense_jumper else self.sense
        if sv is None:
            pb13 = 0.0
        elif self.has("RS3_short") or self.has("RS6_open"):
            pb13 = sv
        else:
            pb13 = sv / 2
        n["PB13"] = pb13
        n["PA0"] = dv
        n["PA1"] = line if not self.has("RS7_open") else None
        n["PA7"] = g if not self.has("RS2_open") else None
        n["PB12"] = v18 if not self.has("RT1_open") else None
        scl, sda = (
            (self.scl, self.sda)
            if not self.has("SCL_SDA_swapped")
            else (self.sda, self.scl)
        )
        n["PB0"] = scl if not self.has("RI1_open") else None
        n["PB11"] = sda
        return n


def truth_table():
    """Who drives what for all 16 switch positions and three MCU states. Used by the page and by test X01."""
    rows = []
    gpu = Sig(0, 3.3, 0.30, 675e3)
    for sw3 in ("SAFE", "ARM"):
        for sw4 in ("DUMMY", "GPU"):
            for sw1 in ("PASSIVE", "ACTIVE"):
                for sw2 in ("PASSIVE", "ACTIVE"):
                    for state, pa8, pa9 in (
                        ("reset", None, "z"),
                        ("passive", Sig(0, 3.3, 0.70, 675e3), "high"),
                        ("armed", Sig(0, 3.3, 0.70, 675e3), "low"),
                    ):
                        b = Board(sw1, sw2, sw3, sw4, pa8=pa8, pa9=pa9, gpu=gpu)
                        rows.append(((sw1, sw2, sw3, sw4, state), b.solve()))
    return rows
