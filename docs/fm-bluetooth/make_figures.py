"""The Bluetooth study's figure for README.md and docs/fm-bluetooth.md, from level.csv beside this file
(scripts/fm_bluetooth_study.py's output), in the noise study's style.

    QRQDELTA_PROFILE=fm python docs/fm-bluetooth/make_figures.py
"""

import csv
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "fm-noise-study"))
import make_figures as noise  # noqa: E402

NAMES = {"cable": "Cable", "msbc": "Bluetooth, mSBC", "cvsd": "Bluetooth, CVSD"}


def main():
    g = defaultdict(list)
    with (HERE / "level.csv").open() as fh:
        for r in csv.DictReader(fh):
            if r["condition"] == "static":
                g[r["arm"], int(r["cnr"])].append(float(r["bps"]) / 1000)
    noise.HERE = HERE  # where its charts are written
    for theme in noise.THEMES:
        c = noise.Chart("Speed over Bluetooth and over a cable, simulated", "kbps", (5, 30), (0, 12), range(0, 13, 2), theme,
                        xlabel="Signal over noise, dB")
        for slot, (arm, name) in enumerate(NAMES.items()):
            c.line([(x, sum(v) / len(v)) for (a, x), v in sorted(g.items()) if a == arm], slot, name, name)
        c.write(f"speed-{theme}")


if __name__ == "__main__":
    main()
