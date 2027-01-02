#!/usr/bin/env python3
"""Export the FM profile's reference tables (docs/fm-protocol.md) from the
normative Python package to data-fm/fm_profile.json.

    .venv/bin/python docs/protocol-spec/export_fm_data.py            # write
    .venv/bin/python docs/protocol-spec/export_fm_data.py --check    # fail if the file is stale

What FM shares with HF (LDPC shift tables, zdict.bin) stays in data/,
which export_spec_data.py writes. Everything here is integers or stored
point coordinates, so the file is the same on every machine."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path

os.environ["QRQDELTA_PROFILE"] = "fm"
for _var in ("QRQDELTA_RS", "QRQDELTA_NCP", "QRQDELTA_CARRIER0", "QRQDELTA_FCENTER", "QRQDELTA_SYMS_PER_FRAME",
             "QRQDELTA_PREAMBLE_REPEATS", "QRQDELTA_SPREAD_WINDOW", "QRQDELTA_HAND_SLOT_MS"):
    os.environ.pop(_var, None)  # study switches: never what is on the air

SPEC_DIR = Path(__file__).resolve().parent
REPO_ROOT = SPEC_DIR.parents[1]
sys.path.insert(0, str(REPO_ROOT))

import numpy as np  # noqa: E402

import qrqdelta  # noqa: E402
from qrqdelta import codes, config, constellation, modem  # noqa: E402
from qrqdelta.arq import burst as B  # noqa: E402
from qrqdelta.arq import frames as F  # noqa: E402
from qrqdelta.arq import modes as MO  # noqa: E402
from qrqdelta.arq import phy, ping, policy, probe, session  # noqa: E402

assert str(REPO_ROOT) in str(Path(qrqdelta.__file__).resolve()), qrqdelta.__file__
assert config.PROFILE == "fm"

OUT = SPEC_DIR / "data-fm" / "fm_profile.json"
BANDS = ("n10", "w", "f55", "f108")  # those with an on-air code (frames.BANDS_CODE)
VECTOR_MODES = (("n10-qpsk-r1/5", 1), ("qpsk-r1/5", 3), ("ack-4f", 1), ("f55-qpsk-r21", 1), ("f55-64l-r67", 5),
                ("f55-256l-r88", 11), ("f108-16qam-r41", 2), ("f108-256l-r87", 12))  # (mode, codewords)


def timing() -> dict:
    return dict(sample_rate_hz=config.FS, useful_samples=config.M, cyclic_prefix_samples=config.NCP,
                symbol_samples=config.NSYM, preamble_prefix_samples=config.PREAMBLE_CP,
                preamble_repeats=config.PREAMBLE_REPEATS, symbols_per_frame=config.SYMS_PER_FRAME,
                lead_in_samples=config.LEADIN_SAMPLES, lead_out_samples=config.LEADOUT_SAMPLES,
                interleaving_window_frames=config.SPREAD_WINDOW, header_copy_after_frames=config.HEADER_COPY_AFTER)


def bands() -> dict:
    out = {}
    for n in BANDS:
        b = config.BANDS[n]
        out[n] = dict(code=F.BANDS_CODE[n], first_carrier_hz=int(b.freqs[0]), last_carrier_hz=int(b.freqs[-1]), carriers=b.nc,
                      width_hz=MO.WIDTH_HZ[n], tx_filter_hz=list(b.tx_bandpass), codeword_count_bits=config.CW_BITS.get(n, 6),
                      header_symbols_pilot=[bool(v) for v in modem.header_layout(n)], header_copy=n in config.HEADER_COPY_BANDS,
                      pilot_phase_1024ths=list(b.pilot_num), header_generator_16xN=modem.header_code(n).astype(int).tolist())
    return out


def modes() -> dict:
    out = {}
    for number, n in enumerate(MO.RECOMMEND_TABLE):
        s = config.SUBMODES[n]
        d = dict(number=number, band=s.band, header_index=s.index, constellation=s.constellation, code=s.code,
                 frames_per_codeword=s.frames_per_cw, k_bits=s.k, crc_bits=codes.crc_bits(s), payload_bytes=codes.payload_bytes(s),
                 coded_bits=s.coded_bits, clip_headroom_db=s.headroom, data_gain=s.clip.gain, data_gain_1_frame=s.clip.gains[1],
                 interleaver=[int(v) for v in codes.interleaver(s)])
        if s.code == "ldpc":
            c = codes.ldpc_code(s)
            d["ldpc"] = dict(table=f"bg{1 if c.kb == 22 else 2}_z{c.z}", z=int(c.z), rows=int(c.mb))
        else:
            c = codes.polar_code(s)
            d["polar"] = dict(mother=int(c.n), info_pos=[int(v) for v in c.info_pos], sent_pos=[int(v) for v in c.sent],
                              input_order=[int(v) for v in codes.polar_order(s)])
        out[n] = d
    return out


def constellations() -> dict:
    names = sorted({config.SUBMODES[n].constellation for n in MO.RECOMMEND_TABLE})
    return {n: [[float(p.real), float(p.imag)] for p in constellation.load(n)] for n in names}


def vectors() -> list:
    out = []
    for name, n_cw in VECTOR_MODES:
        s = config.SUBMODES[name]
        payloads = [bytes((17 * i + 31 * j + 5) & 255 for j in range(codes.payload_bytes(s))) for i in range(n_cw)]
        masks = [phy.mask_value(B.data_mask(0, i, 0x9369, comp=False, epoch=0)) for i in range(n_cw)]
        coded = np.stack([codes.encode(s, p, 0, m, i) for i, (p, m) in enumerate(zip(payloads, masks))])
        bits = codes.spread(coded, s.bits_per_cu, codes.spread_group(s), codes.spread_cells(s)).astype(np.uint8)
        v = (s.index << config.CW_BITS.get(s.sync_band, 6)) | (n_cw - 1)
        out.append(dict(mode=name, codewords=n_cw, payload_rule="byte j of codeword i: (17 i + 31 j + 5) mod 256",
                        crc_masks=masks, header_word=(v << 6) | modem.crc6(v),
                        burst_bits_first_64="".join(map(str, bits[:64])), burst_bits_sha256=hashlib.sha256(bits.tobytes()).hexdigest(),
                        samples=int(round(modem.burst_seconds(s, n_cw) * config.FS))))
    return out


def sounding() -> dict:
    return dict(identity_mode=ping.PING_MODE, period_samples=probe.PERIOD, tone_bins=[int(v) for v in probe.TONES],
                empty_odd_bins=[int(v) for v in probe.HOLES], staircase_bins=[int(v) for v in probe.stair_tones()],
                steps_db=list(probe.STEPS_DB), samples=probe.n_samples(), report_bytes=probe.REPORT_BYTES)


def document() -> dict:
    return dict(
        format="QRQ-Delta FM profile: bands, modes, codes and test vectors (docs/fm-protocol.md)",
        status="draft, not frozen", protocol_version=config.PROTOCOL_VERSION, profile_tag=config.PROFILE_TAG,
        header_crc6_seed=(config.PROTOCOL_VERSION ^ config.PROFILE_TAG) & 0x3F, session_version=session.VERSION,
        timing=timing(), bands=bands(), connect_headers=[dict(band=b, index=i, mode=m, hash_bits=h)
                                                         for (b, i), (m, h) in modem.CONNECT_HEADER.items()],
        connect_mode_by_cap=policy.CONNECT, connect_retry_mode=policy.ROBUST_CONNECT, cap_hz=MO.CAP_HZ,
        modes=modes(), constellations=constellations(), sounding=sounding(), test_vectors=vectors())


def text() -> str:
    """One line per leaf list, so that a diff shows what moved."""
    def dump(v, pad=""):
        if isinstance(v, dict):
            body = ",\n".join(f"{pad} {json.dumps(str(k))}: {dump(x, pad + ' ')}" for k, x in v.items())
            return "{\n" + body + "\n" + pad + "}"
        if isinstance(v, list) and v and isinstance(v[0], dict):
            return "[\n" + ",\n".join(f"{pad} {dump(x, pad + ' ')}" for x in v) + "\n" + pad + "]"
        return json.dumps(v, separators=(",", ":"))
    return dump(document()) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true", help="fail if the file differs, write nothing")
    new = text()
    json.loads(new)
    if ap.parse_args().check:
        if not OUT.exists() or OUT.read_text() != new:
            print(f"{OUT}: stale, run {Path(__file__).name}", file=sys.stderr)
            return 1
        return 0
    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text(new)
    return 0


if __name__ == "__main__":
    sys.exit(main())
