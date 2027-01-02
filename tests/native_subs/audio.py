"""`pytest --native` substitutions for qrqdelta.audio's filters. See __init__.py."""


def substitutions(native):
    """qrqdelta.audio: the host's rate conversion and input conditioning.
    host.py and receiver.Receiver look them up in qrqdelta.audio when they
    make one, so they get the native ones."""
    from qrqdelta import audio

    A = native.audio
    return {
        (audio, "Decimator"): A.Decimator,
        (audio, "Interpolator"): A.Interpolator,
        (audio, "Blanker"): A.Blanker,
    }
