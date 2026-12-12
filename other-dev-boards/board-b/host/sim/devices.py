"""Simulated bench: board A (sim/board.py) plus stand-ins for the three firmwares, speaking the same
command lines as the real ones (see ../PROTOCOL.md). Time is virtual. Used by `run.py --sim` and by
selftest.py, which injects faults and checks that the test suite notices them."""

import math
import os
import random
import struct
import sys
import zlib
from typing import Any, ClassVar

from .board import FAULTS, Board, Sig

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import shapes  # host/shapes.py: the shapes of the version 3 programs, bit for bit

HR = 170e6 * 32  # HRTIM counts per second at 170 MHz with the x32 multiplier
VREF = 1.212
THR = [VREF / 4, VREF / 2, VREF * 3 / 4, VREF]

FW_FAULTS = {
    "fw_boot_glitch": "firmware lets PA9 go low for a moment at start-up",
    "fw_rearm": "firmware re-enables the outputs by itself after a hardware trip",
    "fw_no_lease": "firmware ignores the lease and stays armed without KEEP",
    "fw_hb_timer": "heartbeat keeps running while the main loop hangs",
    "fw_no_limits": "firmware accepts any compare value",
    "fw_no_state": "firmware ignores the interlock state input PA10",
    "fw_hb_early": "heartbeat starts right after reset, without the 3 s silence",
    "fw_arm_after_reset": "firmware comes back armed after a reset",
    "fw_bus_output": "firmware configures a bus probe pin as an output",
    "fw_trip_dead": "the comparator trip is configured but does not act",
}


class Err(Exception):
    pass


# ---- Timing layer for the version 2 instruments (edge timer, sampler, sweeps). The board model is steady state and
# knows no edges or delays; the numbers below stand in for them. Those marked [B] were measured on the bench on
# 2026-12-07 with the second WeAct, the others are assumptions until a run on hardware replaces them.
TICK = 1e9 / 170e6  # ns, one count of the edge timers (5.88 ns)
CNT = 1e9 / HR  # ns, one HRTIM count (0.184 ns)
DLY_PASS = (
    11.3,
    14.0,
)  # PWM IN to LINE through the pass-through, rising / falling, comparator at 0.9 V [B]
EDGE = (3.8, 4.2)  # LINE, 20 % to 80 %, rising / falling [B]
ASYM = {
    "U3": 1.9,
    "U1": 2.5,
    "bypass": 0.5,
    "GPU": -0.7,
    "OUT": 2.0,
}  # ns added to a high time; U3 and GPU [B]
DUT_PPM = -20e-6  # board A's crystal against the second WeAct's [B]
GAPLESS_HZ = 1.9e6  # one input (CAP, WATCH): every period up to here [B]
RATE = (
    1.99e6,
    2.26e6,
)  # periods per second at most, one input / two inputs (DLY); above, runs of 4096 are lost [B]
SMP2 = [5, 13, 25, 49, 95, 185, 495, 1281]


def _pattern(p, h, count, k0=0):
    """What an edge timer with whole counts makes of a period of p counts and a high time of h counts."""
    out = []
    for k in range(k0, k0 + count):
        a = int(k * p)
        out.append((int((k + 1) * p) - a, int(k * p + h) - a))
    return out


class Watch:
    """The running edge timer of the second WeAct: statistics, the record of single periods, the change trigger."""

    def __init__(self, bench, src, thr, trig):
        self.b, self.src, self.thr, self.trig = bench, src, thr, trig
        self.cur = bench.cap_sig("T", src, thr)
        self.first = self.cur
        self.t_last = bench.t
        self.periods = 0.0
        self.t_stop = None if self.cur else bench.t
        self.ext = []  # single records worth remembering: (per, hi) in counts
        self.pre = self.ev = self.post = None  # set by the trigger

    def _dev(self, rec, ref):
        return (
            ref is None
            or abs(rec[0] - ref[0] / TICK) > self.trig
            or abs(rec[1] - ref[1] / TICK) > self.trig
        )

    def records(self, recs, after=None):
        """Periods that differ from the running signal (a blip, a gap, a hand-over)."""
        self.ext += recs
        if self.trig and self.pre is None and any(self._dev(r, self.cur) for r in recs):
            self.pre, self.ev, self.post = (
                self.cur,
                list(recs),
                (after if after is not None else self.cur),
            )

    def update(self):
        b = self.b
        new = b.cap_sig("T", self.src, self.thr)
        if self.cur:
            self.periods += (b.t - self.t_last) * 1e9 / self.cur[0]
        self.t_last = b.t
        same = (new is None) == (self.cur is None) and (
            new is None
            or (
                abs(new[0] - self.cur[0]) < 0.3 * TICK
                and abs(new[1] - self.cur[1]) < 0.3 * TICK
            )
        )
        if same:
            return
        if new is None:
            self.t_stop = b.t
            self.cur = None
            return
        if self.cur is None:  # the signal is back: one long period
            gap = (b.t - (self.t_stop if self.t_stop is not None else b.t)) * 1e9 + new[
                0
            ]
            if self.first is None:
                self.first = new
            else:
                self.cur = self.first
                self.records([(round(gap / TICK), round(new[1] / TICK))], after=new)
            self.cur = new
            return
        odd = (
            round((self.cur[0] + new[0]) * 0.7 / TICK),
            round((self.cur[1] + new[1]) * 0.5 / TICK),
        )
        self.records(
            [odd], after=new
        )  # a different signal took over: one odd period in between
        self.cur = new

    def result(self):
        self.update()
        ref = self.cur or self.first
        n = int(self.periods) + len(self.ext)
        if ref is None or n == 0:
            return {"n": 0}, []
        p, h = ref[0] / TICK, ref[1] / TICK
        if self.pre is not None:
            recs = _pattern(self.pre[0] / TICK, self.pre[1] / TICK, 1023) + self.ev
            post = self.post or self.pre
            recs += _pattern(post[0] / TICK, post[1] / TICK, 2048 - len(recs), 1023)
            tpos = 1023
        else:
            recs = _pattern(p, h, min(n, 2048))
            tpos = -1
        allr = (
            _pattern(p, h, 64)
            + self.ext
            + (
                _pattern(self.first[0] / TICK, self.first[1] / TICK, 64)
                if self.first
                else []
            )
        )
        return self.b.cap_reply(
            ref[0], ref[1], n, allr, tpos=tpos, snap=len(recs), two=False
        ), recs


def kv(**k):
    return "OK" + "".join(f" {a}={b}" for a, b in k.items())


class Pwm:
    """HRTIM-style generator state shared by the DUT (PA8) and the tester's GPU stand-in. Version 3: the modulation
    advances in whole milliseconds as the program's tick does; shapes, cycles, the table and the slew limit of hrpwm.c.
    The slew limit is modelled for DUTY changes only (a ramp from the old value), not inside a modulation."""

    KINDS = (
        "STEP",
        "RAMP",
        "TRI",
        "DITH",
        "SINE",
        "SAW",
        "RSAW",
        "SQR",
        "TRAP",
        "DC",
        "TAB",
    )

    def __init__(self):
        self.per, self.cmp, self.out, self.level, self.mod, self.t0, self.z = (
            8059,
            4030,
            False,
            None,
            None,
            0.0,
            False,
        )
        self.slew, self.tab, self.ramp = (
            0,
            [],
            None,
        )  # ramp: (t, from, to) of a DUTY change under SLEW
        self.ended = 0
        self.on_end = None

    def _ms(self, t):
        return math.floor((t - self.t0) * 1000 + 1e-6)

    def running(self, t):
        """The modulation running at time t, or None. A pure function of t (records are filled in after the fact): the
        last modulation set stays in self.mod after its cycles are done; its end is noted (event) the first time it is seen."""
        m = self.mod
        if not m:
            return None
        kind, _a, _b, ms, cyc = m
        if kind not in ("RAMP", "DITH") and cyc and self._ms(t) >= cyc * ms:
            if not self.ended:
                self.ended = cyc
                if self.on_end:
                    self.on_end(cyc)
            return None
        return m

    def duty_counts(self, t):
        m = self.running(t)
        if m:
            kind, a, b, ms, _cyc = m
            tm = self._ms(t)
            if kind == "RAMP":
                return (
                    b
                    if tm >= ms
                    else a + (b - a) * tm // ms
                    if b >= a
                    else a - (a - b) * tm // ms
                )
            if kind == "DITH":
                return a + b / 1e6
            return shapes.value(kind, a, b, ms, max(tm, 0), self.tab)
        if self.ramp and self.slew:
            t1, c0, c1 = self.ramp
            step = self.slew * max(0, math.floor((t - t1) * 1000 + 1e-6))
            if step < abs(c1 - c0):
                return c0 + step if c1 > c0 else c0 - step
        return self.cmp

    def sig(self, t, amp):
        if self.z:
            return None
        if self.level is not None:
            return Sig.level(amp if self.level else 0.0)
        if not self.out:
            return Sig.level(0.0)
        return Sig(0.0, amp, self.duty_counts(t) / self.per, HR / self.per)

    def in_limits(self, v, limits):
        lo, hi = limits or (96, 0xFFFF)
        return max(96, lo) <= v <= min(self.per - 96, hi)

    def handle(self, a, t, limits=None, evt=None):
        c = a[0]
        evt = evt or (lambda *x: None)
        if c == "PER":
            n = int(a[1])
            if not 256 <= n <= 0xFFDF:
                raise Err("range")
            self.cmp = max(96, min(n - 96, round(self.cmp * n / self.per)))
            self.per = n
            self.mod = None
            self.ramp = None
            return kv(per=n, f_mHz=round(HR / n * 1000))
        if c == "DUTY":
            n = int(a[1])
            if not self.in_limits(n, limits):
                raise Err("range")
            now = self.duty_counts(t)
            self.ramp = (t, round(now), n) if self.slew else None
            self.cmp = n
            self.mod = None
            return kv(cmp=n)
        if c == "OUT":
            self.z = a[1] == "Z"
            self.out = a[1] == "1"
            return kv(out=a[1])
        if c == "LEVEL":
            self.level = None if a[1] == "P" else int(a[1])
            return kv(level=a[1])
        run = self.running(t)
        if c == "MOD?":
            m = run or ("OFF", 0, 0, 1, 0)
            tm = self._ms(t)
            done = (
                self.ended
                if not run
                else (tm // m[3] if m[0] not in ("RAMP", "DITH") else 0)
            )
            return kv(
                mod=m[0],
                a=m[1],
                b=m[2],
                ms=m[3],
                cyc=m[4],
                done=done,
                now=round(self.duty_counts(t)),
                slew=self.slew,
                tab=len(self.tab),
            )
        if c == "PWM?":
            return kv(
                per=self.per,
                cmp=self.cmp,
                now=round(self.duty_counts(t)),
                lo=(limits or (96, 0xFFFF))[0],
                hi=(limits or (96, 0xFFFF))[1],
                out=int(self.out),
                level=-1 if self.level is None else self.level,
                mod=run[0] if run else "OFF",
                slew=self.slew,
            )
        if c == "SLEW":
            n = int(a[1])
            if len(a) != 2 or not 0 <= n <= 65535:
                raise Err("range")
            self.slew = n
            evt(16, min(n, 255))
            return kv(slew=n)
        if c == "TAB?":
            return kv(
                n=len(self.tab),
                min=min(self.tab) if self.tab else 0,
                max=max(self.tab) if self.tab else 0,
            )
        if c == "TAB":
            if len(a) == 2 and a[1] == "CLR":
                if run and run[0] == "TAB":
                    raise Err("state")
                self.tab = []
                return kv(n=0)
            i = int(a[1])
            vals = [int(v) for v in a[2:]]
            if len(a) < 3 or not 0 <= i <= len(self.tab) or i + len(vals) > 256:
                raise Err("range")
            if run and run[0] == "TAB":
                raise Err("state")
            if not all(self.in_limits(v, limits) for v in vals):
                raise Err("range")
            self.tab[i : i + len(vals)] = vals
            return kv(n=len(self.tab))
        if c == "MOD":
            if a[1] == "OFF":
                self.mod = None
                evt(6, 0)
                return kv(mod="OFF")
            kind = a[1]
            if kind not in self.KINDS:
                raise Err("syntax")
            if kind == "TAB":
                ms = int(a[2])
                cyc = int(a[3]) if len(a) > 3 else 0
                if ms < 1 or cyc < 0:
                    raise Err("syntax")
                if len(self.tab) < 2:
                    raise Err("state")
                if not all(self.in_limits(v, limits) for v in self.tab):
                    raise Err("range")
                x = y = 0
            else:
                x, y, ms = int(a[2]), int(a[3]), (int(a[4]) if len(a) > 4 else 1)
                cyc = int(a[5]) if len(a) > 5 else 0
                if len(a) > 5 and (kind in ("RAMP", "DITH") or cyc < 0):
                    raise Err("syntax")
                if kind == "DITH":
                    if (
                        not (
                            self.in_limits(x, limits) and self.in_limits(x + 1, limits)
                        )
                        or not 0 <= y <= 1000000
                    ):
                        raise Err("range")
                elif (
                    not (self.in_limits(x, limits) and self.in_limits(y, limits))
                    or ms < 1
                ):
                    raise Err("range")
            if cyc * ms > 0x7FFFFFFF:
                raise Err("range")
            self.mod, self.t0, self.ended, self.ramp = (kind, x, y, ms, cyc), t, 0, None
            evt(6, self.KINDS.index(kind) + 1)
            return kv(mod=a[1])
        raise Err("unknown")


class SimBench:
    def __init__(self, rig="W", faults=(), seed=1, gpu_amp=3.3, pico_sees_1v8=False):
        # This seeded generator models analog noise; it is not used for secrets.
        self.rig, self.t, self.rnd = rig, 0.0, random.Random(seed)  # nosec B311
        self.board = Board(faults={f for f in faults if f in FAULTS})
        self.fwf = {f for f in faults if f in FW_FAULTS}
        unknown = set(faults) - set(FAULTS) - set(FW_FAULTS)
        if unknown:
            raise AssertionError(unknown)
        self.gpu_amp, self.pico_sees_1v8 = gpu_amp, pico_sees_1v8
        self.usb_dut = True
        # tester and Pico
        self.tg = Pwm()
        self.tg.z = True  # tester's GPU stand-in, Hi-Z at start
        self.dac_s = None
        self.dac_g = None
        self.gl_latched = False
        self.gl_armed = False
        self.pp = None  # Pico PWM: None (Hi-Z), ('pwm', f, duty) or ('lvl', 0/1)
        self.nrst = 1
        self.state_low = True
        self.pa9_falls = 0
        self.sniff = None
        self.dummy_hold = 0.0
        self.watch = None
        self.snap_t = []
        self.snap_d = []
        self.scope_buf = []
        self.gap_short = False
        self.n: dict[str, Any] = {}
        # version 3: board A's event log in the RAM a reset keeps (lost with the power), records, counters, DAC S MOD
        self.nv: dict[str, Any] = {"valid": False, "boots": 0, "total": 0, "ev": []}
        self.nv_t: dict[str, Any] = {"boots": 1, "total": 1, "ev": [(1, 0, 1, 0)]}
        self.logs: dict[str, Any] = {"D": None, "T": None}
        self.dm = None
        self.scope_d = []
        self.cnt = {d: {"cmds": 0, "errs": 0, "unknown": 0} for d in "DT"}
        self.boot("POR")

    # ------------------------------------------------------------------ DUT firmware state
    def boot(self, cause):
        if not self.nv["valid"]:
            self.nv.update(valid=True, boots=0, total=0, ev=[])
        self.nv["boots"] += 1
        self.logs["D"] = None
        self.d: dict[str, Any] = {
            "pwm": Pwm(),
            "armed": False,
            "lease": 0,
            "deadline": None,
            "flt": 0,
            "cause": 0,
            "trip_s": None,
            "trip_d": None,
            "filt": 0,
            "hb": True,
            "prot_state": True,
            "prot_gpu": False,
            "wdg": False,
            "hang": False,
            "lim": (96, 0xFFFF),
            "rst": cause,
            "t_boot": self.t,
        }
        self.d["pwm"].on_end = lambda cyc: self.evt(14, cyc & 255)
        self.evt(1, {"POR": 0, "PIN": 1, "IWDG": 2, "SW": 3}[cause])
        if "fw_boot_glitch" in self.fwf:
            self.pa9_edge(glitch=True)
        if "fw_arm_after_reset" in self.fwf and cause != "POR":
            self.d["armed"] = True
            self.pa9_edge()
        self.settle()

    def pa9_edge(self, glitch=False):
        self.pa9_falls += 1
        b = self.board
        if (
            self.gl_armed
            and b.sw3 == "ARM"
            and not b.has("W20_open")
            and not b.has("SW3_swapped")
        ):
            self.gl_latched = True
        if self.gl_armed and b.has("SW3_swapped") and b.sw3 == "SAFE":
            self.gl_latched = True

    def dut_alive(self):
        return self.usb_dut and self.nrst == 1 and not self.d["hang"]

    def disarm(self, cause):
        if self.d["armed"]:
            self.d["armed"] = False
            self.d["cause"] = cause
            self.evt(3, cause)

    def evt(self, code, arg):
        nv = self.nv
        nv["ev"].append(
            (nv["boots"], round((self.t - self.d["t_boot"]) * 1000), code, arg)
        )
        nv["total"] += 1
        nv["ev"] = nv["ev"][-64:]

    def settle(self):
        """Apply everything that happens by itself: lease, state input, trips, watchdog."""
        d, b = self.d, self.board
        for _ in range(4):
            running = self.usb_dut and self.nrst == 1
            b.power = self.usb_dut
            if running and not d["hang"]:
                if (
                    d["armed"]
                    and d["deadline"] is not None
                    and self.t > d["deadline"]
                    and "fw_no_lease" not in self.fwf
                ):
                    self.disarm(2)
                if (
                    d["armed"]
                    and d["prot_state"]
                    and not self.state_low
                    and "fw_no_state" not in self.fwf
                ):
                    self.disarm(3)
            if running and d["hang"] and d["wdg"] and self.t > d["hang_t"] + 0.05:
                self.boot("IWDG")
                return self.n
            if (
                running
                and d["hang"]
                and d.get("hang_until")
                and self.t > d["hang_until"]
            ):
                d["hang"] = False
            ok = running and not d["flt"]
            b.pa8 = (
                None
                if not running
                else (d["pwm"].sig(self.t, 3.3) if ok else Sig.level(0.0))
            )
            if b.pa8 is not None and b.pa8.f:
                b.pa8.f *= 1 + DUT_PPM  # board A's own crystal
            b.pa9 = "z" if not running else ("low" if (d["armed"] and ok) else "high")
            b.gpu = self.gpu_sig()
            b.sense = self.sense_at(self.t)
            n = b.solve()
            if n["DUMMY_V"].mean > 0.001 or not b.has("RD1_open"):
                self.dummy_hold = n["DUMMY_V"].mean
            tripped = 0
            if running and "fw_trip_dead" not in self.fwf:
                if d["trip_s"] is not None and n["PB13"] > THR[int(d["trip_s"])]:
                    tripped |= 1
                if d["trip_d"] is not None and self.dummy_v(n) > THR[int(d["trip_d"])]:
                    tripped |= 2
            if running and d["prot_gpu"] and d["armed"] and not d["hang"]:
                g = n["PA7"]
                if (g is None or g.const) and not self.gap_short:
                    self.disarm(6)
            if tripped and not d["flt"]:
                d["flt"] = tripped
                self.evt(4, tripped)
                self.disarm(4 if tripped & 1 else 5)
                if "fw_rearm" in self.fwf:
                    d["flt"] = 0
                    d["armed"] = True
                continue
            break
        self.n = n
        if self.watch is not None:
            self.watch.update()
        return n

    def dummy_v(self, n):
        return (
            n["DUMMY_V"].mean
            if (n["DUMMY_V"].mean > 0.001 or not self.board.has("RD1_open"))
            else self.dummy_hold
        )

    def dummy_sig(self, n):
        s = n["DUMMY_V"]
        return s if not s.const else Sig.level(self.dummy_v(n))

    def gpu_sig(self):
        amp = self.gpu_amp
        if self.dac_g is not None:
            return Sig.level(self.dac_g)
        s = self.tg.sig(self.t, amp) if self.rig == "W" else None
        if s is not None:
            return s
        if self.pp is None:
            return None
        if self.pp[0] == "lvl":
            return Sig.level(amp if self.pp[1] else 0.0)
        return Sig(0.0, amp, self.pp[2], self.pp[1])

    def advance(self, dt):
        self.t += dt
        self.settle()

    # ------------------------------------------------------------------ measurement helpers
    def noise(self, mv):
        return self.rnd.uniform(-mv, mv)

    def adc_stats(self, s, n_mv=2.0):
        if s is None:
            s = Sig.level(self.rnd.uniform(0.2, 1.0))  # a floating input reads anything

        def v(x):
            return max(0, round(x * 1000 + self.noise(n_mv)))

        return kv(
            min=v(s.vmin),
            mean=v(s.mean),
            max=v(s.vmax),
            mid=round(s.mid * 1e6),
            p1=v(s.lo),
            p99=v(s.hi),
        )

    def meter(self, s, sel, ms, ppm=0.0):
        thr = THR[sel] if sel <= 3 else sel / 1000
        if s is None or s.const or s.hi <= thr or s.lo >= thr:
            lvl = 0 if (s is None or s.mean <= thr) else 1
            return kv(f_mHz=0, duty_ppm=1000000 * lvl, edges=0, f_Hz=0)
        duty = s.duty + self.rnd.uniform(-1, 1) * 2e-3 / max(ms, 1)
        if s.lo2 is not None and s.lo2 > thr:
            duty = 1.0
        f = s.f * (1 - ppm) * (1 + self.rnd.uniform(-2e-6, 2e-6))
        return kv(
            f_mHz=min(0x7FFFFFFF, round(f * 1000)),
            duty_ppm=round(duty * 1e6),
            edges=round(f * ms / 1000),
            f_Hz=round(f),
        )

    # ------------------------------------------------------------------ version 2 instruments
    def cap_sig(self, dev, src, thr):
        """Period and high time in ns of a signal as an edge timer sees it at threshold thr (volts); None without edges."""
        n = self.n
        if dev == "T":
            s, who = {
                "LINE": (n["LINE"], n.get("LINE_BY", "U3")),
                "OUT": (n["OUT"], "OUT"),
                "GPU": (n["PWM_T"], "GPU"),
            }[src]
            if src == "GPU":
                thr = 1.65  # the pin itself, not a comparator
        else:
            s, who = {
                "LINE": (n["PA1"], n.get("LINE_BY", "U3")),
                "GPU": (n["PA7"], "GPU"),
            }[src]
        if s is None or s.const or not (s.vmin < thr < s.vmax) or s.mid > 0.2:
            return None
        if s.lo2 is not None and (s.lo2 > thr or s.hi2 < thr):
            return None
        per = 1e9 / s.f * (1 + DUT_PPM if dev == "D" else 1)
        frac = (thr - s.lo) / (s.hi - s.lo) - 0.5
        return per, s.duty * 1e9 / s.f + ASYM.get(who, 0.0) - frac * (
            EDGE[0] + EDGE[1]
        ) / 0.6

    def cap_reply(self, per, hi, n, recs=None, tpos=-1, snap=None, two=False, dly=None):
        """The answer line of CAP, DLY and WATCH?: values in ps, the three largest also in ns."""
        if n <= 0:
            return "OK n=0 per_min=0 per_mean=0 per_max=0 per_sd=0 miss=0 extra=0 ovf=0 gaps=0 tpos=-1 snap=0 fill=0"
        recs = recs or _pattern(per / TICK, hi / TICK, 64)

        def ps(c):
            return min(0x7FFFFFFF, int(c * TICK * 1000))

        def ns(c):
            return int(c * TICK)

        def sd(v):
            return round(
                TICK
                * 1000
                * (math.sqrt(max(0.0, (v / TICK % 1) * (1 - v / TICK % 1))) + 0.05)
            )

        pmin, pmax = min(r[0] for r in recs), max(r[0] for r in recs)
        hmin, hmax = min(r[1] for r in recs), max(r[1] for r in recs)

        def jit():
            return self.rnd.uniform(-15, 15)

        gaps = ovf = 0
        f = 1e9 / per
        if n and f > RATE[two] * 1.0025:
            gaps, ovf = max(1, round(n * (f / RATE[two] - 1) / 4096)), 4
        k = {
            "n": n,
            "per_min": ps(pmin),
            "per_mean": round(per * 1000 + jit() / 10),
            "per_max": ps(pmax),
            "per_sd": sd(per),
        }
        if two:
            d = dly
            dmin, dmax = math.floor(d / TICK), math.ceil(d / TICK)
            k.update(
                dly_min=ps(dmin),
                dly_mean=round(d * 1000 + jit()),
                dly_max=ps(dmax),
                dly_sd=sd(d),
                per_max_ns=ns(pmax),
                hi_max_ns=ns(dmax),
            )
        else:
            lo = [r[0] - r[1] for r in recs]
            k.update(
                hi_min=ps(hmin),
                hi_mean=round(hi * 1000 + jit()),
                hi_max=ps(hmax),
                hi_sd=sd(hi),
                lo_min=ps(min(lo)),
                lo_max=ps(max(lo)),
                per_max_ns=ns(pmax),
                hi_max_ns=ns(hmax),
                lo_max_ns=ns(max(lo)),
            )
        k.update(
            miss=0,
            extra=0,
            ovf=ovf,
            gaps=gaps,
            tpos=tpos,
            snap=min(n, 2048) if snap is None else snap,
            fill=16 + round(f / 40e3),
        )
        return kv(**k)

    def cap_run(self, dev, src, thr_arg, ms):
        thr = THR[thr_arg] if thr_arg <= 3 else thr_arg / 1000
        self.advance(ms / 1000)
        c = self.cap_sig(dev, src, thr)
        if c is None:
            return self.cap_reply(0, 0, 0), []
        f = 1e9 / c[0]
        n = int(
            (f if f <= GAPLESS_HZ else min(f * 0.998, RATE[0])) * ms / 1000
        ) - self.rnd.randint(0, 3)
        return self.cap_reply(c[0], c[1], n), _pattern(
            c[0] / TICK, c[1] / TICK, min(n, 2048)
        )

    def dly_run(self, dev, ref, sig, edge, thr_arg, ms):
        thr = THR[thr_arg] if thr_arg <= 3 else thr_arg / 1000
        self.advance(ms / 1000)
        a, b = self.cap_sig(dev, ref, thr), self.cap_sig(dev, sig, thr)
        if a is None or b is None:
            return self.cap_reply(0, 0, 0)
        n = self.n
        s = n["LINE"] if dev == "T" else n["PA1"]
        if n.get("LINE_BY") in ("U3", "bypass") and sig == "LINE" and ref == "GPU":
            base = DLY_PASS[edge == "F"] if n["LINE_BY"] == "U3" else 2.0
            frac = (thr - s.lo) / (s.hi - s.lo) - 0.5
            d = (
                base
                + (frac * EDGE[0] / 0.6 if edge == "R" else -frac * EDGE[1] / 0.6)
                + (4.0 if dev == "D" else 0.0)
            )
        else:
            d = self.rnd.uniform(0.1, 0.9) * a[0]  # two unrelated signals: any delay
        return self.cap_reply(
            a[0], 0, int(min(1e9 / a[0], RATE[1]) * ms / 1000), two=True, dly=d
        )

    def scope_fill(self, s, count, smp, dtc_scale=1.0, tau=None):
        """count samples, one every (sampling + 12.5) cycles of the 42.5 MHz converter clock; 12-bit codes at 3.3 V.
        dtc_scale: the sampling board's clock against the signal's (board A: 1 / (1 + DUT_PPM)). tau: an RC in front of
        the pin (board A behind RS7 / RS2), in ns; otherwise straight edges of 10 / 13 ns."""
        dtc = (SMP2[smp] + 25) * 64 * dtc_scale
        out = []  # HRTIM counts between two samples
        for k in range(count):
            if s is None:
                v = self.rnd.uniform(0.2, 1.0)
            elif s.const:
                v = s.mean
            else:
                per = HR / s.f
                ph = (k * dtc) % per * CNT
                hi = s.duty * per * CNT
                r, f = 10.0, 13.0  # ns
                if tau:
                    sw = s.hi - s.lo
                    ec = math.exp(-hi / tau)
                    eo = math.exp(-(per * CNT - hi) / tau)
                    top = (
                        s.lo + sw * (1 - ec) / (1 - ec * eo)
                    )  # steady state of an RC on a square wave: the level at the falling edge
                    bot = s.lo + (top - s.lo) * eo  # and at the rising edge
                    v = (
                        s.hi - (s.hi - bot) * math.exp(-ph / tau)
                        if ph < hi
                        else s.lo + (top - s.lo) * math.exp(-(ph - hi) / tau)
                    )
                elif ph < r:
                    v = s.lo + (s.hi - s.lo) * ph / r
                elif ph < hi:
                    v = s.hi + (0.03 if ph < r + 15 else 0.0)
                elif ph < hi + f:
                    v = s.hi - (s.hi - s.lo) * (ph - hi) / f
                else:
                    v = s.lo
            out.append(
                max(0, min(4095, round((v + self.noise(2.0) / 1000) * 4095 / 3.3)))
            )
        return out

    def sweep(self, which, mv0, mv1, sel):
        """The DAC walks from mv0 to mv1 until the comparator on LINE changes."""
        thr = THR[sel] if sel <= 3 else sel / 1000

        def state(mv):
            if which == "S":
                self.dac_s = mv / 1000
            else:
                self.dac_g = mv / 1000
                self.tg.z = True
            line = self.settle()["LINE"]
            return int(line is not None and line.mean > thr)

        was = state(mv0)
        step = 1 if mv1 >= mv0 else -1
        mv = mv0
        hit = 0
        while mv != mv1:
            mv += step
            if state(mv) != was:
                hit = 1
                break
        if hit and which == "G":
            mv += (
                -30 if step > 0 else 30
            )  # the pass-through chatters in a band round its threshold [B]: first change seen early
        state(mv)
        return kv(hit=hit, mv=mv, code=round(mv * 4095 / 3300), **{"from": was})

    # ------------------------------------------------------------------ version 3
    TAU_D: ClassVar[dict[str, float]] = {
        "LINE": 68.0,
        "GPU": 40.0,
    }  # ns: board A's view behind RS7 / RS2 [B: X43 2026-12-08, V29 2026-12-07]
    BUSY: ClassVar[dict[str, tuple[str, ...]]] = {
        "D": ("ADC", "MET", "CAP", "DLY", "SCOPE", "CMP?", "SNIFF"),
        "T": ("ADC", "MET", "CAP", "DLY", "WATCH", "SCOPE", "SWEEP", "LAT"),
    }

    def sense_at(self, t):
        """SENSE in volts at time t: the DAC, or DAC S MOD's shape (one value a millisecond, as the program)."""
        dm = self.dm
        if dm is None:
            return self.dac_s
        tm = math.floor((t - dm["t0"]) * 1000 + 1e-6)
        if dm["cyc"] and tm >= dm["cyc"] * dm["ms"]:
            tm = 0  # done: the value at a cycle's start
        return shapes.value(dm["kind"], dm["lo"], dm["hi"], dm["ms"], max(tm, 0)) / 1000

    def nodes_at(self, t):
        """The board at an earlier time t with today's settings: what a record (LOG) saw then. No side effects."""
        b, d = self.board, self.d
        save = (b.pa8, b.gpu, b.sense)
        try:
            if b.pa8 is not None and not d["flt"] and self.dut_alive():
                b.pa8 = d["pwm"].sig(t, 3.3)
                if b.pa8 is not None and b.pa8.f:
                    b.pa8.f *= 1 + DUT_PPM
            if self.rig == "W" and self.dac_g is None:
                g = self.tg.sig(t, self.gpu_amp)
                if g is not None:
                    b.gpu = g
            b.sense = self.sense_at(t)
            return b.solve()
        finally:
            b.pa8, b.gpu, b.sense = save

    def log_node(self, dev, ch, n):
        if dev == "D":
            return {
                "DUMMY": n["DUMMY_V"],
                "LINE": n["PA1"],
                "GPU": n["PA7"],
                "SENSE": Sig.level(n["PB13"]),
                "V18": None if n["PB12"] is None else Sig.level(n["PB12"]),
                "SCL": None if n["PB0"] is None else Sig.level(n["PB0"]),
                "SDA": Sig.level(n["PB11"]),
                "VREF": Sig.level(VREF),
            }.get(ch, "bad")
        return {
            "LINE": n["LINE"],
            "OUT": n["OUT"],
            "DUMMY": n["DUMMY_V"],
            "CTRL": None if n["CTRL"] is None else Sig.level(n["CTRL"]),
            "V18": Sig.level(n["V18"]),
            "DACG": n["PWM_T"],
            "DACS": Sig.level(min(self.sense_at(self.t) or 0.0, 3.22)),
            "VREF": Sig.level(1.19),
        }.get(ch, "bad")

    def log_values(self, dev):
        """The points of the record taken so far (computed when asked: the model has no running clock)."""
        L = self.logs[dev]
        if L is None:
            return []
        end = L["t_stop"] if L["t_stop"] is not None else self.t
        got = min(
            L["n"], max(0, math.floor((end - L["t0"]) * 1000 / L["every"] + 1e-6))
        )
        while len(L["vals"]) < got:
            k = len(L["vals"])
            tk = L["t0"] + (k + 1) * L["every"] / 1000
            if L["kind"] == "CMP":
                p = self.d["pwm"] if dev == "D" else self.tg
                v = round(p.duty_counts(tk))
            elif L["kind"] == "ADC":
                sg = self.log_node(dev, L["ch"], self.nodes_at(tk))
                volts = self.rnd.uniform(0.2, 1.0) if sg is None else sg.mean
                if sg is not None and not sg.const:
                    volts += self.rnd.gauss(
                        0, (sg.hi - sg.lo) * 0.29 / math.sqrt(L["m"])
                    )
                v = round(
                    max(0.0, volts) / 3.3 * 65535
                    + self.rnd.gauss(0, 1.5 * 65535 / 4095 / math.sqrt(L["m"]))
                )
            else:  # DUTY: the mean over the window [tk - every, tk), exactly
                acc = 0.0
                for tm, w in self.pieces(tk - L["every"] / 1000, tk):
                    n = self.nodes_at(tm)
                    sg = (
                        n["PA1"]
                        if (dev == "D" and L["ch"] == "LINE")
                        else n["PA7"]
                        if dev == "D"
                        else n[L["ch"]]
                    )
                    thr = L["thr"]
                    if sg is None or sg.const or not (sg.vmin < thr < sg.vmax):
                        acc += w * float(sg is not None and sg.mean > thr)
                    else:
                        acc += w * sg.duty
                v = round(acc / (L["every"] / 1000) * 65535 + self.rnd.gauss(0, 3))
            L["vals"].append(max(0, min(65535, v)))
            if k == 0:
                L["first_ms"] = round(
                    (tk - (self.d["t_boot"] if dev == "D" else 0.0)) * 1000
                )
                p = self.d["pwm"] if dev == "D" else self.tg
                L["mod_ms"] = (
                    math.floor((tk - p.t0) * 1000 + 1e-6) if p.running(tk) else -1
                )
        return L["vals"]

    def pieces(self, t_lo, t_hi):
        """[t_lo, t_hi) cut where either generator (board A's PWM, the GPU stand-in) can change its value, on its own 1 ms
        steps: [(middle, length in s), ...]. Every piece holds one value of each."""
        cuts = {t_lo, t_hi}
        for p in (self.d["pwm"], self.tg):
            ref = p.t0 if p.mod else (p.ramp[0] if p.ramp else None)
            if ref is None:
                continue
            m = math.ceil((t_lo - ref) * 1000 - 1e-9)
            while ref + m / 1000 < t_hi - 1e-12:
                if ref + m / 1000 > t_lo:
                    cuts.add(ref + m / 1000)
                m += 1
        cs = sorted(cuts)
        return [((x + y) / 2, y - x) for x, y in zip(cs, cs[1:]) if y - x > 1e-12]

    def log_busy(self, dev):
        L = self.logs[dev]
        return (
            L is not None
            and L["kind"] != "CMP"
            and L["t_stop"] is None
            and len(self.log_values(dev)) < L["n"]
        )

    def v3(self, dev, a):
        """Commands of the version 3 programs on both boards; None when the word is not one of them."""
        c = a[0]
        if c in self.BUSY[dev] and self.log_busy(dev):
            raise Err("busy")
        if (
            dev == "T"
            and self.watch is not None
            and c not in ("WATCH?", "WATCH", "GPU", "DAC", "ID?", "ST?", "RD")
        ):
            return None
        L = self.logs[dev]
        vdda = 3300
        if c == "LOG?":
            vals = self.log_values(dev)
            if L is None:
                return kv(
                    on=0,
                    kind="NONE",
                    every=0,
                    n=0,
                    got=0,
                    m=16,
                    vdda=vdda,
                    ovr=0,
                    mod_ms=-1,
                    first_ms=0,
                )
            return kv(
                on=int(L["t_stop"] is None and len(vals) < L["n"]),
                kind=L["kind"],
                every=L["every"],
                n=L["n"],
                got=len(vals),
                m=L["m"],
                vdda=vdda,
                ovr=0,
                mod_ms=L.get("mod_ms", -1),
                first_ms=L.get("first_ms", 0),
            )
        if c == "LDUMP":
            off, cnt = int(a[1]), int(a[2])
            if len(a) != 3 or off < 0 or not 1 <= cnt <= 24:
                raise Err("syntax")
            vals = self.log_values(dev)
            return "OK d=" + "".join(
                "%04X" % (vals[i] if i < len(vals) else 0)
                for i in range(off, off + cnt)
            )
        if c == "LOG":
            if len(a) == 2 and a[1] == "STOP":
                if L is not None and L["t_stop"] is None:
                    self.log_values(dev)
                    L["t_stop"] = self.t
                return kv(got=0 if L is None else len(L["vals"]))
            if (
                L is not None
                and L["t_stop"] is None
                and len(self.log_values(dev)) < L["n"]
            ):
                raise Err("busy")
            if dev == "T" and self.watch is not None:
                raise Err("state")
            m, thr, ch = 16, None, None
            if len(a) >= 5 and a[1] == "ADC":
                ch, every, n = a[2], int(a[3]), int(a[4])
                if len(a) > 5:
                    m = int(a[5])
                if self.log_node(dev, ch, self.n) == "bad" or not 1 <= m <= 256:
                    raise Err("syntax")
            elif len(a) == 4 and a[1] == "CMP":
                every, n = int(a[2]), int(a[3])
            elif len(a) == 6 and a[1] == "DUTY":
                ch, sel, every, n = a[2], int(a[3]), int(a[4]), int(a[5])
                ok_src = ("LINE", "GPU") if dev == "D" else ("LINE", "OUT")
                if ch not in ok_src or not (0 <= sel <= 3 or 100 <= sel <= 3200):
                    raise Err("syntax")
                thr = THR[sel] if sel <= 3 else sel / 1000
            else:
                raise Err("syntax")
            if not 1 <= every <= 10000 or not 1 <= n <= 16384:
                raise Err("range")
            self.logs[dev] = {
                "kind": a[1],
                "ch": ch,
                "thr": thr,
                "every": every,
                "n": n,
                "m": m,
                "t0": self.t,
                "t_stop": None,
                "vals": [],
            }
            if dev == "D":
                self.evt(13, ("ADC", "CMP", "DUTY").index(a[1]) + 1)
            return kv(log=a[1], n=n, every=every, vdda=vdda)
        if c == "INFO?":
            fw = "dut" if dev == "D" else "tester"
            crc, ln = self.fw_crc(dev)
            nv = self.nv if dev == "D" else self.nv_t
            return kv(
                fw=fw,
                ver=3,
                uid=(
                    "0041001F3133510637383339"
                    if dev == "D"
                    else "003A0025313351063738333A"
                ),
                flash_kb=512,
                image=ln,
                crc=f"{crc:08X}",
                boots=nv["boots"],
                events=nv["total"],
                evt_kept=1,
                crash_exc=0,
                crash_pc="00000000",
                crash_boot=0,
                stack_free=13900,
                feat="shapes,tab,slew,log,scope,evt,temp,crc,selftest"
                if dev == "D"
                else "shapes,tab,slew,log,dacmod,evt,temp,crc,selftest",
            )
        if c == "CRC?":
            crc, ln = self.fw_crc(dev)
            return kv(crc=f"{crc:08X}", len=ln, same=1)
        if c == "TEMP?":
            if self.log_busy(dev):
                raise Err("busy")
            return kv(
                temp_c10=round((285 if dev == "D" else 271) + self.noise(4)), vdda=3300
            )
        if c == "CNT?":
            L2 = self.logs[dev]
            base = 3200 if dev == "D" else 2600
            if L2 is not None and L2["kind"] == "ADC":
                base += 1200 + 870 * (L2["m"] + 1)
            k = self.cnt[dev]
            return kv(
                up=round(self.t * 1000),
                cmds=k["cmds"],
                errs=k["errs"],
                unknown=k["unknown"],
                rx_err=0,
                loop_max_ns=base + round(self.rnd.uniform(0, 400)),
                cmd_max_us=round(self.t and 2000),
                tick_max_ns=1800 + round(self.rnd.uniform(0, 300)),
            )
        if c == "CNT" and len(a) == 2 and a[1] == "CLR":
            self.cnt[dev] = {"cmds": 0, "errs": 0, "unknown": 0}
            return kv(cnt=0)
        if c == "EVT?":
            nv = self.nv if dev == "D" else self.nv_t
            kept = min(nv["total"], 64)
            first = nv["total"] - kept
            cnt = 8
            if len(a) == 3:
                first, cnt = max(int(a[1]), first), int(a[2])
            elif len(a) != 1:
                raise Err("syntax")
            ev = nv["ev"][-kept:] if kept else []
            selected_events = ev[first - (nv["total"] - kept) :][:cnt]
            return (
                kv(total=nv["total"], kept=kept, boots=nv["boots"], first=first)
                + " d="
                + ",".join(
                    f"{e[0]:d}:{e[1]:d}:{e[2]:d}:{e[3]:d}" for e in selected_events
                )
            )
        if c == "EVT" and len(a) == 2 and a[1] == "CLR":
            nv = self.nv if dev == "D" else self.nv_t
            nv.update(total=0, ev=[])
            return kv(total=0)
        if c == "SELFTEST":
            if self.log_busy(dev):
                raise Err("busy")
            return kv(
                pass_=1,
                fails=0,
                dll=1,
                clk="HSE",
                vdda=3300,
                temp_c10=285,
                crc_ok=1,
                evt_ok=1,
                stack_free=13900,
                board=0,
            ).replace("pass_=", "pass=")
        if dev == "D" and c == "SCOPE":
            cnt = int(a[2])
            smp = int(a[3]) if len(a) > 3 else 0
            if not 1 <= cnt <= 8192 or not 0 <= smp <= 7:
                raise Err("syntax")
            sg = self.log_node("D", a[1], self.n)
            if sg == "bad":
                raise Err("syntax")
            self.scope_d = self.scope_fill(
                sg, cnt, smp, dtc_scale=1 / (1 + DUT_PPM), tau=self.TAU_D.get(a[1])
            )
            return kv(n=cnt, dt_ps=round((SMP2[smp] + 25) * 200000 / 17), vdda=3300)
        if dev == "D" and c == "SDUMP":
            off, cnt = int(a[1]), int(a[2])
            if len(a) != 3 or off < 0 or not 1 <= cnt <= 32:
                raise Err("unknown")
            return "OK d=" + "".join(
                f"{v:03X}" for v in (self.scope_d[off : off + cnt] + [0] * cnt)[:cnt]
            )
        if dev == "T" and c == "DAC" and len(a) >= 4 and a[1] == "S" and a[2] == "MOD":
            if len(a) == 4 and a[3] == "OFF":
                mv = round((self.sense_at(self.t) or 0) * 1000)
                self.dac_s = mv / 1000
                self.dm = None
                return kv(smod="OFF", mv=mv)
            kind = a[3]
            lo, hi, ms = int(a[4]), int(a[5]), int(a[6])
            cyc = int(a[7]) if len(a) > 7 else 0
            if (
                kind not in ("STEP", "TRI", "SINE", "SAW", "RSAW", "SQR", "TRAP", "DC")
                or not (0 <= lo <= 3300 and 0 <= hi <= 3300)
                or ms < 1
                or cyc < 0
            ):
                raise Err("range")
            self.dac_s = lo / 1000
            self.dm = {
                "kind": kind,
                "lo": lo,
                "hi": hi,
                "ms": ms,
                "cyc": cyc,
                "t0": self.t,
            }
            return kv(smod=kind)
        return None

    def fw_crc(self, dev):
        """What INFO? of a version 3 program gives: the CRC of the file in fw/v3 (the simulated boards run those)."""
        root = os.path.join(
            os.path.dirname(
                os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
            ),
            "fw",
            "v3",
        )
        try:
            if dev == "D":
                with open(os.path.join(root, "dut.bin"), "rb") as firmware_file:
                    b = firmware_file.read()
                return zlib.crc32(b), len(b)
            with open(os.path.join(root, "tester_app.bin"), "rb") as firmware_file:
                b = firmware_file.read()
            ln = struct.unpack_from("<I", b, 0x20)[0]
            return zlib.crc32(b[:ln]), ln
        except OSError:
            return 0, 0

    # ------------------------------------------------------------------ command entry points
    def command(self, dev, line):
        self.advance(0.002)
        a = line.split()
        if dev in self.cnt:
            self.cnt[dev]["cmds"] += (
                1  # as the programs: counted before it runs (CNT? counts itself)
            )
        try:
            if dev == "D":
                if not self.dut_alive():
                    return "ERR timeout"
                r = self.v3(dev, a)
                if r is None:
                    r = self.dut(a)
            elif dev == "T":
                if self.rig != "W":
                    return "ERR timeout"
                r = self.v3(dev, a)
                if r is None:
                    r = self.tester(a)
            else:
                r = self.pico(a)
        except Err as e:
            r = f"ERR {e}"
        except (IndexError, ValueError):
            r = "ERR syntax"
        if dev in self.cnt and r.startswith("ERR"):
            c = self.cnt[dev]
            c["errs"] += 1
            c["unknown"] += r == "ERR unknown"
        self.settle()
        return r

    def dut(self, a):
        d, n, c = self.d, self.n, a[0]
        if c == "ID?":
            return kv(
                fw="dut",
                ver=3,
                clk="HSE",
                hclk=170000000,
                rst=d["rst"],
                dll=1,
                baud=115200,
                filt=d["filt"],
            )
        if c in (
            "PER",
            "DUTY",
            "OUT",
            "LEVEL",
            "MOD",
            "MOD?",
            "PWM?",
            "SLEW",
            "TAB",
            "TAB?",
        ):
            lim = None if "fw_no_limits" in self.fwf else d["lim"]
            if "fw_no_limits" in self.fwf and c == "DUTY":
                d["pwm"].cmp = int(a[1])
                return kv(cmp=a[1])
            return d["pwm"].handle(a, self.t, lim, evt=self.evt)
        if c == "LIM":
            d["lim"] = (int(a[1]), int(a[2]))
            self.evt(7, 0)
            return kv(lo=a[1], hi=a[2])
        if c == "ARM":
            if a[1] == "0":
                self.disarm(1)
                return kv(armed=0)
            if d["flt"]:
                raise Err("fault")
            if d["prot_state"] and not self.state_low and "fw_no_state" not in self.fwf:
                raise Err("state")
            lease = int(a[2]) if len(a) > 2 else 0
            d["armed"], d["cause"], d["deadline"] = (
                True,
                0,
                (self.t + lease / 1000 if lease else None),
            )
            d["lease"] = lease
            self.pa9_edge()
            self.evt(2, int(bool(lease)))
            return kv(armed=1)
        if c == "KEEP":
            if d["lease"]:
                d["deadline"] = self.t + d["lease"] / 1000
            return kv(armed=int(d["armed"]))
        if c == "ST?":
            return kv(
                armed=int(d["armed"]),
                out=int(d["pwm"].out),
                flt=d["flt"],
                cause=d["cause"],
                pa9=0 if self.board.pa9 == "low" else 1,
                pa10=0 if self.state_low else 1,
                hb=int(d["hb"]),
            )
        if c == "FLTCLR":
            d["flt"] = 0
            self.evt(5, 0)
            return kv(flt=0)
        if c == "TRIP" and a[1] == "FILT?":
            return kv(filt=d["filt"])
        if (
            c == "TRIP" and a[1] == "FILT"
        ):  # the digital filter of the trips: no spikes in the model, so only stored
            if not 0 <= int(a[2]) <= 15:
                raise Err("range")
            d["filt"] = int(a[2])
            self.evt(15, d["filt"])
            return kv(filt=d["filt"])
        if c == "TRIP":
            sel = None if a[2] == "OFF" else int(a[2])
            if sel is not None and not 0 <= sel <= 3:
                raise Err("range")
            d["trip_s" if a[1] == "S" else "trip_d"] = sel
            self.evt(8, (16 if a[1] == "S" else 0) + (0 if sel is None else sel + 1))
            return kv(trip=a[1], sel=a[2])
        if c == "ADC":
            src = {
                "DUMMY": self.dummy_sig(n),
                "LINE": n["PA1"],
                "GPU": n["PA7"],
                "SENSE": Sig.level(n["PB13"]),
                "V18": None if n["PB12"] is None else Sig.level(n["PB12"]),
                "SCL": None if n["PB0"] is None else Sig.level(n["PB0"]),
                "SDA": Sig.level(n["PB11"]),
                "VREF": Sig.level(VREF),
            }[a[1]]
            return self.adc_stats(src)

        def sel_ok(x):
            return 0 <= x <= 3 or 100 <= x <= 3200

        if c == "MET":
            ms = int(a[3])
            if len(a) != 4 or not sel_ok(int(a[2])) or not 0 < ms <= 2000:
                raise Err("unknown")
            if a[1] not in ("LINE", "GPU"):
                raise Err("syntax")
            self.advance(ms / 1000)
            n = self.n
            return self.meter(
                {"LINE": n["PA1"], "GPU": n["PA7"]}[a[1]], int(a[2]), ms, ppm=DUT_PPM
            )
        if c == "CAP":
            if len(a) != 4 or not sel_ok(int(a[2])) or not 0 < int(a[3]) <= 2000:
                raise Err("unknown")
            if a[1] not in ("LINE", "GPU"):
                raise Err("syntax")
            r, self.snap_d = self.cap_run("D", a[1], int(a[2]), int(a[3]))
            return r
        if c == "DLY":
            if len(a) != 6 or not sel_ok(int(a[4])) or not 0 < int(a[5]) <= 2000:
                raise Err("unknown")
            if (
                a[1] not in ("LINE", "GPU")
                or a[2] not in ("LINE", "GPU")
                or a[1] == a[2]
            ):
                raise Err("syntax")
            return self.dly_run("D", a[1], a[2], a[3], int(a[4]), int(a[5]))
        if c == "DUMP":
            return self.dump(self.snap_d, a)
        if c == "RD":
            return "OK v=x00000000"
        if c == "BAUD":
            return kv(baud=int(a[1]))
        if c == "CMP?":

            def g(s, thr):
                return (
                    0 if s is None else int((s.mean if isinstance(s, Sig) else s) > thr)
                )

            return kv(
                c1=g(n["PA1"], 0.91),
                c2=g(n["PA7"], 0.91),
                c3=g(n["PA0"], 0.61),
                c4=g(n["PB0"], 1.21),
                c5=int(n["PB13"] > 0.61),
                c6=g(n["PB11"], 1.21),
            )
        if c == "HB":
            d["hb"] = a[1] == "1"
            return kv(hb=a[1])
        if c == "PROT":
            d["prot_state" if a[1] == "STATE" else "prot_gpu"] = a[2] == "1"
            return kv(prot=a[1], on=a[2])
        if c == "WDG":
            d["wdg"] = True
            self.evt(9, 0)
            return kv(wdg=1)
        if c == "HANG":
            self.evt(10, int(len(a) > 1 and int(a[1]) != 0))
            d["hang"], d["hang_t"] = True, self.t
            d["hang_until"] = (
                self.t + int(a[1]) / 1000 if len(a) > 1 and int(a[1]) else None
            )
            return kv(hang=a[1] if len(a) > 1 else 0)
        if c == "RESET":
            self.evt(11, 0)
            self.boot("SW")
            return "ERR timeout"
        if c == "PINS?":
            m = "output" if "fw_bus_output" in self.fwf else "analog"
            return kv(pb1=m, pb10="analog", pa8="af13", pa9="af13")
        if c == "SNIFF":
            ms = int(a[1])
            self.advance(ms / 1000)
            s, self.sniff = self.sniff, None
            return kv(n=0, data="-") if not s else kv(n=len(s.split(".")), data=s)
        raise Err("unknown")

    def dump(self, recs, a):
        off, cnt = int(a[1]), int(a[2])
        if len(a) != 3 or off < 0 or not 1 <= cnt <= 16:
            raise Err("unknown")
        return "OK d=" + ",".join(
            f"{min(65535, p):d}:{min(65535, h):d}" for p, h in recs[off : off + cnt]
        )

    def follows_gpu(self, src):
        return src == "GPU" or (
            src == "LINE" and self.n.get("LINE_BY") in ("U3", "bypass")
        )

    def tester(self, a):
        n, c = self.n, a[0]

        def sel_ok(x):
            return 0 <= x <= 3 or 100 <= x <= 3200

        if self.watch is not None and c not in (
            "WATCH?",
            "WATCH",
            "GPU",
            "DAC",
            "ID?",
            "ST?",
            "RD",
        ):
            raise Err("busy")
        if c == "ID?":
            return kv(
                fw="tester",
                ver=3,
                clk="HSE",
                hclk=170000000,
                rst="POR",
                dll=1,
                crash=0,
                loader=1,
                baud=921600,
            )
        if c == "ST?":
            g = self.tg
            return kv(
                out="Z" if g.z else int(g.out),
                level="P" if g.level is None else g.level,
                per=g.per,
                cmp=g.cmp,
                mod=int(g.running(self.t) is not None),
                dacs=-1 if self.dac_s is None else round(self.dac_s * 1000),
                dacg=-1 if self.dac_g is None else round(self.dac_g * 1000),
                vdda=3300 + round(self.noise(2)),
                watch=int(self.watch is not None),
                up=round(self.t * 1000),
                smod=int(
                    self.dm is not None
                    and not (
                        self.dm["cyc"]
                        and self.t - self.dm["t0"]
                        >= self.dm["cyc"] * self.dm["ms"] / 1000 - 1e-9
                    )
                ),
            )
        if c == "GPU":
            g = self.tg
            w = self.watch
            if a[1] == "GLITCH":
                return kv(glitch=a[2])
            if a[1] == "BLIP":
                cnt = int(a[3])
                kind = a[2]
                if len(a) != 4 or not 1 <= cnt <= 10000:
                    raise Err("unknown")
                if kind not in "LH" and not 96 <= int(kind) <= g.per - 96:
                    raise Err("range")
                if (
                    w is not None
                    and w.cur
                    and self.follows_gpu(w.src)
                    and g.out
                    and g.level is None
                    and not g.z
                ):
                    w.update()
                    per, hi = w.cur[0] / TICK, w.cur[1] / TICK
                    if kind == "L":
                        recs = [(round(per * (cnt + 1)), round(hi))]
                    elif kind == "H":
                        recs = [(round(per * (cnt + 1)), round(hi + cnt * per))]
                    else:
                        recs = [
                            (round(per), round(hi + (int(kind) - g.cmp) * CNT / TICK))
                        ] * cnt
                    w.records(recs)
                self.advance(cnt * g.per / HR)
                return kv(blip=kind, n=cnt)
            if a[1] == "GAP":
                us = int(a[2])
                if len(a) != 4 or not 1 <= us <= 5000000:
                    raise Err("unknown")
                old = g.level
                self.gap_short = (
                    us <= 11000
                )  # board A: no edge for more than 10 ms is "stale"
                g.level = int(a[3] == "1")
                self.settle()
                self.advance(us / 1e6)
                g.level = old
                self.settle()
                self.gap_short = False
                if (
                    w is not None and w.ext and a[3] == "1" and self.follows_gpu(w.src)
                ):  # the long period was a long high time
                    p, h = w.ext[-1]
                    rec = (
                        (p, p - round((w.cur[0] - w.cur[1]) / TICK))
                        if w.cur
                        else (p, h)
                    )
                    w.ext[-1] = rec
                    if w.ev:
                        w.ev[-1] = rec
                return kv(gap=us, level=a[3])
            r = self.tg.handle(a[1:], self.t, evt=lambda c, x: None)
            if a[1] == "OUT":
                self.dac_g = None
            return r
        if c == "DAC":
            v = None if a[2] == "OFF" else int(a[2]) / 1000
            if v is not None and not 0 <= v <= 3.3:
                raise Err("range")
            if a[1] == "S":
                self.dac_s = v
                self.dm = None
            else:
                self.dac_g = v
                if v is not None:
                    self.tg.z = True
            return kv(dac=a[1], mv=a[2])
        if c == "ADC":
            src = {
                "LINE": n["LINE"],
                "OUT": n["OUT"],
                "DUMMY": self.dummy_sig(n),
                "CTRL": None if n["CTRL"] is None else Sig.level(n["CTRL"]),
                "V18": Sig.level(n["V18"]),
                "DACG": n["PWM_T"],
                "DACS": Sig.level(min(self.dac_s or 0.0, 3.22)),
                "VREF": Sig.level(1.19),
            }
            if a[1] not in src:
                raise Err("syntax")
            return self.adc_stats(src[a[1]])
        if c == "MET":
            ms = int(a[3])
            if len(a) != 4 or not sel_ok(int(a[2])) or not 0 < ms <= 5000:
                raise Err("unknown")
            if a[1] not in ("LINE", "OUT"):
                raise Err("syntax")
            self.advance(ms / 1000)
            n = self.n
            return self.meter({"LINE": n["LINE"], "OUT": n["OUT"]}[a[1]], int(a[2]), ms)
        if (
            c in ("CAP", "WATCH")
            and len(a) > 1
            and a[1] == "GPU"
            and self.dac_g is not None
        ):
            raise Err("state")
        if c == "CAP":
            if len(a) != 4 or not sel_ok(int(a[2])) or not 0 < int(a[3]) <= 5000:
                raise Err("unknown")
            if a[1] not in ("LINE", "OUT", "GPU"):
                raise Err("syntax")
            r, self.snap_t = self.cap_run("T", a[1], int(a[2]), int(a[3]))
            return r
        if c == "DLY":
            if len(a) != 6 or not sel_ok(int(a[4])) or not 0 < int(a[5]) <= 5000:
                raise Err("unknown")
            if (
                a[1] not in ("LINE", "OUT", "GPU")
                or a[2] not in ("LINE", "OUT")
                or a[1] == a[2]
            ):
                raise Err("syntax")
            return self.dly_run("T", a[1], a[2], a[3], int(a[4]), int(a[5]))
        if c == "WATCH" and len(a) == 2 and a[1] == "STOP":
            self.watch = None
            return kv(watch=0)
        if c == "WATCH":
            if len(a) < 3 or not sel_ok(int(a[2])):
                raise Err("unknown")
            if a[1] not in ("LINE", "OUT", "GPU"):
                raise Err("syntax")
            trig = int(a[3]) if len(a) > 3 else 0
            if not 0 <= trig <= 100000:
                raise Err("syntax")
            sel = int(a[2])
            self.watch = Watch(
                self,
                a[1],
                THR[sel] if sel <= 3 else sel / 1000,
                (trig * 17 + 50) // 100,
            )
            return kv(watch=1)
        if c == "WATCH?":
            if self.watch is None:
                return self.cap_reply(0, 0, 0)
            w, self.watch = self.watch, None
            r, self.snap_t = w.result()
            return r if isinstance(r, str) else self.cap_reply(0, 0, 0)
        if c == "DUMP":
            return self.dump(self.snap_t, a)
        if c == "SCOPE":
            cnt = int(a[2])
            smp = int(a[3]) if len(a) > 3 else 0
            if not 1 <= cnt <= 8192:
                raise Err("unknown")
            src = {
                "LINE": n["LINE"],
                "OUT": n["OUT"],
                "DACG": n["PWM_T"],
                "DACS": Sig.level(min(self.dac_s or 0.0, 3.22)),
                "VREF": Sig.level(1.19),
                "DUMMY": self.dummy_sig(n),
                "V18": Sig.level(n["V18"]),
                "CTRL": None if n["CTRL"] is None else Sig.level(n["CTRL"]),
            }
            if a[1] not in src or not 0 <= smp <= 7:
                raise Err("syntax")
            self.scope_buf = self.scope_fill(src[a[1]], cnt, smp)
            return kv(n=cnt, dt_ps=round((SMP2[smp] + 25) * 200000 / 17), vdda=3300)
        if c == "SDUMP":
            off, cnt = int(a[1]), int(a[2])
            if len(a) != 3 or off < 0 or not 1 <= cnt <= 32:
                raise Err("unknown")
            return "OK d=" + "".join(
                f"{v:03X}" for v in (self.scope_buf[off : off + cnt] + [0] * cnt)[:cnt]
            )
        if c == "SWEEP":
            mv0, mv1, us, sel = int(a[2]), int(a[3]), int(a[4]), int(a[5])
            if len(a) != 6 or a[1] not in "SG":
                raise Err("unknown")
            if a[1] == "S":
                self.dm = None
            if not (
                sel_ok(sel)
                and 0 <= mv0 <= 3300
                and 0 <= mv1 <= 3300
                and 20 <= us <= 100000
            ):
                raise Err("range")
            return self.sweep(a[1], mv0, mv1, sel)
        if c == "RD":
            return "OK v=x00000000"
        if c == "BAUD":
            return kv(baud=int(a[1]))
        if c == "GL":
            self.gl_armed, self.gl_latched = True, False
            return kv(gl="armed")
        if c == "GL?":
            return kv(low=int(self.gl_latched))
        if c == "LAT":
            lvl0 = n["LINE"].mean if n["LINE"] is not None else 0.0
            self.dm = None
            self.dac_s = 3.3
            n2 = self.settle()
            lvl1 = n2["LINE"].mean if n2["LINE"] is not None else 0.0
            want_fall = a[1] == "F"
            if (want_fall and lvl0 > 0.9 > lvl1) or (
                not want_fall and lvl0 < 0.9 < lvl1
            ):
                ns = round((48 if want_fall else 66) + self.rnd.uniform(-6, 6) + 20)
                return kv(ns=ns, counts=round(ns / TICK))
            raise Err("timeout")
        raise Err("unknown")

    def pico(self, a):
        n, c = self.n, a[0]
        if c == "ID?":
            return kv(
                fw="pico",
                ver=2,
                clk=150000000,
                mv=1100,
                oc="off",
                baud_d=115200,
                baud_t=921600,
            )
        if c == "BAUD":
            return kv(dev=a[1], baud=int(a[2]))
        if c == "CLK":
            return kv(clk=150000000, mv=1100, oc="off", saved="none")
        if c == "PWM":
            if a[1] == "OFF":
                self.pp = None
            elif a[1] in ("LOW", "HIGH"):
                self.pp = ("lvl", int(a[1] == "HIGH"))
            else:
                self.pp = ("pwm", int(a[1]), int(a[2]) / 1e6)
            return kv(pwm=a[1])
        if c == "ADC":
            src = {
                "DUMMY": self.dummy_sig(n),
                "LINE": n["LINE"],
                "CTRL": None if n["CTRL"] is None else Sig.level(n["CTRL"]),
            }[a[1]]
            return self.adc_stats(src, n_mv=6.0)
        if c == "NRST":
            if a[1] == "PULSE":
                self.nrst = 0
                self.advance(int(a[2]) / 1000)
                self.nrst = 1
                self.boot("PIN")
            else:
                new = int(a[1])
                if new == 1 and self.nrst == 0:
                    self.nrst = 1
                    self.boot("PIN")
                self.nrst = new
            return kv(nrst=self.nrst)
        if c == "STATE":
            self.state_low = a[1] == "0"
            return kv(state=a[1])
        if c == "HB?":
            ms = int(a[1])
            t0 = self.t
            self.advance(ms / 1000)
            d = self.d
            start = d["t_boot"] + (0.0 if "fw_hb_early" in self.fwf else 3.0)
            alive = (
                self.usb_dut
                and self.nrst == 1
                and d["hb"]
                and (not d["hang"] or "fw_hb_timer" in self.fwf)
            )
            lo, hi = max(t0, start), self.t
            edges = round(max(0.0, hi - lo) * 500) if alive else 0
            return kv(
                edges=edges,
                first_ms=round((start - d["t_boot"]) * 1000) if alive else -1,
            )
        if c == "PA9?":
            return kv(level=0 if self.board.pa9 == "low" else 1, falls=self.pa9_falls)
        if c == "PA9CLR":
            self.pa9_falls = 0
            return kv(falls=0)
        if c == "FREQ":
            ms = int(a[1])
            self.advance(ms / 1000)
            s = n["LINE"]
            seen = s is not None and not s.const and (s.hi >= 2.0 or self.pico_sees_1v8)
            return kv(edges=round(s.f * ms / 1000) if seen else 0)
        if c == "I2C":
            if a[1] == "SET":
                self.board.scl, self.board.sda = (
                    (3.3 if a[2] == "1" else 0.0),
                    (3.3 if a[3] == "1" else 0.0),
                )
                return kv(scl=a[2], sda=a[3])
            if a[1] == "IDLE?":
                return kv(scl=int(self.board.scl > 1.5), sda=int(self.board.sda > 1.5))
        if c == "SNIFFWR":
            if not self.dut_alive():
                return "ERR timeout"
            addr, data = int(a[1], 16), [int(x, 16) for x in a[2:]]
            self.advance(0.3)
            ok = not (self.board.has("RI1_open") or self.board.has("SCL_SDA_swapped"))
            ev = ".".join(
                ["S", f"{addr << 1:02x}n"] + [f"{b:02x}n" for b in data[:0]] + ["P"]
            )
            return kv(acks=0, dut_n=3 if ok else 0, dut_data=ev if ok else "-")
        raise Err("unknown")

    # ------------------------------------------------------------------ operator actions
    def operator(self, action):
        k, _, v = action.partition("=")
        if k in ("sw1", "sw2", "sw3", "sw4"):
            setattr(self.board, k, v)
        elif k == "jumper":
            self.board.sense_jumper = v == "1"
        elif k == "usb_dut":
            was = self.usb_dut
            self.usb_dut = v == "1"
            if not self.usb_dut:
                self.nv["valid"] = False  # the RAM loses the event log with the power
            if self.usb_dut and not was:
                self.boot("POR")
        elif k == "none":
            pass
        else:
            raise ValueError(action)
        self.settle()
