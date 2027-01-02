"""The audio link of a Bluetooth headset (HFP), in software: what a modem's
audio becomes when it reaches the radio over Bluetooth instead of a cable.

HFP has two codecs, and the two ends agree on one when they connect:

    cvsd  8 kHz, 1 bit at 64 kHz, adaptive delta modulation: every HFP
          device has it (Bluetooth Core spec, Vol 2 Part B, 9.2)
    msbc  16 kHz, SBC at 60.8 kbps: "wideband speech", HFP 1.6 and later,
          optional (ffmpeg's encoder and decoder)

Neither adapts to a modem: both are speech codecs whose noise rises with the
signal. `level_db` is the audio's rms in dBFS at the codec's input, which a
station sets with its output level.

`loss` drops that share of the radio packets (7.5 ms each), which arrive as
silence: eSCO resends a damaged packet only once or twice.

Simulation only (scripts/fm_bluetooth_study.py). Needs a C compiler (cvsd:
64000 steps a second are too slow in Python) and ffmpeg (msbc).
"""

import ctypes
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from scipy import signal

PACKET_S = 0.0075  # an eSCO frame: one mSBC frame, or 60 CVSD samples at 8 kHz

# Bluetooth Core spec Vol 2 Part B 9.2: h = 1 - 1/32, beta = 1 - 1/1024, step 10..1280,
# syllabic companding when the last 4 bits agree. Encoder and decoder run the same
# accumulator, so the encoder's own estimate is what the decoder puts out (no bit errors).
_CVSD_C = """
void cvsd(const double *x, double *y, long n) {
    double acc = 0, step = 10; int run = 0, last = -1;
    for (long i = 0; i < n; i++) {
        double est = acc * (1 - 1 / 32.0);
        int b = x[i] >= est;
        run = b == last ? run + 1 : 1; last = b;
        if (run >= 4) { step += 10; if (step > 1280) step = 1280; }
        else { step *= 1 - 1 / 1024.0; if (step < 10) step = 10; }
        acc = est + (b ? step : -step);
        if (acc > 32767) acc = 32767; if (acc < -32768) acc = -32768;
        y[i] = acc;
    }
}
"""
_lib = None


def _cvsd_core(x: np.ndarray) -> np.ndarray:
    global _lib
    if _lib is None:
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "cvsd.c").write_text(_CVSD_C)
            subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-o", f"{d}/cvsd.so", f"{d}/cvsd.c"], check=True)
            _lib = ctypes.CDLL(f"{d}/cvsd.so")
    x = np.ascontiguousarray(x, dtype=np.float64)
    y = np.empty_like(x)
    p = ctypes.POINTER(ctypes.c_double)
    _lib.cvsd(x.ctypes.data_as(p), y.ctypes.data_as(p), ctypes.c_long(len(x)))
    return y


def _to_int16(x: np.ndarray) -> np.ndarray:
    return np.clip(np.round(x), -32768, 32767)


def cvsd(x: np.ndarray, fs: int) -> np.ndarray:
    """`x` (int16 scale, at `fs`) through CVSD at 8 kHz and back to `fs`, same length."""
    pcm = _to_int16(signal.resample_poly(x, 8000, fs))
    y = signal.resample_poly(_cvsd_core(signal.resample_poly(pcm, 8, 1)), 1, 8)
    return signal.resample_poly(_to_int16(y), fs, 8000)[:len(x)]


def msbc(x: np.ndarray, fs: int) -> np.ndarray:
    """`x` (int16 scale) through mSBC at 16 kHz and back to `fs`, aligned, same length."""
    assert fs == 16000, "the FM profile's rate is mSBC's own"
    pcm = np.concatenate([_to_int16(x), np.zeros(480)]).astype("<i2").tobytes()  # its delay and a whole last frame
    raw = ["-f", "s16le", "-ar", "16000", "-ac", "1"]
    run = lambda args, data: subprocess.run(["ffmpeg", "-loglevel", "error", "-threads", "1", *args, "-"], input=data,
                                            stdout=subprocess.PIPE, check=True).stdout
    bits = run([*raw, "-i", "-", "-c:a", "sbc", "-msbc", "1", "-f", "sbc"], pcm)
    y = np.frombuffer(run(["-f", "sbc", "-i", "-", *raw], bits), "<i2").astype(float)
    return y[MSBC_DELAY:MSBC_DELAY + len(x)]


MSBC_DELAY = 73  # samples, the 8-band filterbanks' (tests/test_bluetooth_audio.py measures it)
CODECS = {"cvsd": cvsd, "msbc": msbc}


def link(x: np.ndarray, fs: int, codec: str, level_db: float = -20.0, loss: float = 0.0, rng=None) -> np.ndarray:
    """A burst `x` (any scale; zeros around it are silence) over the link, in `x`'s own scale."""
    on = np.abs(x) > 0
    if not on.any():
        return x
    g = 32768 * 10 ** (level_db / 20) / np.sqrt(np.mean(x[on] ** 2))
    y = CODECS[codec](x * g, fs)
    if loss:
        n = int(PACKET_S * fs)
        keep = (rng or np.random.default_rng()).random(-(-len(y) // n)) >= loss
        y = y * np.repeat(keep, n)[:len(y)]
    return y / g


def snr_db(x: np.ndarray, y: np.ndarray, fs: int, band: tuple) -> float:
    """Signal over everything else in `band` (Hz), after the best linear filter is taken out (coherence):
    what an equalising receiver is left with."""
    f, c = signal.coherence(x, y, fs=fs, nperseg=1024)
    c = c[(f >= band[0]) & (f <= band[1])]
    return float(10 * np.log10(1 / np.mean(1 / np.clip(c, 1e-9, 1 - 1e-9) - 1)))
