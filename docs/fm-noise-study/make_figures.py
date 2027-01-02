"""The noise study's figures, from the runs beside this file (level.csv, drop.csv:
scripts/fm_noise_study.py's output) and, for SINAD, its simulated receiver.

    QRQDELTA_PROFILE=fm python docs/fm-noise-study/make_figures.py

Writes fig1-fixed, fig2-moving, fig3-sinad and fig4-drop (.svg, for the paper) and
speed-light / speed-dark (.svg, for README.md).
"""

import csv
import math
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parents[1] / "scripts")]
import fm_noise_study as study  # noqa: E402  (caps the BLAS threads: before numpy)

import numpy as np  # noqa: E402

THEMES = {  # surface, ink, secondary ink, grid, axis, series
    "light": ("#ffffff", "#191919", "#666666", "#e7e7e7", "#c2c2c2", ("#257de0", "#f47230", "#00b894")),
    "dark": ("#0d1117", "#efefef", "#9c9c9c", "#303030", "#474747", ("#338ced", "#e76624", "#00a888")),  # GitHub's page
}
W, H, LEFT, RIGHT, TOP, BOTTOM = 760, 400, 58, 150, 62, 52
SENSITIVITY_SINAD_DB = 12  # the level a radio's data sheet quotes its sensitivity at


def rows(name):
    with (HERE / f"{name}.csv").open() as fh:
        return list(csv.DictReader(fh))


def rates():
    """(radio, condition) -> [(CNR, mean, min, max in kbps)], falling to the lowest level run."""
    g = defaultdict(list)
    for r in rows("level"):
        g[(r["radio"], r["condition"], int(r["cnr"]))].append(float(r["bps"]) / 1000)
    out = defaultdict(list)
    for (radio, cond, cnr), v in sorted(g.items()):
        out[(radio, cond)].append((cnr, float(np.mean(v)), min(v), max(v)))
    return out


class Chart:
    """One line chart: a title, a y label, direct labels at the line ends, or a legend row."""

    def __init__(self, title, ylabel, x, y, yticks, theme="light", log=False, xlabel="Carrier-to-noise ratio in 15 kHz, dB",
                 xstep=5, yfmt="{:g}"):
        self.bg, self.ink, self.ink2, self.grid, self.axis, self.colors = THEMES[theme]
        self.x0, self.x1, self.y0, self.y1, self.log = *x, *y, log
        self.body, self.marks, self.legend = [], [], []
        self.body.append(self.text(LEFT - 46, 20, title, 15, self.ink, weight=600))
        self.ylabel = ylabel
        for v in yticks:
            py = self.py(v)
            self.body.append(f'<line x1="{LEFT}" x2="{W - RIGHT}" y1="{py:.1f}" y2="{py:.1f}" stroke="{self.grid}"/>')
            self.body.append(self.text(LEFT - 8, py + 4, yfmt.format(v), 12, self.ink2, "end"))
        for v in range(math.ceil(self.x0 / xstep) * xstep, int(self.x1) + 1, xstep):
            self.body.append(self.text(self.px(v), H - BOTTOM + 18, f"{v}".replace("-", "\u2212"), 12, self.ink2, "middle"))
        self.body.append(f'<line x1="{LEFT}" x2="{W - RIGHT}" y1="{H - BOTTOM}" y2="{H - BOTTOM}" stroke="{self.axis}"/>')
        self.body.append(self.text((LEFT + W - RIGHT) / 2, H - 12, xlabel, 12, self.ink2, "middle"))

    @staticmethod
    def text(x, y, s, size, fill, anchor="start", weight=400):
        return f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" font-weight="{weight}" fill="{fill}" text-anchor="{anchor}">{s}</text>'

    def px(self, v):
        return LEFT + (v - self.x0) / (self.x1 - self.x0) * (W - LEFT - RIGHT)

    def py(self, v):
        a, b, v = (math.log10(u) for u in (self.y0, self.y1, v)) if self.log else (self.y0, self.y1, v)
        return H - BOTTOM - (v - a) / (b - a) * (H - TOP - BOTTOM)

    def line(self, pts, slot, name, end=None, band=None, dots=True):
        """`pts` [(x, y)]; `end`: the label at its right end; `band` [(x, low, high)], a wash."""
        c = self.colors[slot]
        ok = [(x, y) for x, y in pts if x >= self.x0 and (not self.log or y >= self.y0)]
        xy = [f"{self.px(x):.1f},{self.py(y):.1f}" for x, y in ok]
        if band:
            edge = [f"{self.px(x):.1f},{self.py(hi):.1f}" for x, _, hi in band]
            edge += [f"{self.px(x):.1f},{self.py(lo):.1f}" for x, lo, _ in reversed(band)]
            self.body.append(f'<polygon points="{" ".join(edge)}" fill="{c}" fill-opacity="0.12"/>')
        self.marks.append(f'<polyline points="{" ".join(xy)}" fill="none" stroke="{c}" stroke-width="2" '
                          'stroke-linejoin="round" stroke-linecap="round"/>')
        for p in xy if dots else ():
            x, y = p.split(",")
            self.marks.append(f'<circle cx="{x}" cy="{y}" r="4" fill="{c}" stroke="{self.bg}" stroke-width="2"/>')
        if end:
            self.marks.append(self.text(W - RIGHT + 12, self.py(ok[-1][1]) + 4, end, 12, self.ink))
        self.legend.append((c, name, end))

    def vline(self, x, label, y=TOP + 12):
        px = self.px(x)
        self.body.append(f'<line x1="{px:.1f}" x2="{px:.1f}" y1="{TOP}" y2="{H - BOTTOM}" stroke="{self.ink2}" '
                         'stroke-width="1.5" stroke-dasharray="6 4"/>')
        self.marks.append(self.text(px + 7, y, label, 12, self.ink2))

    def write(self, name):
        x, head = LEFT - 46, []
        head.append(self.text(x, 42, self.ylabel, 12, self.ink2))
        x = W - 12
        for c, s, _ in reversed(self.legend) if not all(end for *_, end in self.legend) else ():
            x -= 6.6 * len(s)
            head.append(self.text(x, 42, s, 12, self.ink2))
            head.append(f'<line x1="{x - 22:.1f}" x2="{x - 6:.1f}" y1="38" y2="38" stroke="{c}" stroke-width="3" stroke-linecap="round"/>')
            x -= 38
        (HERE / f"{name}.svg").write_text(
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
            'font-family="system-ui, -apple-system, \'Segoe UI\', Helvetica, Arial, sans-serif">\n'
            f'<rect width="{W}" height="{H}" fill="{self.bg}"/>\n' + "\n".join(head + self.body + self.marks) + "\n</svg>\n")


def mean(points):
    return [(x, m) for x, m, _, _ in points]


def main():
    r = rates()
    mic, flat, narrow = (r[(k, "static")] for k in ("mic", "flat", "mic-narrow"))
    town = r[("mic", "mobile-urban")]

    for theme in THEMES:
        c = Chart("Speed against signal, simulated", "kbps", (-6, 30), (0, 22), range(0, 21, 5), theme,
                  xlabel="Signal over noise, dB")
        c.line(mean(flat), 0, "9600 port", "9600 port, WIDE")
        c.line(mean(mic), 1, "Microphone", "Mic, NARROW")
        c.line(mean(town), 2, "Driving in town", "Mic, driving in town")
        c.write(f"speed-{theme}")

    c = Chart("Fixed stations", "Net rate, kbps (log scale)", (-4, 30), (0.02, 30), (0.03, 0.1, 0.3, 1, 3, 10, 30), log=True)
    c.line(mean(flat), 0, "Flat, WIDE")
    c.line(mean(mic), 1, "Mic, 25 kHz")
    c.line(mean(narrow), 2, "Mic, 12.5 kHz")
    c.write("fig1-fixed")

    c = Chart("Fixed and moving, mic radio on 25 kHz", "Net rate, kbps (band: lowest to highest seed)", (-6, 30), (0, 12),
              range(0, 13, 2))
    c.line(mean(mic), 1, "Fixed", "Fixed")
    c.line(mean(town), 2, "Moving in town", "Moving in town", band=[(x, lo, hi) for x, _, lo, hi in town])
    c.write("fig2-moving")

    xs = np.arange(-6, 30.1, 1.0)
    c = Chart("What a listener hears at the same levels", "SINAD of a 1 kHz tone, dB", (-6, 30), (0, 45), range(0, 46, 10))
    at = {}
    for slot, radio, name in ((1, "mic", "25 kHz radio"), (2, "mic-narrow", "12.5 kHz radio")):
        y = [float(np.mean([study.sinad_db(radio, x, s) for s in range(4)])) for x in xs]
        at[radio] = float(np.interp(SENSITIVITY_SINAD_DB, y, xs))
        c.line(list(zip(xs, y)), slot, name, name, dots=False)
    c.vline(-2, "data still passes")
    c.vline(at["mic"], "12 dB SINAD", TOP + 30)
    c.write("fig3-sinad")
    print("CNR at 12 dB SINAD:", {k: round(v, 2) for k, v in at.items()})

    d = defaultdict(list)
    for row in rows("drop"):
        d[(row["radio"], int(row["cnr"]))].append((int(row["late_bytes"]) > 0, row["state"] == "closed"))
    c = Chart("After the signal drops mid-session, mic radio", "Sessions of 8", (-8, 0), (0, 8), range(0, 9, 2), xstep=1,
              xlabel="Carrier-to-noise ratio after the drop, dB")
    levels = sorted(x for k, x in d if k == "mic")
    c.line([(x, sum(v[0] for v in d[("mic", x)])) for x in levels], 0, "Still delivers data", "Still delivers")
    c.line([(x, sum(v[1] for v in d[("mic", x)])) for x in levels], 1, "Closed after 90 s of silence", "Closed")
    c.write("fig4-drop")


if __name__ == "__main__":
    main()
