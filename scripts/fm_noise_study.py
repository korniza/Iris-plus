"""How much noise an FM link stands: whole ARQ sessions (the real modem, ARQ
and gear shifter: scripts/phy_session.py's RealPhy on FmSessionChannel) at
falling carrier-to-noise ratios, down to where none connects.

    level  the whole session at one CNR: does it connect, and the net rate
    drop   a session connected at DROP_FROM_DB falls to the CNR at DROP_AT_S
           and stays there: does it still deliver, or close (LINK_LOST_S)
    sinad  the same CNRs as a listener and a radio's data sheet know them:
           SINAD of a 1 kHz tone at 60% of full deviation through the same receiver

CNR is the mean carrier over the noise in 15 kHz (fmchannel.CNR_REF_BW_HZ).
Simulation only. Trial k has the same seed at every CNR and in every arm.
Results: docs/fm-noise-study.md.

    QRQDELTA_PROFILE=fm python tools/with_native.py --dd-budget inf scripts/fm_noise_study.py level [--seeds 12]
    QRQDELTA_PROFILE=fm python tools/with_native.py --dd-budget inf scripts/fm_noise_study.py drop
    QRQDELTA_PROFILE=fm python scripts/fm_noise_study.py sinad
    QRQDELTA_PROFILE=fm python scripts/fm_noise_study.py report
"""

import os

from qrqdelta import threads

threads.limit(1)

import argparse
import csv
import sys
from collections import defaultdict
from multiprocessing import Pool
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
OUT = ROOT / "runs" / "fm_noise"
HORIZON = {"level": 120.0, "drop": 210.0}  # s; drop's leaves LINK_LOST_S (90) and a retry after DROP_AT_S
DROP_AT_S, DROP_FROM_DB = 45.0, 25.0
SETTLE_S = 30.0  # after the drop: bytes delivered later than this count as "still delivers"
# radio (fmchannel.RADIOS) -> widest band the station may use (policy cap: 1 NARROW, 2 WIDE)
CAPS = {"mic": 1, "mic-narrow": 1, "flat": 2}
CNRS = (0, 2, 3, 4, 5, 6, 7, 8, 10, 12, 15, 20, 25, 30)
CONDS = ("static", "mobile-urban")
CARRIER_MHZ = 440.0  # the harder of the profile's bands for a moving station
COLS = ["what", "radio", "condition", "cnr", "seed", "connected", "bps", "late_bytes", "state", "reason", "bursts",
        "lost_sync", "timeouts"]

# A 12.5 kHz channel radio: the same audio into half the deviation, as its menu does
# (scripts/fm_narrow_study.py "narrow"). FmSessionChannel's own search for 15 kHz occupied
# never gets there through a 2.5 kHz limiter, and would drive it deep into clipping.
NARROW_DRIVE = {"mic-narrow": 0.5}


def set_drive(ch, scale: float):
    """`ch`'s drive: the 25 kHz mic radio's for its first burst, times `scale`."""
    from qrqdelta import fmchannel

    send = ch.apply

    def apply(x, t0, rx=None):
        if ch.drive_hz is None:
            on = x[np.abs(x) > 0]
            ch.ref_rms = np.sqrt(np.mean(on**2))
            ch.drive_hz = scale * fmchannel.drive_for_bandwidth(on, "mic")[0]
        return send(x, t0, rx)

    ch.apply = apply


def one(job):
    what, radio, cond, cnr, seed = job
    import linksim as L
    import phy_session as PS

    from qrqdelta import modem

    modem.TX_PATH = "flat" if radio.startswith("flat") else "mic"
    horizon = HORIZON[what]
    level = (lambda t: DROP_FROM_DB if t < DROP_AT_S else float(cnr)) if what == "drop" else float(cnr)
    ch = PS.FmSessionChannel(cond, radio, level, seed=seed, horizon=horizon, carrier_mhz=CARRIER_MHZ)
    if radio in NARROW_DRIVE:
        set_drive(ch, NARROW_DRIVE[radio])
    phy = PS.RealPhy(ch)
    # 1 kB steps, one after another queued at once: t_done dates the deliveries
    steps = [("a", 1000, None, 0.0)] * 600
    res = L.run(L.make_policy("shift"), L.make_policy("shift"), None, steps, seed=seed, horizon=horizon, phy=phy,
                cap=CAPS[radio])
    late = sum(1000 for t in res["t_done"] if t is not None and t > DROP_AT_S + SETTLE_S) if what == "drop" else 0
    return dict(what=what, radio=radio, condition=cond, cnr=cnr, seed=seed,
                connected=int(res["delivered"] > 0 or res["a_state"] == "connected"),
                bps=round(8 * res["delivered"] / horizon), late_bytes=late, state=res["a_state"],
                reason=res["reason"][0], bursts=res["bursts"], lost_sync=res["lost_sync"], timeouts=res["timeouts"])


def sinad_db(radio: str, cnr: float, seed: int = 0) -> float:
    """SINAD of a 1 kHz tone at 60% of the radio's peak deviation (its sensitivity test), voice band."""
    from scipy import signal

    from qrqdelta import fmchannel as F
    from qrqdelta.config import FS

    n = 4 * FS
    x = np.sqrt(2) * np.sin(2 * np.pi * 1000 * np.arange(n) / FS)
    y = F.FmChannel("static", radio, cnr, seed=seed, duration_s=5, drive_dev_hz=0.6 * F.RADIOS[radio].peak_dev_hz / np.sqrt(2)).apply(x)[FS // 2:]
    y = signal.sosfilt(signal.butter(4, (300, 3000), "band", fs=FS, output="sos"), y)[FS // 2:]
    t = np.arange(len(y)) / FS
    b = np.c_[np.sin(2 * np.pi * 1000 * t), np.cos(2 * np.pi * 1000 * t)]
    rest = y - b @ np.linalg.lstsq(b, y, rcond=None)[0]
    return float(10 * np.log10(np.mean(y**2) / np.mean(rest**2)))


def report():
    for what in ("level", "drop"):
        path = OUT / f"{what}.csv"
        if not path.exists():
            continue
        g = defaultdict(list)
        for r in csv.DictReader(path.open()):
            g[(r["radio"], r["condition"], int(r["cnr"]))].append(r)
        print(f"\n{what}\n| radio | path | CNR | n | connected | bps mean | min | max | still delivers | closed |\n" + "|---" * 10 + "|")
        for k in sorted(g):
            v = g[k]
            bps = [float(r["bps"]) for r in v]
            print(f"| {k[0]} | {k[1]} | {k[2]} | {len(v)} | {sum(int(r['connected']) for r in v)} | {np.mean(bps):.0f} | "
                  f"{min(bps):.0f} | {max(bps):.0f} | {sum(int(r['late_bytes']) > 0 for r in v)} | "
                  f"{sum(r['state'] == 'closed' for r in v)} |")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["level", "drop", "sinad", "report"])
    ap.add_argument("--radios", nargs="+", default=list(CAPS), choices=list(CAPS))
    ap.add_argument("--conditions", nargs="+", default=list(CONDS))
    ap.add_argument("--cnrs", nargs="+", type=int, default=list(CNRS))
    ap.add_argument("--seeds", type=int, default=12)
    ap.add_argument("--workers", type=int, default=os.cpu_count())
    a = ap.parse_args()
    if a.what == "report":
        return report()
    if a.what == "sinad":
        for radio in ("mic", "mic-narrow"):
            print(radio, {c: round(np.mean([sinad_db(radio, c, s) for s in range(4)]), 1) for c in a.cnrs})
        return
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / f"{a.what}.csv"
    new = not path.exists()
    jobs = [(a.what, r, c, n, s) for s in range(a.seeds) for r in a.radios for c in a.conditions for n in a.cnrs]
    with path.open("a", newline="") as fh, Pool(a.workers) as pool:  # appends: cells may be run in parts
        w = csv.DictWriter(fh, COLS)
        if new:
            w.writeheader()
        for row in pool.imap_unordered(one, jobs):
            w.writerow(row)
            fh.flush()


if __name__ == "__main__":
    main()
