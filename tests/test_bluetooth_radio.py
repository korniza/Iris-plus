"""tools/bluetooth_radio.py against a radio and a TCI client in software: the
headset handshake, audio both ways through each codec, the PTT's order and its
failsafes. Socket pairs stand in for Bluetooth; no adapter, no BlueZ."""

import base64
import ctypes.util
import os
import socket
import struct
import threading
import time

import numpy as np
import pytest
from scipy import signal

from qrqdelta import codes, modem
from qrqdelta.config import FS, PROFILE, SUBMODES
from tools import bluetooth_radio as B

CODECS = [pytest.param(B.CVSD, id="cvsd"),
          pytest.param(B.MSBC, id="msbc", marks=pytest.mark.skipif(
              not ctypes.util.find_library("sbc"), reason="libsbc is not installed"))]


class Radio:
    """The phone's side: answers the headset's commands, keys on its buttons, and trades audio packets."""

    def __init__(self, bridge, codec, answers=True, features=0x0202):
        self.codec, self.answers, self.features = codec, answers, features
        self.got, self.keyed, self.on_air = [], False, []
        self.rfcomm, theirs = socket.socketpair()
        self.sco, self._sco_theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.sco.settimeout(2)
        self.coder = B.Cvsd() if codec == B.CVSD else B.Msbc()
        self.packet = 48 if codec == B.CVSD else 24  # mSBC frames cut across USB's packets
        self.bridge = bridge
        threading.Thread(target=self._commands, daemon=True).start()
        bridge.call(bridge.radio, theirs)

    def _say(self, *lines):
        for line in lines:
            self.rfcomm.sendall(f"\r\n{line}\r\n".encode())

    def _commands(self):
        buf = b""
        while data := self.rfcomm.recv(1024):
            buf += data
            while b"\r" in buf:
                line, buf = buf.split(b"\r", 1)
                cmd = line.decode()
                self.got.append(cmd)
                self.keyed = {"AT+BLDN": True, "AT+CHUP": False}.get(cmd, self.keyed)
                if not self.answers:
                    continue
                if cmd.startswith("AT+BRSF="):
                    self._say(f"+BRSF: {self.features}")
                if cmd == "AT+CIND=?":
                    self._say('+CIND: ("service",(0,1)),("call",(0,1)),("callsetup",(0-3))')
                if cmd == "AT+CIND?":
                    self._say("+CIND: 1,0,0")
                self._say("OK")
                if cmd == "AT+CMER=3,0,0,1" and self.codec == B.MSBC:
                    self._say("+BCS: 2")
                if cmd in ("AT+CMER=3,0,0,1", "AT+BCS=2") and (cmd == "AT+BCS=2") == (self.codec == B.MSBC):
                    self.bridge.call(self.bridge.audio, self._sco_theirs)

    def exchange(self, pcm=None):
        """One packet each way; what comes back is on the air if the radio is keyed."""
        if pcm is None:
            pcm = np.zeros(120, np.int16)
        data = self.coder.encode(pcm)
        for i in range(0, len(data), self.packet):
            self.sco.send(data[i:i + self.packet])
            back = self.coder.decode(self.sco.recv(1024))
            if self.keyed:
                self.on_air.append(back)


class Client:
    """QRQ-Delta's side (native/app/tci.cpp): answers every TX_CHRONO from `play`."""

    def __init__(self, port, origin=None):
        self.sock = socket.create_connection(("127.0.0.1", port))
        self.sock.settimeout(5)
        self.buf, self.texts, self.rx, self.play = b"", [], [], np.zeros(0, np.float32)
        self.lock = threading.Lock()
        self.closed = False
        self.sock.sendall((f"GET / HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           f"Sec-WebSocket-Key: {base64.b64encode(os.urandom(16)).decode()}\r\nSec-WebSocket-Version: 13\r\n"
                           + (f"Origin: {origin}\r\n" if origin else "") + "\r\n").encode())
        while b"\r\n\r\n" not in self.buf:
            data = self.sock.recv(1024)
            if not data:
                raise ConnectionError("refused")
            self.buf += data
        head, self.buf = self.buf.split(b"\r\n\r\n", 1)
        self.status = int(head.split()[1])
        if self.status == 101:
            self.sock.settimeout(None)
            threading.Thread(target=self._read, daemon=True).start()

    def _take(self, n):
        while len(self.buf) < n:
            data = self.sock.recv(65536)
            if not data:
                raise OSError
            self.buf += data
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def _read(self):
        try:
            while True:
                op, n = self._take(2)
                if n >= 126:
                    n = int.from_bytes(self._take(2 if n == 126 else 8), "big")
                body = self._take(n)
                if op & 15 == 1:
                    self.texts.append(body.decode())
                    continue
                h = struct.unpack("<16I", body[:64])
                if h[6] == B.RX_AUDIO:
                    self.rx.append(np.frombuffer(body[64:], "<f4"))
                elif h[6] == B.TX_CHRONO:
                    x, self.play = self.play[:h[5]], self.play[h[5]:]
                    x = np.concatenate([x, np.zeros(h[5] - len(x), np.float32)])
                    self.send(2, B.stream(B.TX_AUDIO, x, h[5]))
        except OSError:
            self.closed = True

    def send(self, op, body):
        mask = os.urandom(4)
        n = len(body)
        size = bytes((0x80 | n,)) if n < 126 else b"\xfe" + n.to_bytes(2, "big") if n < 65536 else b"\xff" + n.to_bytes(8, "big")
        masked = (np.frombuffer(body, np.uint8) ^ np.resize(np.frombuffer(mask, np.uint8), n)).tobytes()
        with self.lock:
            self.sock.sendall(bytes((0x80 | op,)) + size + mask + masked)

    def text(self, s):
        self.send(1, s.encode())


def wait(cond, s=5.0):
    end = time.monotonic() + s
    while not cond():
        assert time.monotonic() < end, "timed out"
        time.sleep(0.002)


@pytest.fixture
def bridge():
    b = B.Bridge(port=0)
    stop = threading.Event()
    t = threading.Thread(target=b.run, args=(stop.is_set,), daemon=True)
    t.start()
    yield b
    stop.set()
    t.join(5)
    assert not t.is_alive()


def connect(bridge, codec, **kw):
    radio = Radio(bridge, codec, **kw)
    wait(lambda: bridge.sco is not None)
    client = Client(bridge.port)
    wait(lambda: "ready;" in client.texts)
    return radio, client


@pytest.mark.parametrize("codec", CODECS)
def test_handshake(bridge, codec):
    radio, _ = connect(bridge, codec)
    wait(lambda: bridge.hfp.ready and "AT+NREC=0" in radio.got)
    want = ["AT+BRSF=144", "AT+BAC=1,2", "AT+CIND=?", "AT+CIND?", "AT+CMER=3,0,0,1", "AT+NREC=0"]
    assert [c for c in radio.got if c != "AT+BCS=2"] == want
    assert bridge.hfp.codec == codec and isinstance(bridge.codec, B.Msbc if codec == B.MSBC else B.Cvsd)


def burst():
    """A burst of the profile's own modem at 48 kHz, full-scale peak, as QRQ-Delta hands it to TCI."""
    name = "f55-qpsk-r21" if PROFILE == "fm" else "qpsk-r1/2"
    spec = SUBMODES[name]
    sent = [np.random.default_rng(3).bytes(codes.payload_bytes(spec))]
    x = np.concatenate([np.zeros(FS // 5), modem.modulate(sent, name), np.zeros(FS // 5)])
    y = signal.resample_poly(x, B.TCI_RATE, FS)
    return sent, (y / np.abs(y).max()).astype(np.float32)


@pytest.mark.parametrize("codec", CODECS)
def test_transmit(bridge, codec):
    """Keyed before the audio, released after all of it, and the burst decodes on the radio's side."""
    radio, client = connect(bridge, codec)
    wait(lambda: bridge.hfp.ready and "AT+NREC=0" in radio.got)
    sent, client.play = burst()
    client.text("trx:0,true,tci;")
    wait(lambda: radio.keyed)
    while len(client.play):
        held = len(client.play)
        for _ in range(4):
            radio.exchange()
        # the software radio outruns real time: let the requested audio arrive, as 20 ms would
        wait(lambda: len(client.play) < held or bridge.asked == 0)
        wait(lambda: bridge.asked == 0)
    client.text("trx:0,false;")
    wait(lambda: bridge._unkey_at is not None)
    assert radio.keyed, "released with audio still held"
    end = time.monotonic() + 3
    while radio.keyed and time.monotonic() < end:
        radio.exchange()
    assert radio.got[-2:] == ["AT+BLDN", "AT+CHUP"]
    y = np.concatenate(radio.on_air) / 32768
    level = B.TX_LEVEL_DB[codec]
    assert abs(20 * np.log10(np.abs(y).max()) - level) < 2.0, "the peak lands at the codec's level"
    b = modem.demodulate(signal.resample_poly(y, FS, radio.coder.rate))
    assert b is not None and b.payloads == sent and all(b.crc_ok)


@pytest.mark.parametrize("codec", CODECS)
def test_receive(bridge, codec):
    radio, client = connect(bridge, codec)
    sent, x = burst()
    pcm = np.round(signal.resample_poly(x, radio.coder.rate, B.TCI_RATE) * 3000).astype(np.int16)
    for i in range(0, len(pcm) - 119, 120):
        radio.exchange(pcm[i:i + 120])
    for _ in range(20):
        radio.exchange()
    wait(lambda: sum(map(len, client.rx)) > len(x) - 2 * B.BLOCK)
    b = modem.demodulate(signal.resample_poly(np.concatenate(client.rx), FS, B.TCI_RATE))
    assert b is not None and b.payloads == sent and all(b.crc_ok)
    assert not radio.keyed and "AT+BLDN" not in radio.got


def test_release_does_not_wait_for_a_silent_radio(bridge):
    """A radio that answers no command after the handshake still gets the PTT off."""
    radio, client = connect(bridge, B.CVSD)
    wait(lambda: bridge.hfp.ready and "AT+NREC=0" in radio.got)
    radio.answers = False
    client.text("trx:0,true,tci;")
    wait(lambda: radio.keyed)
    client.text("trx:0,false;")
    wait(lambda: not radio.keyed)


def test_client_lost_while_keyed(bridge):
    radio, client = connect(bridge, B.CVSD)
    wait(lambda: bridge.hfp.ready)
    client.text("trx:0,true,tci;")
    wait(lambda: radio.keyed)
    client.sock.shutdown(socket.SHUT_RDWR)
    wait(lambda: not radio.keyed and bridge.ws is None)
    Client(bridge.port)  # and the next one is taken


def test_client_gone_before_its_answer(bridge):
    """The connection dies between a command and the reply to it: the radio is released, the bridge lives on."""
    radio, client = connect(bridge, B.CVSD)
    wait(lambda: bridge.hfp.ready)

    def broken(op, body):
        raise BrokenPipeError

    bridge.ws._send = broken
    client.text("trx:0,true,tci;trx:0,false;")
    wait(lambda: bridge.ws is None and "AT+CHUP" in radio.got)
    assert not radio.keyed and Client(bridge.port).status == 101


def test_stuck_key_is_released(bridge, monkeypatch):
    monkeypatch.setattr(B, "MAX_KEY_S", 0.2)
    radio, client = connect(bridge, B.CVSD)
    wait(lambda: bridge.hfp.ready)
    client.text("trx:0,true,tci;")
    wait(lambda: radio.keyed)
    wait(lambda: not radio.keyed)


def test_radio_lost(bridge):
    """Bluetooth drops in an over: no transmit state is left behind for the next connection."""
    radio, client = connect(bridge, B.CVSD)
    wait(lambda: bridge.hfp.ready)
    client.text("trx:0,true,tci;")
    wait(lambda: radio.keyed)
    radio.rfcomm.shutdown(socket.SHUT_RDWR)
    wait(lambda: bridge.rfcomm is None and bridge.sco is None)
    assert not bridge.keyed and not client.closed
    again = Radio(bridge, B.CVSD)
    wait(lambda: bridge.hfp is not None and bridge.hfp.ready and bridge.sco is not None)
    assert not again.keyed


def test_ptt_test(monkeypatch):
    """--ptt-test: one over, its tone on the air, and the radio released at the end."""
    monkeypatch.setattr(B, "TEST_S", 0.3)
    b = B.Bridge(port=0)
    radio = Radio(b, B.CVSD)
    done = threading.Event()

    def packets():
        while b.sco is None:
            time.sleep(0.002)
        while not done.is_set():
            radio.exchange()
            time.sleep(0.003)

    t = threading.Thread(target=packets)
    t.start()
    try:
        B.ptt_test(b)
    finally:
        done.set()
        end = time.monotonic() + 2
        while t.is_alive() and time.monotonic() < end:
            b.step()  # answers the packet under way
        b.close()
    assert [c for c in radio.got if c in ("AT+BLDN", "AT+CHUP")] == ["AT+BLDN", "AT+CHUP"] and not radio.keyed
    y = np.concatenate(radio.on_air) / 32768
    spectrum = np.abs(np.fft.rfft(y * np.hanning(len(y))))
    assert np.argmax(spectrum) * 8000 / len(y) == pytest.approx(B.TEST_HZ, abs=10)
    assert np.sum(y**2) / (y.max() ** 2 / 2) / 8000 == pytest.approx(0.3, abs=0.05), "all of it"


def test_a_web_page_cannot_key_the_radio(bridge):
    assert Client(bridge.port, origin="http://example.com").status == 403
    assert Client(bridge.port).status == 101


def test_second_client_refused(bridge):
    Client(bridge.port)
    with pytest.raises(OSError):
        c = Client(bridge.port)
        assert c.status == 101


@pytest.mark.skipif(not ctypes.util.find_library("sbc"), reason="libsbc is not installed")
def test_msbc_resynchronises():
    """Junk before a frame is skipped; a lost frame is silence of its own length."""
    m = B.Msbc()
    frames = m.encode(np.round(3000 * np.sin(2 * np.pi * 0.05 * np.arange(120 * 8))).astype(np.int16))
    frames = [frames[i:i + 60] for i in range(0, len(frames), 60)]
    assert len(frames) == 8
    y = m.decode(b"\x01\x01\x08" + b"".join(frames[:3] + frames[4:]))
    assert len(y) == 8 * 120
    assert not y[360:480].any() and np.abs(y[600:]).max() > 2000


def test_radio_without_wideband_speech():
    sent = []
    h = B.Hfp(sent.append)
    h.feed(b"\r\n+BRSF: 0\r\n\r\nOK\r\n")
    for _ in range(3):
        h.feed(b"\r\nOK\r\n")
    assert sent == [b"AT+BRSF=144\r", b"AT+CIND=?\r", b"AT+CIND?\r", b"AT+CMER=3,0,0,1\r"]
    assert h.ready and h.codec == B.CVSD


@pytest.mark.parametrize("rate", [8000, 16000])
def test_resampler(rate):
    """Whatever the block sizes: the modem's band flat, its image gone."""
    rng = np.random.default_rng(1)
    t = np.arange(B.TCI_RATE) / B.TCI_RATE
    down, up = B.Resampler(rate, up=False), B.Resampler(rate, up=True)
    for hz, want in ((450, 1.0), (3150, 1.0), (rate - 3000, 0.0)):
        x = np.sin(2 * np.pi * hz * t)
        cuts = np.sort(rng.integers(0, len(x), 60))
        y = np.concatenate([down(p) for p in np.split(x, cuts)])
        assert abs(len(y) - rate) <= 1
        assert np.sqrt(2 * np.mean(y[200:] ** 2)) == pytest.approx(want, abs=0.01)
        if want:
            z = np.concatenate([up(p) for p in np.array_split(y, 7)])
            assert np.sqrt(2 * np.mean(z[1000:] ** 2)) == pytest.approx(want, abs=0.01)
