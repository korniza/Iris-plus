"""`pytest --native` substitutions for qrqdelta.neural. See __init__.py."""


def substitutions(native):
    """neural.estimate in C++ (single precision, as Python's nets). refine() stays Python and calls it."""
    from qrqdelta import config, neural

    py = neural.estimate

    def estimate(r, audio, setting):
        s = r["spec"]
        return native.neural.estimate(r, audio, setting) if config.SUBMODES.get(s.name) is s else py(r, audio, setting)

    return {(neural, "estimate"): estimate}
