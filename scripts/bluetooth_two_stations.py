"""Two real QRQ-Delta hosts in real time, each over tools/bluetooth_radio.py to a
software radio, the two radios on one channel: the whole Bluetooth path but the
Bluetooth chip and the air. One sends a file's worth of bytes to the other.

    QRQDELTA_PROFILE=fm .venv/bin/python -m scripts.bluetooth_two_stations HOST_BINARY --codec msbc

HOST_BINARY is qrq-delta-host built with Qt WebSockets (TCI) for the FM profile.
CVSD's own noise is missing: the Bluetooth chip codes it, and here there is none.
The channel here is a clean wire with a little noise: speeds over a radio channel
are scripts/fm_bluetooth_study.py's. Exits 0 when every byte arrived.
"""

import argparse
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import numpy as np

from tests.test_bluetooth_radio import Radio
from tools import bluetooth_radio as B

CALLS = ("N0AAA", "N0BBB")
NOISE = 10.0  # int16 steps rms on the channel
RX_GAIN = 0.35  # the other radio's speaker level
PACKET_S = 0.0075


def air(radios, stop):
    """Both radios' packets in real time; a keyed radio hears nothing."""
    rng = np.random.default_rng(1)
    n = int(PACKET_S * radios[0].coder.rate)
    heard = [np.zeros(0), np.zeros(0)]
    due = time.monotonic()
    while not stop.is_set():
        for me, r in enumerate(radios):
            x, heard[me] = heard[me][:n], heard[me][n:]
            x = np.concatenate([x, np.zeros(n - len(x))]) + rng.normal(0, NOISE, n)
            r.exchange(np.zeros(n, np.int16) if r.keyed else np.round(np.clip(x, -32768, 32767)).astype(np.int16))
            for y in r.on_air:
                heard[1 - me] = np.concatenate([heard[1 - me], y * RX_GAIN])
            r.on_air.clear()
        due += PACKET_S
        time.sleep(max(0.0, due - time.monotonic()))


class Host:
    def __init__(self, binary, call, port, tci, folder):
        folder.mkdir()
        self.log = folder / "host.log"
        self.proc = subprocess.Popen(
            [binary, "--config", str(folder / "q.conf"), "--mycall", call, "--command-port", str(port), "--kiss-port", str(port + 5),
             "--tci", "--tci-host", f"127.0.0.1:{tci}", "--sample-rate", "48000", "--tx-path", "mic",
             "--ptt-on-delay-ms", "300", "--ptt-off-delay-ms", "150", "--log-dir", str(folder)],
            stdout=self.log.open("w"), stderr=subprocess.STDOUT)
        self.cmd, self.data = self._open(port), self._open(port + 1)
        self.lines = []
        threading.Thread(target=self._read, daemon=True).start()

    def _open(self, port):
        for _ in range(100):
            try:
                return socket.create_connection(("127.0.0.1", port))
            except OSError:
                time.sleep(0.1)
        raise SystemExit(f"host did not start: {self.log.read_text()[-2000:]}")

    def _read(self):
        for line in self.cmd.makefile(newline="\r"):
            self.lines.append(line.strip())

    def say(self, s):
        self.cmd.sendall(s.encode() + b"\r")

    def wait(self, what, s):
        end = time.monotonic() + s
        while not any(ln.startswith(what) for ln in self.lines):
            if time.monotonic() > end:
                raise SystemExit(f"no {what} in {s} s; host said {self.lines[-20:]}\n{self.log.read_text()[-3000:]}")
            time.sleep(0.05)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("host")
    ap.add_argument("--codec", choices=("cvsd", "msbc"), default="msbc")
    ap.add_argument("--bytes", type=int, default=20000)
    ap.add_argument("--timeout", type=float, default=120)
    a = ap.parse_args()
    codec = B.CVSD if a.codec == "cvsd" else B.MSBC
    stop = threading.Event()
    bridges = [B.Bridge(port=0) for _ in CALLS]
    threads = [threading.Thread(target=b.run, args=(stop.is_set,)) for b in bridges]
    for t in threads:
        t.start()
    hosts = []
    try:
        radios = [Radio(b, codec) for b in bridges]
        while not all(b.sco for b in bridges):
            time.sleep(0.01)
        threading.Thread(target=air, args=(radios, stop), daemon=True).start()
        with tempfile.TemporaryDirectory() as d:
            hosts = [Host(a.host, c, 18300 + 20 * i, b.port, Path(d) / c) for i, (c, b) in enumerate(zip(CALLS, bridges))]
            for h, c in zip(hosts, CALLS):
                h.say(f"MYCALL {c}")
                h.say("LISTEN ON")
            time.sleep(3)
            sent, start = os.urandom(a.bytes), time.monotonic()
            hosts[0].say(f"CONNECT {CALLS[0]} {CALLS[1]}")
            hosts[0].wait("CONNECTED", 40)
            up = time.monotonic()
            hosts[0].data.sendall(sent)
            got = b""
            hosts[1].data.settimeout(a.timeout)
            while len(got) < len(sent):
                data = hosts[1].data.recv(65536)
                if not data:
                    break
                got += data
            took = time.monotonic() - up
            overs = [r.got.count("AT+BLDN") for r in radios]
            print(f"{a.codec}: connected in {up - start:.1f} s, {len(got)} bytes in {took:.1f} s = {8 * len(got) / took:.0f} bps, "
                  f"{'identical' if got == sent else 'DIFFERENT'}; overs {overs}")
            hosts[0].say("DISCONNECT")
            hosts[0].wait("DISCONNECTED", 30)
            end = time.monotonic() + 15  # the last answers and the sign-off
            while time.monotonic() < end and (any(r.keyed for r in radios) or hosts[1].lines[-1:] != ["DISCONNECTED"]):
                time.sleep(0.1)
            time.sleep(1)
            assert not any(r.keyed for r in radios), "a radio was left transmitting"
            assert overs[0] and all(r.got.count("AT+BLDN") == r.got.count("AT+CHUP") for r in radios)
            return 0 if got == sent else 1
    finally:
        for h in hosts:
            h.proc.terminate()
            h.proc.wait(10)
        stop.set()
        for t in threads:
            t.join(5)


if __name__ == "__main__":
    sys.exit(main())
