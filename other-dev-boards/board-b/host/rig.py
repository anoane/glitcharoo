"""Host side of the test rig: the link to the three devices and the measurement helpers the tests use.

Two rigs:
  P  board A + Pico 2 W                      (the Pico is stimulus, meter and UART bridge)
  W  board A + Pico 2 W + second WeAct board (the WeAct does the precise stimulus and measurement;
                                              the Pico stays as bridge and for the slow signals)
"""

from __future__ import annotations

import time
from typing import ClassVar

HR = 170e6 * 32  # HRTIM counts per second
PER_675K = 8059
CNT = 1e9 / HR  # ns, one HRTIM count: 0.184 ns
TICK = 1e9 / 170e6  # ns, one count of the edge timers: 5.88 ns


class DevErr(Exception):
    def __init__(self, dev, cmd, reply):
        super().__init__(f'{dev} "{cmd}" -> {reply}')
        self.code = reply.split()[1] if len(reply.split()) > 1 else "?"


def parse(reply):
    out = {}
    for tok in reply.split()[1:]:
        k, _, v = tok.partition("=")
        try:
            out[k] = int(v)
        except ValueError:
            out[k] = v
    return out


# ----------------------------------------------------------------------------------------------- links
class SimLink:
    """Talks to the simulated bench. Operator actions are applied directly."""

    real = False

    def __init__(self, bench):
        self.bench = bench

    def cmd(self, dev, line, timeout=1.0):
        return self.bench.command(dev, line)

    def sleep(self, s):
        self.bench.advance(s)

    def operator(self, action, text):
        self.bench.operator(action)


class SerialLink:
    """Talks to the Pico over USB serial. The Pico forwards lines that start with D or T."""

    real = True

    def __init__(self, port, auto=False):
        import serial  # pip install pyserial

        self.s = serial.Serial(port, 115200, timeout=0.2)
        self.auto = auto
        time.sleep(0.3)
        self.s.reset_input_buffer()

    def cmd(self, dev, line, timeout=1.0):
        self.s.reset_input_buffer()
        self.s.write(f"{dev} {line} @{int(timeout * 1000)}\n".encode())
        end = time.time() + timeout + 1.0
        buf = b""
        while time.time() < end:
            buf += self.s.read_until(
                b"\n"
            )  # comes back with the line, not after a fixed wait
            while (
                b"\n" in buf
            ):  # a line can arrive in two parts, either side of the port's own time-out
                raw, _, buf = buf.partition(b"\n")
                r = raw.decode(errors="replace").strip()
                if r.startswith(("OK", "ERR")):
                    return r
        return "ERR timeout"

    def sync(self, devs="DT", fast=921600):
        """Finds the speed of each serial link behind the Pico and sets the Pico to it. The version 2 programs of the
        two WeAct boards speak 921600 baud; version 1 programs and the resident loader of the second WeAct 115200.
        Returns {device: ID? answer or None}."""
        out: dict[str, str | None] = {}
        for dev in devs:
            out[dev] = None
            for b in (fast, 115200):
                self.cmd(
                    "P", f"BAUD {dev} {b}"
                )  # a version 1 Pico does not know this and stays at 115200
                r = self.cmd(dev, "ID?", 0.25)
                if not r.startswith("OK"):
                    r = self.cmd(dev, "ID?", 0.25)
                if r.startswith("OK"):
                    out[dev] = r
                    break
        return out

    def sleep(self, s):
        time.sleep(s)

    ack_file = None  # set by --ack-file: an operator step waits for this file instead of the Enter key

    def operator(self, action, text):
        if action == "none" and self.auto:
            return
        if self.ack_file:
            import os

            print(f"\n>>> {text}\n    waiting for the file {self.ack_file}", flush=True)
            while not os.path.exists(self.ack_file):
                time.sleep(0.2)
            os.remove(self.ack_file)
            return
        input(f"\n>>> {text}\n    then press Enter ")


# ----------------------------------------------------------------------------------------------- results
class Check:
    def __init__(self, name, ok, value, expect, note=""):
        self.name, self.ok, self.value, self.expect, self.note = (
            name,
            ok,
            value,
            expect,
            note,
        )


class Skip(Exception):
    pass


class Cap:
    """One answer of an edge timer (CAP, DLY, WATCH?), times in ns. For DLY, hi is the delay."""

    def __init__(self, r):
        def g(k):
            return r.get(k, 0) or 0

        k = "dly" if "dly_mean" in r else "hi"
        self.n, self.miss, self.extra, self.gaps, self.ovf, self.fill, self.snap = (
            g("n"),
            g("miss"),
            g("extra"),
            g("gaps"),
            g("ovf"),
            g("fill"),
            g("snap"),
        )
        self.tpos = r.get("tpos", -1)
        self.per, self.per_min, self.per_max, self.per_sd = (
            g("per_mean") / 1000,
            g("per_min") / 1000,
            g("per_max") / 1000,
            g("per_sd") / 1000,
        )
        self.hi, self.hi_min, self.hi_max, self.hi_sd = (
            g(k + "_mean") / 1000,
            g(k + "_min") / 1000,
            g(k + "_max") / 1000,
            g(k + "_sd") / 1000,
        )
        self.lo_min, self.lo_max = g("lo_min") / 1000, g("lo_max") / 1000
        self.per_max_ns, self.hi_max_ns, self.lo_max_ns = (
            g("per_max_ns"),
            g("hi_max_ns"),
            g("lo_max_ns"),
        )  # these do not stop at 2.1 ms

    @property
    def lost(self):
        return (self.miss, self.extra, self.gaps)

    def __repr__(self):
        return f"n={self.n} per={self.per:.3f} hi={self.hi:.3f} lost={self.lost}"


class Meas:
    def __init__(self, duty, f, lo, hi, mid):
        self.duty, self.f, self.lo, self.hi, self.mid = duty, f, lo, hi, mid

    def __repr__(self):
        return f"duty={self.duty:.4f} f={self.f} lo={self.lo:.2f} hi={self.hi:.2f} mid={self.mid:.3f}"


# ----------------------------------------------------------------------------------------------- the rig
class Rig:
    def __init__(self, link, kind, gpu_amp=3.3, verbose=False):
        if kind not in ("P", "W"):
            raise AssertionError("rig kind must be P or W")
        self.link, self.kind, self.gpu_amp, self.verbose = link, kind, gpu_amp, verbose
        self.sw = {"sw1": None, "sw2": None, "sw3": None, "sw4": None}
        self.jumper = None
        self.checks = []
        self.summary = None
        self.filter_used = None
        self.gpu_duty = 0.30
        self.n_adc = 400 if kind == "W" else 4000
        self.trip_filt = None  # board A's trip filter for the run (TRIP FILT); None: leave board A's own
        self.rec = (
            None  # host/record.py Recorder when the run is recorded (--record DIR)
        )
        self._t0, self._last = time.monotonic(), -1.0

    # ---- evidence (--record): observation rows in the formats of evidence/; nothing happens without a recorder
    def obs(self, kind, **row):
        if self.rec:
            self.rec.obs(kind, **row)

    def stamp(self):
        """Seconds since the start of the run, strictly increasing (ms steps): the time column of an observation."""
        self._last = max(
            round(time.monotonic() - self._t0, 3), round(self._last + 0.001, 3)
        )
        return self._last

    @property
    def run_name(self):
        return self.rec.name if self.rec else "run"

    def tol(self, f=675e3):
        """Allowed duty error of the rig's own meter: a fixed part plus 8 ns of edge asymmetry."""
        return 0.006 + 8e-9 * f if self.kind == "W" else 0.05

    @property
    def tol_duty(self):
        return self.tol()

    @staticmethod
    def dtol(f=675e3):
        """Allowed duty error of board A's own meter."""
        return 0.008 + 8e-9 * f

    # ---- raw commands
    def _c(self, dev, line, timeout=1.0, ok_err=()):
        r = self.link.cmd(dev, line, timeout)
        if self.verbose:
            print(f"      {dev} {line:28s} -> {r}")
        if r.startswith("OK"):
            return parse(r)
        e = DevErr(dev, line, r)
        if e.code in ok_err:
            return {"err": e.code}
        raise e

    def raw(self, dev, line, timeout=1.0):
        """The answer as text, for answers that are not key=value numbers (hex dumps)."""
        r = self.link.cmd(dev, line, timeout)
        if not r.startswith("OK"):
            raise DevErr(dev, line, r)
        return r

    def d(self, line, **k):
        return self._c("D", line, **k)

    def t(self, line, **k):
        return self._c("T", line, **k)

    def p(self, line, **k):
        return self._c("P", line, **k)

    def wait(self, s):
        self.link.sleep(s)

    # ---- operator
    NAMES: ClassVar[dict[str, str]] = {
        "sw1": "SW1",
        "sw2": "SW2",
        "sw3": "SW3",
        "sw4": "SW4",
    }
    # Slider side as on the V4.3 build page, confirmed on the bench on 2026-12-07 for SW2, SW3 and SW4.
    SIDE: ClassVar[dict[tuple[str, str], str]] = {
        ("sw1", "PASSIVE"): "left",
        ("sw1", "ACTIVE"): "right",
        ("sw2", "PASSIVE"): "left",
        ("sw2", "ACTIVE"): "right",
        ("sw3", "SAFE"): "left",
        ("sw3", "ARM"): "right",
        ("sw4", "DUMMY"): "left",
        ("sw4", "GPU"): "right",
    }

    def switches(self, **want):
        for k, v in want.items():
            if v is not None and self.sw[k] != v:
                self.link.operator(
                    f"{k}={v}", f"Set {self.NAMES[k]} to {v} (slider {self.SIDE[k, v]})"
                )
                self.sw[k] = v

    def set_jumper(self, on):
        if self.jumper != on:
            self.link.operator(
                f"jumper={int(on)}",
                ("Fit" if on else "Remove")
                + " the jumper wire from hole G45 (DUMMY_V) to hole A36 (SENSE)",
            )
            self.jumper = on

    def operator(self, action, text):
        self.link.operator(action, text)

    # ---- checks
    def check(self, name, value, lo=None, hi=None, unit="", note=""):
        ok = (
            value is not None
            and (lo is None or value >= lo)
            and (hi is None or value <= hi)
        )

        def g(v):
            return "" if v is None else (str(v) if isinstance(v, int) else f"{v:.4g}")

        exp = (
            f"at most {g(hi)}"
            if lo is None
            else (f"at least {g(lo)}" if hi is None else f"{g(lo)} to {g(hi)}")
        ) + (f" {unit}" if unit else "")
        self.checks.append(
            Check(
                name,
                ok,
                value
                if value is None or isinstance(value, (int, str))
                else round(value, 5),
                exp,
                note,
            )
        )
        return ok

    def equal(self, name, value, want, note=""):
        self.checks.append(Check(name, value == want, value, f"= {want}", note))
        return value == want

    def info(self, name, value, note=""):
        self.checks.append(
            Check(
                name,
                None,
                value if not isinstance(value, float) else round(value, 5),
                "for information",
                note,
            )
        )

    # ---- GPU stand-in on PWM IN
    def gpu_pwm(self, f=675e3, duty=None):
        duty = self.gpu_duty if duty is None else duty
        if self.kind == "W":
            per = round(HR / f)
            self.t("DAC G OFF")
            self.t(f"GPU PER {per}")
            self.t(f"GPU DUTY {max(96, min(per - 96, round(duty * per)))}")
            self.t("GPU LEVEL P")
            self.t("GPU OUT 1")
        else:
            self.p(f"PWM {round(f)} {round(duty * 1e6)}")
        self.wait(0.02)

    def gpu_level(self, v):
        if self.kind == "W":
            self.t("DAC G OFF")
            self.t("GPU OUT 1")
            self.t(f"GPU LEVEL {int(v)}")
        else:
            self.p("PWM HIGH" if v else "PWM LOW")
        self.wait(0.02)

    def gpu_off(self):
        if self.kind == "W":
            self.t("DAC G OFF")
            self.t("GPU OUT Z")
        else:
            self.p("PWM OFF")
        self.wait(0.02)

    # ---- board A's own PWM
    def dut_pwm(self, f=675e3, duty=0.70):
        per = round(HR / f)
        cmp_ = max(96, min(per - 96, round(duty * per)))
        self.d(f"PER {per}")
        self.d(f"DUTY {cmp_}")
        self.d("LEVEL P")
        self.d("OUT 1")
        self.wait(0.02)
        return per, cmp_

    def arm(self, lease=0):
        return self.d(f"ARM 1 {lease}" if lease else "ARM 1")

    def disarm(self):
        return self.d("ARM 0")

    def status(self):
        return self.d("ST?")

    def reset_dut(self, settle=0.3):
        self.p("NRST PULSE 20", timeout=2.0)
        self.wait(settle)

    def baseline(self):
        """Known starting state for every test."""
        try:
            self.d("ARM 0", timeout=0.5)
        except DevErr:
            self.reset_dut()
        self.p("STATE 0")
        for c in (
            "FLTCLR",
            "TRIP S OFF",
            "TRIP D OFF",
            "MOD OFF",
            "LEVEL P",
            "PROT STATE 1",
            "PROT GPU 0",
            "LIM 96 65535",
            "HB 1",
        ):
            self.d(c)
        self.dut_pwm(675e3, 0.70)
        if self.kind == "W":
            self.t("DAC S OFF")
            self.t("GPU MOD OFF")
        self.gpu_pwm(675e3, 0.30)
        self.gpu_duty = 0.30

    # ---- measurements
    def adc(self, node, n=None):
        """Voltage statistics on a node, in volts: dict(min, mean, max, mid). mid is the share of samples between the two logic levels."""
        n = n or self.n_adc
        if self.kind == "W" and node in ("LINE", "OUT", "DUMMY", "CTRL", "V18"):
            r = self.t(f"ADC {node} {n}")
        elif node in ("LINE", "DUMMY", "CTRL"):
            r = self.p(f"ADC {node} {n}", timeout=3.0)
        else:
            raise Skip(f"{node} cannot be measured in rig {self.kind}")

        def p(k):
            return (
                r[k] / 1000 if k in r else None
            )  # 1st / 99th percentile: programs of 2026-12-07 and later

        return {
            "min": r["min"] / 1000,
            "mean": r["mean"] / 1000,
            "max": r["max"] / 1000,
            "mid": r.get("mid", 0) / 1e6,
            "p1": p("p1"),
            "p99": p("p99"),
        }

    def wave(self, node="LINE", ms=50):
        """Duty, frequency and levels of a logic signal. The levels are the 1st and 99th percentile of the samples where the
        program gives them: the extremes catch rare spikes after the edges (bench, 2026-12-07: LINE driven by U1 at 1.84 V
        read 1.88 V in one run and 2.00 V in the next as the largest of 400 samples)."""
        a = self.adc(node)
        lo = a["p1"] if a.get("p1") is not None else a["min"]
        hi = a["p99"] if a.get("p99") is not None else a["max"]
        if self.kind == "W":
            m = self.t(f"MET {node} 2 {ms}", timeout=2.0)
            return Meas(
                m["duty_ppm"] / 1e6,
                m["f_mHz"] / 1000 if m["edges"] else 0.0,
                lo,
                hi,
                a["mid"],
            )
        if a["max"] - a["min"] > 0.5:
            duty = (a["mean"] - a["min"]) / (a["max"] - a["min"])
        else:
            duty = 1.0 if a["mean"] > 0.9 else 0.0
        f = None
        if node == "LINE":
            e = self.p(f"FREQ {ms}", timeout=2.0)["edges"]
            f = e / (ms / 1000) if e else None
        return Meas(duty, f, a["min"], a["max"], a["mid"])

    # ---- version 2 instruments: edge timer, sampler (second WeAct; the edge timer also on board A)
    _ver = None

    def versions(self, again=False):
        """(board A, second WeAct) protocol versions. Version 1 programs have no edge timer and no thresholds in mV."""
        if self._ver is None or again:
            self._ver = (
                self.d("ID?").get("ver", 1),
                self.t("ID?").get("ver", 1) if self.kind == "W" else 0,
            )
        return self._ver

    def need(self, dut=1, tester=2):
        dv, tv = self.versions()
        if tv < tester:
            raise Skip(
                "needs version 2 of the second WeAct program: load fw/tester.bin"
            )
        if dv < dut:
            raise Skip(
                "needs version 2 of the board A program: load fw/dut_bus.bin (or fw/dut.bin with the link on PC10/PC11)"
            )

    def cap(self, src="LINE", thr=900, ms=300, dev="T"):
        """Every period for ms: Cap with period and high time in ns. thr in mV (0..3 = the four fixed levels)."""
        return Cap(self._c(dev, f"CAP {src} {thr} {ms}", timeout=ms / 1000 + 1.5))

    def dly(self, ref, sig, edge, thr=900, ms=300, dev="T"):
        """Delay from each edge of ref to the next edge of sig. edge: R or F."""
        return Cap(
            self._c(dev, f"DLY {ref} {sig} {edge} {thr} {ms}", timeout=ms / 1000 + 1.5)
        )

    def watch(self, src="LINE", thr=900, trig_ns=0):
        """Starts the edge timer of the second WeAct in the background. With trig_ns it freezes its record of single
        periods 1024 periods after the first one that differs by more than that from the first eight."""
        self.t(f"WATCH {src} {thr}" + (f" {trig_ns}" if trig_ns else ""))

    def watch_end(self, records=True):
        """Stops it: (Cap, [(period, high time), ...] in counts of 5.88 ns, oldest first)."""
        c = Cap(self.t("WATCH?"))
        return c, (self.records(0, c.snap) if records else [])

    def records(self, first, count, dev="T"):
        """Single periods from the record of the last edge timer run: [(period, high time), ...] in counts of 5.88 ns."""
        recs = []
        v, self.verbose = self.verbose, False
        try:
            for off in range(max(0, first), first + count, 16):
                d = (
                    self.raw(dev, f"DUMP {off} {min(16, first + count - off)}")
                    .partition("d=")[2]
                    .strip()
                )
                recs += [
                    tuple(int(x) for x in q.split(":"))
                    for q in d.split(",")
                    if ":" in q
                ]
        finally:
            self.verbose = v
        return recs

    def scope(self, ch="LINE", n=8192, smp=0, dev="T"):
        """n samples of the converter, in volts, and the time between two of them in HRTIM counts (1920 at smp 0).
        With a signal from the same crystal, sample k sits at phase (k * step) mod period: fold them to one period.
        dev='D': board A's own sampler (version 3), on its pins (LINE behind RS7, GPU behind RS2, DUMMY, SENSE ...)."""
        r = self._c(dev, f"SCOPE {ch} {n} {smp}", timeout=3.0)
        out = []
        v, self.verbose = self.verbose, False
        try:
            for off in range(0, r["n"], 32):
                d = (
                    self.raw(dev, f"SDUMP {off} {min(32, r['n'] - off)}")
                    .partition("d=")[2]
                    .strip()
                )
                out += [
                    int(d[i : i + 3], 16) * r["vdda"] / 4095 / 1000
                    for i in range(0, len(d) - 2, 3)
                ]
        finally:
            self.verbose = v
        return out, round(r["dt_ps"] / (CNT * 1000))

    # ---- version 3 programs: records (LOG), what a program says about itself
    def log(self, dev, spec):
        """Starts a record on board A ('D') or the second WeAct ('T'): spec as after the word LOG, for example
        'ADC DUMMY 1 400 16', 'CMP 1 400', 'DUTY LINE 900 2 200'."""
        return self._c(dev, f"LOG {spec}")

    def log_wait(self, dev, timeout=10.0):
        """Waits until the record is complete; LOG? of the end."""
        end = time.monotonic() + timeout
        while True:
            st = self._c(dev, "LOG?")
            if not st["on"] or st["got"] >= st["n"]:
                return st
            if time.monotonic() > end and self.link.real:
                raise DevErr(dev, "LOG?", f"ERR timeout got={st['got']} of {st['n']}")
            self.wait(max(0.02, min(0.5, (st["n"] - st["got"]) * st["every"] / 1000)))

    def log_read(self, dev, n):
        """The first n points of the last record, 0..65535 each."""
        out = []
        v, self.verbose = self.verbose, False
        try:
            for off in range(0, n, 24):
                d = (
                    self.raw(dev, f"LDUMP {off} {min(24, n - off)}")
                    .partition("d=")[2]
                    .strip()
                )
                out += [int(d[i : i + 4], 16) for i in range(0, len(d) - 3, 4)]
        finally:
            self.verbose = v
        return out[:n]

    def record(self, dev, spec, n=None, timeout=10.0):
        """Starts a record, waits for it and reads it: (points, LOG? of the end)."""
        self.log(dev, spec)
        st = self.log_wait(dev, timeout)
        return self.log_read(dev, st["got"] if n is None else n), st

    @staticmethod
    def fold(volts, step, per):
        """Samples of a signal from the same crystal, one every step HRTIM counts, put in order of their phase in one
        period of per counts: [(phase in counts, volts), ...]. With step and per coprime every phase is hit once."""
        return sorted(((k * step) % per, v) for k, v in enumerate(volts))

    def dummy(self):
        return self.adc("DUMMY")["mean"]

    def ctrl(self):
        return self.adc("CTRL", 200)["mean"]

    def dut_adc(self, ch, n=64):
        return self.d(f"ADC {ch} {n}")["mean"] / 1000

    def dut_thr(self, src):
        """Threshold for board A's comparators: the middle of the swing where the program takes millivolts (version 2).
        Version 1 has only 0.91 V: on the 3.3 V edge behind RS2 that reads a 30 % duty as 32.7 % (seen on the bench)."""
        if self.versions()[0] < 2:
            return 2
        return 1650 if src == "GPU" and self.gpu_amp > 2.5 else 900

    def dut_wave(self, src, ms=50, thr=None):
        """Duty and frequency as board A's comparator sees them; thr in mV (version 2 only), else the usual threshold."""
        if thr is None or self.versions()[0] < 2:
            thr = self.dut_thr(src)
        m = self.d(f"MET {src} {max(100, min(3200, round(thr)))} {ms}", timeout=2.0)
        return m["duty_ppm"] / 1e6, (m["f_mHz"] / 1000 if m["edges"] else 0.0)

    def sense(self, volts):
        if self.kind != "W":
            raise Skip("needs the second WeAct board (DAC on SENSE)")
        self.t("DAC S OFF" if volts is None else f"DAC S {round(volts * 1000)}")
        self.wait(0.005)
