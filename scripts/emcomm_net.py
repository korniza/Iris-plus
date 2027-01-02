"""N stations on one FM channel: each one a live native engine (arq::Engine with
its KissLink), all on one shared RF channel at complex baseband, so collisions,
capture, hidden stations, voice over data and half duplex come out of the
physics instead of a model of them. scripts/emcomm_study.py runs it.

Per station and block (BLOCK_S): engine audio -> the TX radio (qrqdelta.fmchannel's
mic or flat path, here with filter state) -> FM at a fixed drive -> every other
station sums the carriers it hears, each at its path's gain, plus its own noise
-> IF filter, discriminator, RX audio path -> its engine, one block later.

What is simplified against qrqdelta.fmchannel:
- a path's taps are summed into one flat gain (delays under 7 us at 15 kHz are
  flat; the 15 us echoes of knife-edge and mobile-hilly are not, so those
  conditions are refused);
- squelch open, as docs/fm-quickstart-el.md asks;
- a station hears nothing while it transmits (zeros).

CNR: a path's mean carrier over noise in 15 kHz, as fmchannel's; None: no path.
Simulation only. Needs QRQDELTA_PROFILE=fm and the native module (native/build-fm).
"""

import sys
from pathlib import Path

import numpy as np
from scipy import signal

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "native" / "build-fm" / "python"))

import qrqdelta_native as N  # noqa: E402

from qrqdelta import fmchannel as FC  # noqa: E402
from qrqdelta.config import FM_TX_PEAK, FS, PROFILE  # noqa: E402

assert PROFILE == "fm" and N.__profile__ == "fm", "QRQDELTA_PROFILE=fm and a build-fm module"

BLOCK_S = 0.05  # also the audio latency from one station to the next
UP = 3
RF = FC.rf_rate(FS)
assert RF == UP * FS
# rms deviation of a unit-rms QPSK burst that fills 15 kHz (fmchannel.drive_for_bandwidth, as
# phy_session.FmSessionChannel sets it from its first burst); `drive()` recomputes them
DRIVE_HZ = {"mic": None, "flat": None}
REFUSED = ("knife-edge", "mobile-hilly")


def drive(path: str) -> float:
    if DRIVE_HZ[path] is None:
        from qrqdelta.arq import phy as PHY
        from qrqdelta.arq.burst import Slot, TxBurst, ctl_mask

        rng = np.random.default_rng(0)
        from qrqdelta import codes
        from qrqdelta.arq.modes import MODES

        pb = codes.payload_bytes(MODES["qpsk-r1/5"])
        x = PHY.tx_audio(TxBurst("qpsk-r1/5", [Slot(ctl_mask(0, i, 1), 0, rng.bytes(pb)) for i in range(4)], 1, 1), path)
        x = x[np.abs(x) > 0]
        DRIVE_HZ[path] = FC.drive_for_bandwidth(x, path)[0] / np.sqrt(np.mean(x**2))
    return DRIVE_HZ[path]


class _Audio:
    """fmchannel's tx_audio / rx_audio filters for one station, with state."""

    def __init__(self, radio: FC.Radio, tx: bool):
        self.f = []
        b, a = FC._emphasis(FS, radio.emphasis_us, inverse=not tx)
        emph = [[b, a, np.zeros(1)]] if radio.path == "mic" else []
        hi = min(radio.audio_hi_hz, 0.45 * FS)
        n_lo, n_hi = (6, 2) if radio.path == "mic" else (4, 1)
        band = [signal.butter(n_lo, hi, "lowpass", fs=FS, output="sos"),
                signal.butter(n_hi, radio.audio_lo_hz, "highpass", fs=FS, output="sos")]
        self.emph, self.peak = emph, radio.peak_dev_hz if tx else None
        self.sos = [[s, np.zeros((len(s), 2))] for s in band]

    def __call__(self, x):
        for f in self.emph:
            x, f[2] = signal.lfilter(f[0], f[1], x, zi=f[2])
        if self.peak is not None:
            x = np.clip(x, -self.peak, self.peak)
        for s in self.sos:
            x, s[1] = signal.sosfilt(s[0], x, zi=s[1])
        return x


class Station:
    """One station: its engine, KissLink and radio. `mac` (emcomm_study's) is stepped once a block."""

    def __init__(self, net, i: int, call: str, tx_path: str = "mic", ptt_delay_s: float = 0.6, keyup_s: float = 0.15,
                 sense: bool = False, mode: str | None = None, cap: int = 1, seed: int = 0, kiss: bool = True):
        self.net, self.i, self.call, self.path = net, i, call, tx_path
        self.kiss = N.kisslink.KissLink(2, broadcast=mode) if kiss else None
        self.engine = N.engine.Engine(call, ptt_delay_s=ptt_delay_s, seed=seed * 1000 + i, kiss=self.kiss)
        self.engine.set_max_cap(1 if tx_path == "mic" else 2)
        self.engine.sense = sense  # native/app/options.hpp: off on FM as shipped
        self.keyup = int(keyup_s / BLOCK_S)
        radio = FC.RADIOS[tx_path]
        self.tx_f, self.rx_f, self.ceiling = _Audio(radio, True), _Audio(radio, False), 10 ** (-radio.ceiling_db / 20)
        self.up_zi = np.zeros(len(net.fir) - 1)
        self.down_zi = np.zeros(len(net.fir) - 1)
        self.if_sos = signal.butter(radio.if_order, radio.if_bw_hz / 2, "lowpass", fs=RF, output="sos")
        self.if_zi = np.zeros((len(self.if_sos), 2), complex)
        self.last = 1.0 + 0j
        self.phase = 0.0
        self.offset = net.rng.uniform(-300, 300)  # Hz, the carrier's error
        self.drive = drive(tx_path)
        self.on = 0  # blocks keyed so far
        self.alive = True
        self.tx_s = 0.0
        self.y = np.zeros(net.n)
        self.spans = []  # (start, end) of each transmission
        self.mac = None

    @property
    def sending(self) -> bool:
        return self.on > 0


class Net:
    def __init__(self, seed: int, duration_s: float, carrier_mhz: float = 146.0):
        self.n, self.t, self.k = int(BLOCK_S * FS), 0.0, 0
        self.seed, self.duration, self.mhz = seed, duration_s, carrier_mhz
        self.rng = np.random.default_rng([seed, 5])
        self.fir = signal.firwin(61, 7000, fs=RF)
        self.st: list[Station] = []
        self.paths = {}  # (i, j), i < j -> (FmChannel for its gains, amplitude)
        self.voice = []  # dicts: on(t) -> bool, cnr {station: dB}

    def add(self, call, **kw) -> Station:
        s = Station(self, len(self.st), call, seed=self.seed, **kw)
        self.st.append(s)
        return s

    def path(self, i, j, cnr_db, condition="static"):
        """Both ways alike (one frequency); None: no path."""
        i, j = min(i, j), max(i, j)
        if cnr_db is None:
            self.paths.pop((i, j), None)
            return
        assert condition not in REFUSED
        ch = FC.FmChannel(condition, "mic", 20.0, seed=self.seed * 7919 + i * 101 + j, duration_s=self.duration + 5,
                          carrier_mhz=self.mhz)
        self.paths[(i, j)] = (ch, 10 ** (cnr_db / 20))

    def gain(self, i, j, t):
        p = self.paths.get((min(i, j), max(i, j)))
        if p is None:
            return None
        ch, amp = p
        # the gain on a 200 Hz grid, interpolated to the block
        tt = np.linspace(t[0], t[-1], 12)
        g = sum(ch._at(gk, tt) for gk in ch._gains) * ch._at(ch._slow_amp, tt) * amp
        return np.interp(t, tt, g.real) + 1j * np.interp(t, tt, g.imag)

    def add_voice(self, windows, cnr: dict):
        """A talker: `windows` [(start, end)], heard at each station at `cnr` dB (absent: not at all)."""
        self.voice.append(dict(win=windows, cnr=cnr, phase=0.0, zi=np.zeros(4), env=0.0,
                               sos=signal.butter(2, [400, 1800], "bandpass", fs=FS, output="sos"), st=None,
                               up=np.zeros(len(self.fir) - 1), rng=np.random.default_rng([self.seed, 6, len(self.voice)]),
                               f=_Audio(FC.RADIOS["mic"], True)))

    def _modulate(self, dev, owner, offset, key="up_zi"):
        z = np.zeros(len(dev) * UP)
        z[::UP] = dev * UP
        zi = owner[key] if isinstance(owner, dict) else getattr(owner, key)
        f, zi = signal.lfilter(self.fir, [1.0], z, zi=zi)
        ph = (owner["phase"] if isinstance(owner, dict) else owner.phase) + 2 * np.pi * np.cumsum(f + offset) / RF
        if isinstance(owner, dict):
            owner[key], owner["phase"] = zi, ph[-1] % (2 * np.pi)
        else:
            setattr(owner, key, zi)
            owner.phase = ph[-1] % (2 * np.pi)
        return np.exp(1j * ph)

    def _voice(self, v, t):
        if not any(a <= t < b for a, b in v["win"]):
            return None
        # speech-like: band noise under a syllable envelope (~4 Hz) with pauses
        if v["st"] is None:
            v["st"] = np.zeros((len(v["sos"]), 2))
        x, v["st"] = signal.sosfilt(v["sos"], v["rng"].normal(size=self.n), zi=v["st"])
        target = v["rng"].choice([0.0, 0.5, 1.0, 1.6], p=[0.25, 0.25, 0.3, 0.2]) if self.k % 3 == 0 else v["env"]
        e = np.linspace(v["env"], target, self.n)
        v["env"] = target
        return self._modulate(v["f"](x * e * 5000), v, 120.0, "up")

    def step(self):
        t = self.t + np.arange(self.n * UP) / RF
        air = {}
        for s in self.st:
            if not s.alive:
                continue
            x, ptt = s.engine.step(s.y)
            if s.mac is not None:
                s.mac.step(self.t)
            if ptt:
                if not s.on:
                    s.spans.append([self.t, None])
                s.on += 1
                s.tx_s += BLOCK_S
                s.spans[-1][1] = self.t + BLOCK_S
                if s.on > s.keyup:
                    air[s.i] = self._modulate(s.tx_f(np.asarray(x) * FM_TX_PEAK * s.drive), s, s.offset)
            elif s.on:
                s.on = 0
        vs = [(v, self._voice(v, self.t)) for v in self.voice]
        for s in self.st:
            if not s.alive:
                continue
            if s.on:
                s.y = np.zeros(self.n)
                continue
            z = (self.rng.normal(size=self.n * UP) + 1j * self.rng.normal(size=self.n * UP)) * np.sqrt(RF / FC.CNR_REF_BW_HZ / 2)
            for i, a in air.items():
                g = self.gain(i, s.i, t)
                if g is not None:
                    z += g * a
            for v, a in vs:
                if a is not None and s.i in v["cnr"]:
                    z += 10 ** (v["cnr"][s.i] / 20) * a
            z, s.if_zi = signal.sosfilt(s.if_sos, z, zi=s.if_zi)
            w = np.concatenate([[s.last], z])
            s.last = z[-1]
            f = np.angle(w[1:] * np.conj(w[:-1])) * RF / (2 * np.pi)
            f, s.down_zi = signal.lfilter(self.fir, [1.0], f, zi=s.down_zi)
            s.y = s.rx_f(f[::UP]) / s.drive + self.rng.normal(size=self.n) * s.ceiling
        self.t += BLOCK_S
        self.k += 1

    def run(self, until: float, stop=None):
        while self.t < until:
            self.step()
            if stop is not None and self.k % 10 == 0 and stop():
                return True
        return False
