"""`pytest --native` substitutions for qrqdelta.tnc's KISS byte codec. See __init__.py."""


def substitutions(native):
    """qrqdelta.tnc: the KISS byte codec."""
    from qrqdelta import tnc

    T = native.tnc
    return {
        (tnc, "kiss_encode"): lambda data, port=0, cmd=0: T.kiss_encode(bytes(data), int(port), int(cmd)),
        (tnc, "KissDecoder"): T.KissDecoder,
        (tnc, "refs_command"): lambda payload: T.refs_command(bytes(payload)),
        (tnc, "rxmode_command"): lambda payload: T.rxmode_command(bytes(payload)),
    }
