"""What an FM session loses when a station's audio reaches its radio over
Bluetooth (a headset link, HFP) instead of a cable: whole ARQ sessions as in
scripts/fm_noise_study.py "level", the mic path, with the audio of the
Bluetooth station through scripts/bluetooth_audio.py both ways.

    cable     a sound card and a cable (nothing added)
    cvsd      HFP's basic codec at both stations
    msbc      HFP's wideband codec at both stations
    cvsd-one  basic codec at the calling (sending) station only
    cvsd-hot  cvsd, the audio LEVEL_HOT_DB instead of LEVEL_DB into the codec
    cvsd-loss cvsd with LOSS of the 7.5 ms packets lost, each way
    usb-pwm   the AnyTone D878's programming cable under community firmware: 8 kHz,
              PWM_STEPS levels out, ADC_BITS in (no codec; its analog filters not modelled)

A Bluetooth station also waits BT_TX_S longer before it is on the air and
hears everything BT_RX_S late. Simulation only. Trial k has the same seed in
every arm. Results: docs/fm-bluetooth.md.

    QRQDELTA_PROFILE=fm python tools/with_native.py --dd-budget inf scripts/fm_bluetooth_study.py run [--seeds 4]
    QRQDELTA_PROFILE=fm python scripts/fm_bluetooth_study.py report
"""

from qrqdelta import threads

threads.limit(1)

import argparse
import csv
import os
import sys
from collections import defaultdict
from multiprocessing import Pool
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
OUT = ROOT / "runs" / "fm_bluetooth.csv"
HORIZON_S = 120.0
CARRIER_MHZ = 440.0
LEVEL_DB = -26.0  # rms dBFS into the codec: CVSD's best is flat from -35 to -24 (slope overload above)
LEVEL_HOT_DB = -14.0
LOSS = 0.01
# Headset latency is given as 120-200 ms end to end (not measured on this radio)
BT_TX_S = BT_RX_S = 0.15
PWM_STEPS, ADC_BITS, USB_FS, USB_CREST = 1000, 12, 8000, 4.0  # the community tools' DAC range and ADC; crest: rms to full scale
CNRS = (5, 10, 15, 20, 30)
CONDS = ("static", "mobile-urban")
ARMS = {  # codec, stations that use it, level, loss
    "cable": None,
    "cvsd": ("cvsd", (0, 1), LEVEL_DB, 0.0),
    "msbc": ("msbc", (0, 1), LEVEL_DB, 0.0),
    "cvsd-one": ("cvsd", (0,), LEVEL_DB, 0.0),
    "cvsd-hot": ("cvsd", (0, 1), LEVEL_HOT_DB, 0.0),
    "cvsd-loss": ("cvsd", (0, 1), LEVEL_DB, LOSS),
    "usb-pwm": ("usb", (0, 1), None, 0.0),
}
COLS = ["arm", "condition", "cnr", "seed", "connected", "bps", "bursts", "lost_sync", "timeouts"]


def usb(x: np.ndarray, steps: int) -> np.ndarray:
    """`x` at USB_FS through a converter of `steps` levels, and back."""
    from scipy import signal

    from qrqdelta.config import FS

    on = np.abs(x) > 0
    if not on.any():
        return x
    y = signal.resample_poly(x, USB_FS, FS)
    q = 2 * USB_CREST * np.sqrt(np.mean(x[on] ** 2)) / steps
    y = np.clip(np.round(y / q), -steps / 2, steps / 2) * q
    return signal.resample_poly(y, FS, USB_FS)[:len(x)]


def over(ch, arm: str, seed: int):
    """`ch` with the arm's audio link in front of the sending radio and behind the receiving one."""
    import bluetooth_audio as B

    from qrqdelta.config import FS

    codec, stations, level, loss = ARMS[arm]
    rng = np.random.default_rng([seed, 878])
    send = ch.apply

    def carry(x, steps):
        return usb(x, steps) if codec == "usb" else B.link(x, FS, codec, level, loss, rng)

    def apply(x, t0, rx=None):
        if 1 - rx in stations:
            x = carry(x, PWM_STEPS)
        y = send(x, t0, rx)
        return carry(y, 2 ** ADC_BITS) if rx in stations else y

    ch.apply = apply


def one(job):
    arm, cond, cnr, seed = job
    import linksim as L
    import phy_session as PS

    from qrqdelta import modem

    modem.TX_PATH = "mic"
    L.PTT_S, L.DECODE_S = 0.1, 0.25
    ch = PS.FmSessionChannel(cond, "mic", float(cnr), seed=seed, horizon=HORIZON_S, carrier_mhz=CARRIER_MHZ)
    if ARMS[arm]:
        over(ch, arm, seed)
        if ARMS[arm][0] != "usb":  # both directions take it, also in cvsd-one: one end's radio is late either way
            L.PTT_S, L.DECODE_S = L.PTT_S + BT_TX_S, L.DECODE_S + BT_RX_S
    steps = [("a", 1000, None, 0.0)] * 600
    res = L.run(L.make_policy("shift"), L.make_policy("shift"), None, steps, seed=seed, horizon=HORIZON_S,
                phy=PS.RealPhy(ch), cap=1)
    return dict(arm=arm, condition=cond, cnr=cnr, seed=seed,
                connected=int(res["delivered"] > 0 or res["a_state"] == "connected"),
                bps=round(8 * res["delivered"] / HORIZON_S), bursts=res["bursts"], lost_sync=res["lost_sync"],
                timeouts=res["timeouts"])


def report(path):
    g = defaultdict(dict)
    for r in csv.DictReader(path.open()):
        g[(r["condition"], int(r["cnr"]), r["arm"])][int(r["seed"])] = float(r["bps"])
    arms = [a for a in ARMS if any(k[2] == a for k in g)]
    for cond in CONDS:
        cnrs = sorted({k[1] for k in g if k[0] == cond}, reverse=True)
        if not cnrs:
            continue
        print(f"\n{cond}: net bps, mean (share of cable, same seeds)\n\n| CNR | " + " | ".join(arms) + " |\n" + "|---" * (len(arms) + 1) + "|")
        for c in cnrs:
            base, cells = g[(cond, c, "cable")], []
            for a in arms:
                v = g.get((cond, c, a), {})
                s = sorted(set(v) & set(base))
                cells.append(f"{np.mean([v[i] for i in s]):.0f} ({np.sum([v[i] for i in s]) / max(np.sum([base[i] for i in s]), 1):.0%}, n={len(s)})"
                             if s else "")
            print(f"| {c} dB | " + " | ".join(cells) + " |")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["run", "report"])
    ap.add_argument("--arms", nargs="+", default=list(ARMS), choices=list(ARMS))
    ap.add_argument("--conditions", nargs="+", default=list(CONDS))
    ap.add_argument("--cnrs", nargs="+", type=int, default=list(CNRS))
    ap.add_argument("--seeds", type=int, default=4)
    ap.add_argument("--workers", type=int, default=os.cpu_count())
    ap.add_argument("--out", type=Path, default=OUT)
    a = ap.parse_args()
    if a.what == "report":
        return report(a.out)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    new = not a.out.exists()
    jobs = [(m, c, n, s) for s in range(a.seeds) for c in a.conditions for n in a.cnrs for m in a.arms]
    with a.out.open("a", newline="") as fh, Pool(a.workers) as pool:  # appends: cells may be run in parts
        w = csv.DictWriter(fh, COLS)
        if new:
            w.writeheader()
        for row in pool.imap_unordered(one, jobs):
            w.writerow(row)
            fh.flush()


if __name__ == "__main__":
    main()
