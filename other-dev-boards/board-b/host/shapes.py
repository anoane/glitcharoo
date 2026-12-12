"""The modulation shapes of the version 3 programs (fw-src/common/shape.c), bit for bit, and the analysis of a record
(LOG) of one: what the program must have done, how the record compares with it, and how the record compares with the
reference curves of the v5.1 tools (evidence/waveforms.py reference()).

Names: the program's words (SINE, TRI, SAW, RSAW, SQR, TRAP, DC, STEP) and the v5.1 names (sine, triangle, sawtooth,
reverse-sawtooth, square, trapezoid, dc). Standard library only."""

import math
import os
import sys
from collections.abc import Iterable

sys.path.insert(
    0,
    os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "evidence"
    ),
)
import waveforms

V51 = {
    "SINE": "sine",
    "TRI": "triangle",
    "SAW": "sawtooth",
    "RSAW": "reverse-sawtooth",
    "SQR": "square",
    "TRAP": "trapezoid",
    "DC": "dc",
}
SINE_TAB = [
    min(65535, max(0, round(32767.5 * (1 + math.sin(2 * math.pi * i / 256)))))
    for i in range(256)
]
SINE_TAB.append(SINE_TAB[0])


# ------------------------------------------------------------------ shape.c, in Python
def phase(t_ms, period_ms):
    """(t mod period) / period as 0..65535, as shape_phase()."""
    r = t_ms % period_ms
    return (r << 16) // period_ms


def y(kind, ph):
    """One cycle, 0..65535 against the phase 0..65535, as shape_y()."""
    ph &= 0xFFFF
    if kind == "STEP":
        return 0 if ph < 32768 else 65535
    if kind == "SQR":
        return 65535 if ph < 32768 else 0
    if kind == "TRI":
        v = ph * 2 if ph < 32768 else (65536 - ph) * 2
        return min(v, 65535)
    if kind == "SAW":
        return ph
    if kind == "RSAW":
        return 65535 - ph
    if kind == "TRAP":
        return min(65535, ph * 4, (65536 - ph) * 4)
    if kind == "DC":
        return 32768
    if kind == "SINE":
        i, f = ph >> 8, ph & 255
        a, b = SINE_TAB[i], SINE_TAB[i + 1]
        return a + int((b - a) * f / 256)  # C: truncation towards zero
    raise ValueError(kind)


def between(a, b, yy):
    """a + (b - a) * y / 65535, rounded, as shape_between()."""
    span = b - a
    q = (abs(span) * yy + 32767) // 65535
    return a - q if span < 0 else a + q


def tab_value(tab, ph):
    pos = ph * len(tab)
    i = pos >> 16
    j = i + 1 if i + 1 < len(tab) else 0
    return between(tab[i], tab[j], pos & 0xFFFF)


def value(kind, a, b, period_ms, t_ms, tab=None):
    """The compare value (or DAC millivolts) the program writes at t_ms after the start of the modulation."""
    ph = phase(t_ms, period_ms)
    return tab_value(tab, ph) if kind == "TAB" else between(a, b, y(kind, ph))


# ------------------------------------------------------------------ analysis of a record
def lsq(xs, ys):
    """Straight line through (x, y): gain, offset, rms of the residuals."""
    n = len(xs)
    mx, my = sum(xs) / n, sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs)
    k = sum((x - mx) * (yv - my) for x, yv in zip(xs, ys)) / sxx if sxx > 0 else 0.0
    c = my - k * mx
    rms = math.sqrt(sum((yv - (k * x + c)) ** 2 for x, yv in zip(xs, ys)) / n)
    return k, c, rms


# A record's point k is taken at t_k = start + k x every ms after the modulation began, where the program's value is a
# staircase: value(m) holds from millisecond m to m + 1. start is whole for a record taken in the tick itself (LOG CMP) and
# falls somewhere inside a millisecond for one taken from the main loop (LOG ADC, LOG DUTY): fit() searches it in tenths.
#   point:   the staircase at t_k (LOG CMP, LOG ADC of a fast node)
#   window:  its mean over [t_k - every, t_k) (LOG DUTY: the meter's counters, back-to-back windows)
#   tau_ms:  the staircase through a first-order low-pass of time constant tau (LOG ADC of a filtered node, DUMMY_V)
def _cached(kind, a, b, period_ms, tab):
    memo: dict[int, float] = {}

    def at(m):
        m %= period_ms
        v = memo.get(m)
        if v is None:
            v = memo[m] = value(kind, a, b, period_ms, m, tab)
        return v

    return at


def _window(at, t, w):
    lo = t - w
    m0, m1 = math.floor(lo), math.floor(t)
    if m0 == m1:
        return at(m0)
    acc = (
        at(m0) * (m0 + 1 - lo)
        + sum(at(m) for m in range(m0 + 1, m1))
        + at(m1) * (t - m1)
    )
    return acc / w


def _lowpass(at, t, tau):
    m = math.floor(t)
    n = max(2, math.ceil(10 * tau))
    e1 = math.exp(-1 / tau)
    yv = at(m - n)
    for j in range(m - n, m):
        s = at(j)
        yv = s + (yv - s) * e1
    s = at(m)
    return s + (yv - s) * math.exp(-(t - m) / tau)


def _points(at, start_ms, every_ms, n, window, tau_ms):
    out = []
    for k in range(n):
        t = start_ms + k * every_ms
        if window:
            out.append(_window(at, t, every_ms))
        elif tau_ms > 0:
            out.append(_lowpass(at, t, tau_ms))
        else:
            out.append(at(math.floor(t + 1e-9)))
    return out


def expected(
    kind, a, b, period_ms, start_ms, every_ms, n, window=False, tab=None, tau_ms=0.0
):
    """What a record of n points should hold, in the modulation's own units (see above for start, window and tau)."""
    return _points(
        _cached(kind, a, b, period_ms, tab), start_ms, every_ms, n, window, tau_ms
    )


def fit(
    kind,
    a,
    b,
    period_ms,
    every_ms,
    meas,
    window=False,
    tab=None,
    start_ms=None,
    near=None,
    frac=True,
    tau_ms=0.0,
):
    """Lays the record over what the program did, as gain x expected + offset. start_ms: the first point's whole millisecond
    when known (the recording board ran the modulation itself: LOG? mod_ms); near: search 3 ms around it; else search one
    period. frac: the point falls inside its millisecond (main-loop records), searched in tenths. tau_ms: a number or a
    list to search. Returns dict(start_ms, gain, offset, rms, tau_ms); rms in the record's units."""
    at = _cached(kind, a, b, period_ms, tab)
    n = len(meas)
    taus = list(tau_ms) if isinstance(tau_ms, (list, tuple)) else [tau_ms]

    def one(s, tau):
        e = _points(at, s, every_ms, n, window, tau)
        if max(e) == min(e):
            mm = sum(meas) / n
            k, c, rms = 1.0, mm - e[0], math.sqrt(sum((m - mm) ** 2 for m in meas) / n)
        else:
            k, c, rms = lsq(e, meas)
        if k < 0:
            rms = (
                math.inf
            )  # a square or a sine half a period on is the same shape upside down
        return {"start_ms": s, "gain": k, "offset": c, "rms": rms, "tau_ms": tau}

    def best(cands):
        return min(cands, key=lambda f: f["rms"])

    ints: Iterable[int]
    if start_ms is not None:
        ints = [start_ms]
    elif near is not None:
        ints = range(near - 3, near + 4)
    else:
        ints = range(period_ms)
    f = best([one(s + (0.5 if frac else 0), taus[len(taus) // 2]) for s in ints])
    if not frac and len(taus) == 1:
        return f
    s0 = math.floor(f["start_ms"])
    fr = (
        [s0 + j / 10 for j in range(10)]
        if start_ms is not None
        else [s0 + j / 10 for j in range(-10, 20)]
    )
    if not frac:
        fr = [s0]
    return best([one(s, tau) for s in fr for tau in taus])


def reference_error(
    kind,
    meas,
    start_ms,
    every_ms,
    period_ms,
    lo,
    hi,
    window=False,
    oversample=64,
    tau_ms=0.0,
):
    """The record against the v5.1 reference curve of the shape (waveforms.reference, continuous in time, not the program's
    1 ms steps), both scaled 0..1 between lo and hi. Returns dict(rms, max) as fractions of the span, and the
    reference values. The reference is measured as the record was: the mean over its window (LOG DUTY), or through the
    same low-pass (tau_ms)."""
    if kind not in V51:
        raise ValueError(kind)
    ref = waveforms.reference(V51[kind], 4097)  # one cycle, 4097 points, (x, y)

    def r_at(t_ms):
        p = (t_ms / period_ms) % 1.0
        i = min(4095, int(p * 4096))
        f = p * 4096 - i
        return ref[i][1] + (ref[i + 1][1] - ref[i][1]) * f

    def r_lp(t):
        dt = 1.0 / oversample
        x = t - 10 * tau_ms
        yv = r_at(x)
        e = math.exp(-dt / tau_ms)
        while x < t - 1e-12:
            h = min(dt, t - x)
            s = r_at(x + h / 2)
            yv = s + (yv - s) * (e if h == dt else math.exp(-h / tau_ms))
            x += h
        return yv

    span = hi - lo
    errs = []
    refs = []
    for k, m in enumerate(meas):
        t = start_ms + k * every_ms
        if window:
            rv = (
                sum(
                    r_at(t - every_ms + (j + 0.5) * every_ms / oversample)
                    for j in range(oversample)
                )
                / oversample
            )
        elif tau_ms > 0:
            rv = r_lp(t)
        else:
            rv = r_at(t)
        refs.append(rv)
        errs.append((m - lo) / span - rv if span else 0.0)
    return {
        "rms": math.sqrt(sum(e * e for e in errs) / len(errs)),
        "max": max(abs(e) for e in errs),
    }, refs
