"""scripts/bluetooth_audio.py: the simulated headset link is aligned with its input and as clean as its docs say."""

import shutil

import numpy as np
import pytest

from scripts import bluetooth_audio as A

FS = 16000


@pytest.mark.parametrize("codec, level_db, at_least, at_most", [
    pytest.param("cvsd", -25, 20, 28, marks=pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")),
    pytest.param("cvsd", -12, 5, 14, marks=pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")),
    pytest.param("msbc", -20, 24, 40, marks=pytest.mark.skipif(not shutil.which("ffmpeg"), reason="no ffmpeg")),
])
def test_link(codec, level_db, at_least, at_most):
    f = np.fft.rfftfreq(2 * FS, 1 / FS)
    rng = np.random.default_rng(1)
    x = np.fft.irfft(((f > 450) & (f < 3150)) * np.exp(2j * np.pi * rng.random(len(f))))
    y = A.link(x, FS, codec, level_db)
    assert len(y) == len(x)
    lag = np.argmax(np.correlate(y[1000:5000], x[900:5100], "valid")[::-1]) - 100
    assert abs(lag) <= 1
    assert at_least < A.snr_db(x, y, FS, (500, 3100)) < at_most


@pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")
def test_loss_silences_whole_packets():
    x = np.sin(2 * np.pi * 1000 * np.arange(FS) / FS)
    y = A.link(x, FS, "cvsd", -25, loss=0.2, rng=np.random.default_rng(1))
    gone = [not p.any() for p in y[:132 * 120].reshape(-1, 120)]
    assert 0.1 < np.mean(gone) < 0.3
