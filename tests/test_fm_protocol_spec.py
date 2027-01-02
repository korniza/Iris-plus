"""docs/fm-protocol.md holds: its data file is current, and a transmitter built from the document and the data
files alone (Encoder below: no qrqdelta codec or waveform code) makes the bits and the waveform this modem does."""

import binascii
import hashlib
import json
import subprocess
import sys
import zlib
from math import gcd
from pathlib import Path

import numpy as np
import pytest

from qrqdelta.config import PROFILE

ROOT = Path(__file__).resolve().parents[1]
SPEC = ROOT / "docs" / "protocol-spec"
DOC = json.loads((SPEC / "data-fm" / "fm_profile.json").read_text())
LDPC = json.loads((SPEC / "data" / "ldpc_shifts.json").read_text())["shift_tables"]
CORE_ROWS = 4  # §6: the base rows whose parity is solved together
ROW_TOLERANCE = 1e-9


def fnv1a(data: bytes) -> int:
    h = 2166136261
    for b in data:
        h = (h ^ b) * 16777619 & 0xFFFFFFFF
    return h


class Encoder:
    """docs/fm-protocol.md §3-§7, by section."""

    def __init__(self, mode: str):
        self.m = DOC["modes"][mode]
        self.b = DOC["bands"][self.m["band"]]
        self.t = DOC["timing"]
        self.points = np.array(DOC["constellations"][self.m["constellation"]]) @ [1, 1j]
        self.bps = int(np.log2(len(self.points)))

    # §4 the header
    def word(self, index: int, count_field: int) -> int:
        v = index << self.b["codeword_count_bits"] | count_field
        r = DOC["header_crc6_seed"]
        for i in range(9, -1, -1):
            fb = (r >> 5 ^ v >> i) & 1
            r = (r << 1 & 0x3F) ^ (3 if fb else 0)
        return v << 6 | r

    def header(self, word: int) -> np.ndarray:
        bits = np.array([word >> (15 - i) & 1 for i in range(16)])
        coded = bits @ np.array(self.b["header_generator_16xN"]) % 2
        qpsk = np.array(DOC["constellations"]["gray-qam4"]) @ [1, 1j]
        return qpsk[coded.reshape(-1, 2) @ [2, 1]].reshape(-1, self.b["carriers"])

    # §6 a codeword
    def info(self, payload: bytes, mask: int, index: int) -> np.ndarray:
        n = self.m["crc_bits"]
        if n == 16:
            crc = binascii.crc_hqx(payload, 0xFFFF)
        elif n == 32:
            crc = zlib.crc32(payload)
        else:
            crc = 0xFFFFFF
            for byte in payload:
                crc ^= byte << 16
                for _ in range(8):
                    crc = (crc << 1 ^ (0xB2B117 if crc & 0x800000 else 0)) & 0xFFFFFF
        body = payload + ((crc ^ mask) & (1 << n) - 1).to_bytes(n // 8, "big")
        bits = np.unpackbits(np.frombuffer(body, np.uint8))
        bits = np.concatenate([bits, np.zeros(self.m["k_bits"] - len(bits), np.uint8)])
        reg = 1 + index * 0x9E3779B1 % 511
        for i in range(len(bits)):
            s = (reg >> 8 ^ reg >> 4) & 1
            bits[i] ^= s
            reg = (reg << 1 | s) & 0x1FF
        return bits

    def ldpc(self, info: np.ndarray) -> np.ndarray:
        h, rows = self.m["ldpc"], self.m["ldpc"]["rows"]
        z, kb = h["z"], 22 if h["table"].startswith("bg1") else 10
        base = np.array(LDPC[h["table"]]["shifts"])
        cols = np.zeros((kb + rows, z), np.uint8)
        cols[:kb].reshape(-1)[: len(info)] = info
        turn = lambda c, s: np.roll(cols[c], -s)  # noqa: E731 (bit i of a block: bit (i + shift) mod z of its column)
        syn = np.zeros((CORE_ROWS, z), np.uint8)
        for r in range(CORE_ROWS):
            for c in np.flatnonzero(base[r, :kb] >= 0):
                syn[r] ^= turn(c, base[r, c])
        a = np.zeros((CORE_ROWS * z, CORE_ROWS * z + 1), np.uint8)  # the core's parity: solve A p = syn over GF(2)
        for r in range(CORE_ROWS):
            for c in range(CORE_ROWS):
                if base[r, kb + c] >= 0:
                    for i in range(z):
                        a[r * z + i, c * z + (i + base[r, kb + c]) % z] ^= 1
        a[:, -1] = syn.reshape(-1)
        for i in range(CORE_ROWS * z):
            p = i + int(np.argmax(a[i:, i]))
            a[[i, p]] = a[[p, i]]
            others = np.flatnonzero(a[:, i])
            a[others[others != i]] ^= a[i]
        cols[kb : kb + CORE_ROWS] = a[:, -1].reshape(CORE_ROWS, z)
        for r in range(CORE_ROWS, rows):  # each later row adds the one parity block on its own column
            for c in np.flatnonzero(base[r, : kb + r] >= 0):
                cols[kb + r] ^= turn(c, base[r, c])
        sent = np.concatenate([np.arange(2 * z, len(info)), np.arange(kb * z, (kb + rows) * z)])
        return cols.reshape(-1)[sent[: self.m["coded_bits"]]]

    def polar(self, info: np.ndarray) -> np.ndarray:
        p = self.m["polar"]
        u = np.zeros(p["mother"], np.uint8)
        u[p["info_pos"]] = info[p["input_order"]]
        h = 1
        while h < len(u):
            for i in range(0, len(u), 2 * h):
                u[i : i + h] ^= u[i + h : i + 2 * h]
            h *= 2
        return u[p["sent_pos"]]

    def codeword(self, payload: bytes, mask: int, index: int) -> np.ndarray:
        return getattr(self, self.m["code"])(self.info(payload, mask, index))[self.m["interleaver"]]

    # §7 codewords to cells
    def deal(self, coded: list) -> np.ndarray:
        g = max(1, self.t["interleaving_window_frames"] // self.m["frames_per_codeword"])
        return np.concatenate([self._group(np.array(coded[a : a + g])) for a in range(0, len(coded), g)])

    def _group(self, coded: np.ndarray) -> np.ndarray:
        n, nc = len(coded), self.b["carriers"]
        cells = coded.reshape(n, -1, self.bps).transpose(1, 0, 2).reshape(-1, nc, self.bps)
        g = gcd(n, nc)
        if g == 1:
            return cells.reshape(-1)
        out, big = np.empty_like(cells), (1 << 64) - 1
        for t in range(len(cells)):
            grp, i = divmod(t * g // n, g)
            state, order = n << 32 | nc << 16 | grp, list(range(g))
            for j in range(g - 1, 0, -1):
                state = state + 0x9E3779B97F4A7C15 & big
                x = (state ^ state >> 30) * 0xBF58476D1CE4E5B9 & big
                x = (x ^ x >> 27) * 0x94D049BB133111EB & big
                x = (x ^ x >> 31) % (j + 1)
                order[j], order[x] = order[x], order[j]
            out[t] = np.roll(cells[t], (order[i] + g * grp) % nc, axis=0)
        return out.reshape(-1)

    # §3, §5 the burst
    def symbol(self, amplitudes: np.ndarray, start: int, samples: int) -> np.ndarray:
        n = np.arange(samples) - start
        f = self.b["first_carrier_hz"] + 50 * np.arange(self.b["carriers"])
        return (np.exp(2j * np.pi * (np.outer(n, f) % self.t["sample_rate_hz"]) / self.t["sample_rate_hz"]) @ amplitudes).real

    def burst(self, bits: np.ndarray, word: int) -> np.ndarray:
        t, nc = self.t, self.b["carriers"]
        pilot = np.exp(2j * np.pi * np.array(self.b["pilot_phase_1024ths"]) / 1024)
        idx = bits.reshape(-1, self.bps) @ (1 << np.arange(self.bps)[::-1])
        frames = list(self.points[idx].reshape(-1, 5, nc))
        head = self.header(word)
        if self.b["header_copy"]:
            frames.insert(min(t["header_copy_after_frames"], len(frames)), head[[0, 1, 2, 3, 0]])
        rows, it = [], iter(head)
        for is_pilot in self.b["header_symbols_pilot"]:
            rows.append(pilot if is_pilot else next(it))
        for f in frames:
            rows += [pilot, *f]
        rows.append(pilot)
        cp, m = t["preamble_prefix_samples"], t["useful_samples"]
        return np.concatenate([
            np.zeros(t["lead_in_samples"]), self.symbol(pilot, cp, cp + t["preamble_repeats"] * m),
            *(self.symbol(r, t["cyclic_prefix_samples"], t["symbol_samples"]) for r in rows), np.zeros(t["lead_out_samples"])])


def _bits(e: Encoder, v: dict) -> np.ndarray:
    n = e.m["payload_bytes"]
    return e.deal([e.codeword(bytes((17 * i + 31 * j + 5) & 255 for j in range(n)), mask, i)
                   for i, mask in enumerate(v["crc_masks"])])


def test_the_data_file_is_current():
    r = subprocess.run([sys.executable, str(SPEC / "export_fm_data.py"), "--check"], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr


def test_the_mode_table_is_the_data_files():
    rows = [[c.strip(" `") for c in line.split("|")[1:-1]] for line in (ROOT / "docs" / "fm-protocol.md").read_text().splitlines()]
    table = {r[1]: r for r in rows if len(r) == 11 and r[0].isdigit()}
    assert list(table) == list(DOC["modes"])
    for n, m in DOC["modes"].items():
        seconds = m["frames_per_codeword"] * DOC["timing"]["symbols_per_frame"] * DOC["timing"]["symbol_samples"] / DOC["timing"]["sample_rate_hz"]
        want = [m[k] for k in ("number", "band", "header_index", "constellation", "code", "frames_per_codeword", "k_bits",
                               "payload_bytes", "coded_bits")] + [round(8 * m["payload_bytes"] / seconds)]
        assert [table[n][0], *table[n][2:]] == [str(v) for v in want], n


@pytest.mark.parametrize("v", DOC["test_vectors"], ids=lambda v: v["mode"])
def test_an_independent_encoder_makes_the_vectors(v):
    e = Encoder(v["mode"])
    bits, word = _bits(e, v), e.word(e.m["header_index"], v["codewords"] - 1)
    assert word == v["header_word"]
    assert "".join(map(str, bits[:64])) == v["burst_bits_first_64"]
    assert hashlib.sha256(bits.tobytes()).hexdigest() == v["burst_bits_sha256"]
    assert len(e.burst(bits, word)) == v["samples"]


@pytest.mark.skipif(PROFILE != "fm", reason="the FM modem's own waveform")
@pytest.mark.parametrize("v", DOC["test_vectors"], ids=lambda v: v["mode"])
def test_the_modem_sends_the_same_waveform(v):
    """Before the clipper and the transmit filter, which the document leaves to the transmitter."""
    from qrqdelta import config, constellation, modem

    e, spec = Encoder(v["mode"]), config.SUBMODES[v["mode"]]
    bits = _bits(e, v)
    data = constellation.modulate(bits, constellation.load(spec.constellation)).reshape(-1, 5, e.b["carriers"])
    ours = modem.burst_waveform(data, spec)
    assert np.allclose(e.burst(bits, v["header_word"]), ours, atol=ROW_TOLERANCE)


@pytest.mark.skipif(PROFILE != "fm", reason="the FM modem's receiver")
def test_the_modem_reads_a_connect_built_from_the_document():
    """§4's CONNECT header (the callee's hash in place of the codeword count) and §8's 20-byte body."""
    from qrqdelta.arq import frames as F
    from qrqdelta import codes, modem

    h = next(h for h in DOC["connect_headers"] if h["mode"] == "qpsk-r1/5")
    callee = "SV1ABC"
    x = fnv1a(callee.encode())
    hashed = (x ^ x >> 16) & (1 << h["hash_bits"]) - 1
    e = Encoder(h["mode"])
    body = F.Connect(1, "SY1EKQ", callee, 0x1234, 1, 10, 0, 0).pack()
    payload = body + bytes(e.m["payload_bytes"] - len(body))
    wave = e.burst(e.deal([e.codeword(payload, 0xC0C0C0, 0)]), e.word(h["index"], hashed))
    r = modem.receive(np.concatenate([np.zeros(4000), wave / np.sqrt(np.mean(wave**2)), np.zeros(4000)])
                      + np.random.default_rng(1).normal(0, 0.05, len(wave) + 8000))
    from qrqdelta import config
    soft = modem.burst_soft(r)
    got, ok = codes.decode_many(config.SUBMODES[h["mode"]], codes.despread(soft, 1, 2, 0, 24).reshape(1, -1), crc_mask=0xC0C0C0, index=0)[0]
    assert ok and F.Connect.unpack(got[:20]).callee == callee
