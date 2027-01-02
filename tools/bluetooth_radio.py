"""QRQ-Delta over a radio's Bluetooth, with no cable (Linux, Raspberry Pi).

A radio with Bluetooth audio (the AnyTone D878UVII, for one) is the "phone" and
looks for a headset. This program is that headset: it answers the radio's
hands-free connection (HFP, or the older HSP), moves the audio both ways, and
sends the headset button's commands as PTT. To QRQ-Delta it is a TCI server, so
the program needs no change and may run on another machine:

    python3 tools/bluetooth_radio.py
    ./qrq-delta --config profiles/bluetooth.conf   # Radio interface: TCI, localhost:50001, 48000 Hz

How to pair, set the levels and find the PTT method: docs/fm-bluetooth.md.
Tested against a software radio (tests/test_bluetooth_radio.py), not a real one.

Runs on the system's own python3, apart from the qrqdelta package:

    sudo apt install python3-numpy python3-dbus python3-gi libsbc1

Parts, from the radio to QRQ-Delta:

    Hfp         the headset's side of the command channel (text, AT commands)
    Cvsd, Msbc  audio packets to samples and back. CVSD is coded by the
                Bluetooth chip, which passes 8 kHz PCM; mSBC is coded here
    Bridge      one loop over every socket: the radio's packets are its clock
    WebSocket   as much of RFC 6455 as a TCI client needs
    bluez()     registers the headset with BlueZ, which hands over connections
"""

import argparse
import base64
import ctypes
import ctypes.util
import hashlib
import logging
import selectors
import socket
import struct
import sys
import threading
import time

import numpy as np

log = logging.getLogger("bluetooth_radio")

CVSD, MSBC = 1, 2  # HFP's codec numbers
NAMES = {CVSD: "CVSD (8 kHz)", MSBC: "mSBC (16 kHz)"}
TCI_RATE = 48000  # the one TCI rate that is a multiple of 8000 and 16000 (the FM profile's)
BLOCK = 960  # samples in a TX_CHRONO or an RX frame: 20 ms
TX_AHEAD = 3 * BLOCK  # transmit audio held here: 60 ms, over the network and scheduling jitter
TX_MAX = TCI_RATE  # a radio that takes no audio: keep 1 s, no more
DRAIN_S = 0.5  # on PTT off, wait at most this long for the audio held here to leave
TAIL_S = 0.05  # and this much more for the packets already in the Bluetooth chip
MAX_KEY_S = 30.0  # an over is 12 s at most (docs/fm-quickstart-el.md): past this something is stuck
SCO_RETRY_S = 3.0  # the radio has opened no audio link: ask for one ourselves, this often
CVSD_HOT_DBFS = -18.0  # above this CVSD's own noise costs speed (docs/fm-bluetooth.md: 14 dB SNR at -17, 24 at -23)
# Full scale out of QRQ-Delta lands here: CVSD's headroom as above, mSBC's for clipping alone.
TX_LEVEL_DB = {CVSD: -15.0, MSBC: -6.0}

# What a headset's buttons send: (key, unkey). Which one a radio takes as PTT depends on its firmware.
PTT = {
    "redial": ("AT+BLDN", "AT+CHUP"),  # two taps, then one
    "answer": ("ATA", "AT+CHUP"),
    "button": ("AT+CKPD=200", "AT+CKPD=200"),  # the same press both ways: if the first is ignored, the second keys
    "vox": (None, None),  # the radio keys on the audio
}

# HFP feature bits
HF_VOLUME, HF_CODECS = 1 << 4, 1 << 7
AG_NREC, AG_CODECS = 1 << 1, 1 << 9


class Hfp:
    """The headset's side of HFP's command channel. Feed it bytes; `send` takes bytes."""

    def __init__(self, send, codecs=(CVSD, MSBC), hsp=False):
        self._send, self.codecs, self.hsp = send, tuple(codecs), hsp
        self.codec = CVSD  # until the radio selects another
        self.ready = False
        self._buf = b""
        self._queue, self._waiting = [], None
        if hsp:  # the older profile has no handshake
            self.ready = True
        else:
            self.command(f"AT+BRSF={HF_VOLUME | (HF_CODECS if MSBC in self.codecs else 0)}")

    def command(self, cmd):
        """One at a time: the next waits for the answer to the last."""
        self._queue.append(cmd)
        self._next()

    def _next(self):
        if self._waiting is None and self._queue:
            self._waiting = self._queue.pop(0)
            log.debug("radio > %s", self._waiting)
            self._send(self._waiting.encode() + b"\r")

    def press(self, cmd):
        """A button, sent at once: PTT off may not wait for a radio that never answered the command before it."""
        self._waiting = cmd
        log.debug("radio > %s", cmd)
        self._send(cmd.encode() + b"\r")

    def feed(self, data):
        self._buf = (self._buf + data)[-4096:]
        while b"\r" in self._buf or b"\n" in self._buf:
            line, self._buf = self._buf.replace(b"\n", b"\r").split(b"\r", 1)
            if line.strip():
                self._line(line.strip().decode("ascii", "replace"))

    def _line(self, line):
        log.debug("radio < %s", line)
        if line in ("OK", "ERROR") or line.startswith("+CME ERROR"):
            cmd, self._waiting = self._waiting, None
            if line != "OK" and cmd:
                log.warning("the radio refused %s (%s)", cmd, line)
            if cmd == "AT+CMER=3,0,0,1":
                self.ready = True
                log.info("the radio accepted this computer as its headset")
            self._next()
        elif line.startswith("+BRSF:"):
            ag = _int(line)
            if ag & AG_CODECS and MSBC in self.codecs:
                self._queue.append("AT+BAC=" + ",".join(map(str, self.codecs)))
            self._queue += ["AT+CIND=?", "AT+CIND?", "AT+CMER=3,0,0,1"]
            if ag & AG_NREC:  # a speech cleaner takes a modem for noise
                self._queue.append("AT+NREC=0")
        elif line.startswith("+BCS:"):
            want = _int(line)
            if want in self.codecs:
                self.codec = want
                # an answer, not a command of ours: it may not wait behind one
                self._send(f"AT+BCS={want}\r".encode())
                log.info("audio codec: %s", NAMES[want])
            else:
                self._send(("AT+BAC=" + ",".join(map(str, self.codecs)) + "\r").encode())


def _int(line):
    try:
        return int(line.split(":", 1)[1])
    except ValueError:
        return 0


class Cvsd:
    """The Bluetooth chip codes CVSD itself: packets are 8 kHz int16 PCM."""

    rate, voice = 8000, 0x0060

    def decode(self, packet):
        return np.frombuffer(packet[:len(packet) & ~1], "<i2")

    def encode(self, pcm):
        return pcm.astype("<i2").tobytes()


class Msbc:
    """mSBC frames over a transparent link: a 2-byte header (1, then a sequence number), 57 bytes of SBC, a pad.
    The link may cut the 60 bytes anywhere, so frames are found by their header, and a hole in the sequence is
    filled with silence, which keeps the samples after it on time."""

    rate, voice = 16000, 0x0003
    SEQ = (0x08, 0x38, 0xC8, 0xF8)
    SAMPLES, SBC_BYTES, FRAME = 120, 57, 60

    def __init__(self):
        name = ctypes.util.find_library("sbc") or "libsbc.so.1"
        self._lib = ctypes.CDLL(name)  # OSError: not installed
        for f in ("sbc_encode", "sbc_decode"):
            fn = getattr(self._lib, f)
            fn.restype = ctypes.c_ssize_t
            fn.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p]
        self._enc, self._dec = self._new(), self._new()
        self._in, self._out, self._pcm = b"", b"", np.zeros(0, np.int16)
        self._tx_seq, self._rx_seq = 0, None

    def _new(self):
        sbc = ctypes.create_string_buffer(256)  # sbc_t is some 40 bytes
        if self._lib.sbc_init_msbc(sbc, 0):
            raise OSError("libsbc has no mSBC")
        return sbc

    def decode(self, packet):
        self._in += packet
        out = []
        while len(self._in) >= self.FRAME:
            at = self._in.find(b"\x01")
            if at < 0:
                self._in = b""
                break
            self._in = self._in[at:]
            if len(self._in) < self.FRAME:
                break
            if self._in[1] not in self.SEQ or self._in[2] != 0xAD:
                self._in = self._in[1:]
                continue
            frame, self._in = self._in[:self.FRAME], self._in[self.FRAME:]
            seq = self.SEQ.index(frame[1])
            lost = 0 if self._rx_seq is None else (seq - self._rx_seq - 1) % 4
            self._rx_seq = seq
            out.append(np.zeros(lost * self.SAMPLES, np.int16))
            pcm = ctypes.create_string_buffer(2 * self.SAMPLES)
            n = self._lib.sbc_decode(self._dec, frame[2:2 + self.SBC_BYTES], self.SBC_BYTES, pcm, len(pcm), None)
            # a damaged frame is silence, not noise
            out.append(np.frombuffer(pcm.raw, "<i2") if n == self.SBC_BYTES else np.zeros(self.SAMPLES, np.int16))
        return np.concatenate(out) if out else np.zeros(0, np.int16)

    def encode(self, pcm):
        self._pcm = np.concatenate([self._pcm, pcm])
        while len(self._pcm) >= self.SAMPLES:
            block, self._pcm = self._pcm[:self.SAMPLES], self._pcm[self.SAMPLES:]
            buf, wrote = ctypes.create_string_buffer(self.FRAME), ctypes.c_ssize_t()
            self._lib.sbc_encode(self._enc, block.astype("<i2").tobytes(), 2 * self.SAMPLES, buf, len(buf), ctypes.byref(wrote))
            self._out += bytes((1, self.SEQ[self._tx_seq])) + buf.raw[:self.SBC_BYTES] + b"\0"
            self._tx_seq = (self._tx_seq + 1) % 4
        out, self._out = self._out, b""
        return out


class Resampler:
    """48 kHz to `rate` (down) or back (up), sample by sample across calls. Flat to 0.4 `rate`, 60 dB down at 0.6."""

    def __init__(self, rate, up):
        self.n, self.up = TCI_RATE // rate, up
        width = 0.2 * rate / TCI_RATE
        taps = int(np.ceil((60 - 8) / (2.285 * 2 * np.pi * width))) | 1  # Kaiser's rule
        t = np.arange(taps) - taps // 2
        h = np.sinc(t / self.n) * np.kaiser(taps, 5.65)
        self.h = h / h.sum() * (self.n if up else 1)
        self.tail = np.zeros(taps - 1)
        self.phase = 0

    def __call__(self, x):
        if self.up:
            z = np.zeros(len(x) * self.n)
            z[::self.n] = x
            x = z
        if not len(x):
            return np.zeros(0)
        x = np.concatenate([self.tail, x])
        y = np.convolve(x, self.h, "valid")
        self.tail = x[len(x) - len(self.tail):]
        if self.up:
            return y
        out = y[self.phase::self.n]
        self.phase = (self.phase - len(y)) % self.n
        return out


class WebSocket:
    """One TCI client's connection, server side. feed() returns whole messages: str or bytes."""

    MAX_BYTES = 1 << 20  # of one message: a second of stereo float at 48 kHz is 384 kB

    def __init__(self, sock):
        self.sock, self.open = sock, False
        self._buf, self._parts, self._kind = b"", b"", 0

    def feed(self, data):
        """Raises ConnectionError when the client closes or breaks the protocol."""
        self._buf += data
        if not self.open:
            if b"\r\n\r\n" not in self._buf:
                if len(self._buf) > 8192:
                    raise ConnectionError("no WebSocket request")
                return []
            head, self._buf = self._buf.split(b"\r\n\r\n", 1)
            self._handshake(head.decode("latin-1"))
        out = []
        while (m := self._frame()) is not None:
            out += m
        return out

    def _handshake(self, head):
        fields = dict((k.strip().lower(), v.strip()) for k, _, v in (ln.partition(":") for ln in head.split("\r\n")[1:]))
        key = fields.get("sec-websocket-key")
        # a web page in the operator's browser can open ws://localhost too; it may not key the radio
        if not key or fields.get("origin", "").startswith("http"):
            self.sock.sendall(b"HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n")
            raise ConnectionError("not a TCI client")
        accept = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.sock.sendall(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           f"Sec-WebSocket-Accept: {accept}\r\n\r\n").encode())
        self.open = True

    def _frame(self):
        b = self._buf
        if len(b) < 2:
            return None
        n, at = b[1] & 0x7F, 2
        if n >= 126:
            size = 2 if n == 126 else 8
            if len(b) < at + size:
                return None
            n, at = int.from_bytes(b[at:at + size], "big"), at + size
        if n + len(self._parts) > self.MAX_BYTES or not b[1] & 0x80:
            raise ConnectionError("a frame no TCI client sends")
        if len(b) < at + 4 + n:
            return None
        mask, body = b[at:at + 4], b[at + 4:at + 4 + n]
        self._buf = b[at + 4 + n:]
        body = (np.frombuffer(body, np.uint8) ^ np.resize(np.frombuffer(mask, np.uint8), n)).tobytes()
        op = b[0] & 0x0F
        if op == 8:
            raise ConnectionError("closed")
        if op == 9:
            self._send(0xA, body)
        if op > 2:
            return []
        self._kind, self._parts = op or self._kind, self._parts + body
        if not b[0] & 0x80:
            return []
        whole, self._parts = self._parts, b""
        return [whole.decode("utf-8", "replace") if self._kind == 1 else whole]

    def _send(self, op, body):
        n = len(body)
        size = bytes((n,)) if n < 126 else b"\x7e" + n.to_bytes(2, "big") if n < 65536 else b"\x7f" + n.to_bytes(8, "big")
        self.sock.sendall(bytes((0x80 | op,)) + size + body)

    def text(self, s):
        self._send(1, s.encode())

    def binary(self, b):
        self._send(2, b)


# TCI's Stream header: 16 uint32, of which (receiver, rate, format, -, -, length, type, channels)
RX_AUDIO, TX_AUDIO, TX_CHRONO, FLOAT32 = 1, 2, 3, 3


def stream(kind, samples, length):
    return struct.pack("<16I", 0, TCI_RATE, FLOAT32, 0, 0, length, kind, 1, *[0] * 8) + samples.astype("<f4").tobytes()


class Bridge:
    """Every socket in one loop. The radio's audio packets are the clock: each one received is answered with one of
    the same size, and the transmit audio is asked for as it is used up."""

    def __init__(self, port=50001, host="127.0.0.1", ptt=PTT["redial"], codecs=(CVSD, MSBC), tx_level_db=None,
                 connect_sco=None, clock=time.monotonic):
        self.ptt, self.codecs, self.tx_level_db = ptt, codecs, tx_level_db
        self.connect_sco, self.clock = connect_sco, clock
        self.sel = selectors.DefaultSelector()
        self.server = socket.create_server((host, port))
        self.port = self.server.getsockname()[1]
        self.sel.register(self.server, selectors.EVENT_READ, self._accept)
        self._wake_r, self._wake_w = socket.socketpair()
        self.sel.register(self._wake_r, selectors.EVENT_READ, self._run_jobs)
        self._jobs, self._lock = [], threading.Lock()
        self.ws = self.hfp = self.rfcomm = self.sco = None
        self.keyed = False  # as the radio was last told
        self._unkey_at = self._key_since = self._sco_asked = None
        self._audio_reset()

    # -- life --

    def call(self, fn, *args):
        """From another thread: run fn(*args) in the loop."""
        with self._lock:
            self._jobs.append((fn, args))
        self._wake_w.send(b"x")

    def _run_jobs(self):
        self._wake_r.recv(4096)
        with self._lock:
            jobs, self._jobs = self._jobs, []
        for fn, args in jobs:
            fn(*args)

    def run(self, until=lambda: False):
        try:
            while not until():
                self.step()
        finally:
            self.close()

    def step(self, timeout=0.05):
        for key, _ in self.sel.select(timeout):
            if key.fileobj.fileno() >= 0:  # not closed by an earlier one this round
                key.data()
        self._timers()

    def close(self):
        if self.keyed:
            self._unkey()
            time.sleep(0.2)  # for the command to leave before its channel closes
        self._drop_client("closing")
        self.drop_radio()
        for s in (self.server, self._wake_r, self._wake_w):
            if s.fileno() >= 0:
                s.close()
        self.sel.close()

    def _timers(self):
        now = self.clock()
        if self.keyed and self._unkey_at is not None:
            if now >= self._unkey_at:
                self._unkey()
        elif self.keyed and now - self._key_since > MAX_KEY_S:
            log.error("keyed for %.0f s: releasing the PTT", MAX_KEY_S)
            self._unkey()
        if (self.connect_sco and self.hfp and self.hfp.ready and self.sco is None
                and now - self._sco_asked > SCO_RETRY_S):
            self._sco_asked = now
            self.connect_sco(self.hfp.codec)

    # -- the radio --

    def radio(self, sock, hsp=False):
        """A hands-free (or, `hsp`, headset) connection from the radio."""
        self.drop_radio()
        sock.setblocking(True)
        self.rfcomm = sock
        self.hfp = Hfp(self._to_radio, self.codecs, hsp)
        self._sco_asked = self.clock()
        self.sel.register(sock, selectors.EVENT_READ, self._rfcomm_read)
        log.info("the radio connected (%s)", "headset" if hsp else "hands-free")

    def _to_radio(self, data):
        try:
            self.rfcomm.sendall(data)
        except OSError as e:
            log.error("the radio's command channel: %s", e)

    def _rfcomm_read(self):
        try:
            data = self.rfcomm.recv(1024)
        except OSError:
            data = b""
        if data:
            self.hfp.feed(data)
        else:
            self.drop_radio()

    def drop_radio(self):
        if self.rfcomm is None:
            return
        if self.keyed:
            log.error("Bluetooth lost while transmitting: CHECK THAT THE RADIO HAS STOPPED")
        self.keyed, self._unkey_at = False, None
        self.sel.unregister(self.rfcomm)
        self.rfcomm.close()
        self.rfcomm = self.hfp = None
        self.drop_audio()
        log.info("the radio disconnected")

    def audio(self, sock, codec=None):
        """The radio's audio link is up."""
        if self.hfp is None:
            sock.close()
            return
        self.drop_audio()
        codec = codec or self.hfp.codec
        self.codec = Cvsd() if codec == CVSD else Msbc()
        self._audio_reset(codec)
        self.sco = sock
        self.sel.register(sock, selectors.EVENT_READ, self._sco_read)
        log.info("audio link up: %s", NAMES[codec])

    def drop_audio(self):
        if self.sco is not None:
            self.sel.unregister(self.sco)
            self.sco.close()
            self.sco = None
            self._sco_asked = self.clock()
            log.info("audio link down")

    def _audio_reset(self, codec=CVSD):
        rate = 8000 if codec == CVSD else 16000
        self.down, self.up = Resampler(rate, up=False), Resampler(rate, up=True)
        level = TX_LEVEL_DB[codec] if self.tx_level_db is None else self.tx_level_db
        self.tx_gain = 32767 * 10 ** (level / 20)
        self.hot_dbfs = CVSD_HOT_DBFS if codec == CVSD else -3.0
        self.tx = np.zeros(0)  # at the codec's rate, scaled, waiting for the radio
        self.asked = 0  # samples asked of QRQ-Delta and not come yet (48 kHz)
        self._packet = b""
        self._rx = np.zeros(0)
        self._rx_n, self._rx_sum, self._hot_told = 0, 0.0, False

    def _sco_read(self):
        try:
            packet = self.sco.recv(1024)
        except OSError:
            packet = b""
        if not packet:
            self.drop_audio()
            return
        pcm = self.codec.decode(packet)
        self._sco_write(len(packet))
        if self.keyed:
            self._ask()
        elif len(pcm):
            self._level(pcm)
            self._rx = np.concatenate([self._rx, self.up(pcm / 32768.0)])
            while len(self._rx) >= BLOCK:
                if self.ws and self.ws.open:
                    self._ws_send(stream(RX_AUDIO, self._rx[:BLOCK], BLOCK))
                self._rx = self._rx[BLOCK:]

    def _sco_write(self, size):
        while len(self._packet) < size:
            n = Msbc.SAMPLES if isinstance(self.codec, Msbc) else size // 2
            pcm, self.tx = self.tx[:n], self.tx[n:]
            pcm = np.concatenate([pcm, np.zeros(n - len(pcm))])
            self._packet += self.codec.encode(np.clip(np.round(pcm), -32768, 32767).astype(np.int16))
        out, self._packet = self._packet[:size], self._packet[size:]
        try:
            self.sco.send(out)
        except OSError as e:  # the link's end shows in recv
            log.debug("audio to the radio: %s", e)
        if self._unkey_at is not None and not len(self.tx):
            self._unkey_at = min(self._unkey_at, self.clock() + TAIL_S)

    def _level(self, pcm):
        """Tell the operator once a connection if the radio's audio is too loud for the codec."""
        self._rx_n += len(pcm)
        self._rx_sum += float(np.sum((pcm / 32768.0) ** 2))
        if self._rx_n >= 2 * self.codec.rate:
            db = 10 * np.log10(self._rx_sum / self._rx_n + 1e-12)
            log.debug("receive level %.0f dBFS", db)
            if db > self.hot_dbfs and not self._hot_told:
                self._hot_told = True
                log.warning("the radio's audio is loud (%.0f dBFS, want under %.0f): turn its Bluetooth speaker gain down",
                            db, self.hot_dbfs)
            self._rx_n, self._rx_sum = 0, 0.0

    # -- PTT --

    def key(self):
        self._unkey_at = None
        if self.keyed:
            return
        if self.hfp is None or not self.hfp.ready:
            log.error("asked to transmit, but the radio is not connected")
            return
        self.keyed, self._key_since = True, self.clock()
        self.tx, self.asked, self._rx = np.zeros(0), 0, np.zeros(0)
        if self.sco is None:
            log.warning("transmitting, but the radio has opened no audio link")
        if self.ptt[0]:
            self.hfp.press(self.ptt[0])
        self._ask()

    def release(self):
        """PTT off once the audio held here has gone out."""
        if self.keyed and self._unkey_at is None:
            self._unkey_at = self.clock() + (DRAIN_S if self.sco else 0)

    def _unkey(self):
        if self.keyed:
            self.keyed, self._unkey_at = False, None
            self.tx = np.zeros(0)
            if self.ptt[1] and self.hfp:
                self.hfp.press(self.ptt[1])

    def _ask(self):
        held = len(self.tx) * self.down.n
        while (self.ws and self.ws.open and self.sco and self.keyed and self._unkey_at is None
               and held + self.asked < TX_AHEAD):
            self.asked += BLOCK
            self._ws_send(stream(TX_CHRONO, np.zeros(0), BLOCK))

    def send_audio(self, x):
        """Transmit audio at 48 kHz, full scale 1."""
        self.tx = np.concatenate([self.tx, self.down(np.asarray(x, float)) * self.tx_gain])[:TX_MAX // self.down.n]

    # -- QRQ-Delta --

    def _accept(self):
        sock, peer = self.server.accept()
        if self.ws is not None:
            log.warning("a second TCI client, from %s: refused", peer[0])
            sock.close()
            return
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        sock.settimeout(1.0)
        self.ws = WebSocket(sock)
        self.sel.register(sock, selectors.EVENT_READ, self._ws_read)

    def _ws_read(self):
        try:
            data = self.ws.sock.recv(65536)
            if not data:
                raise ConnectionError("closed")
            was = self.ws.open
            messages = self.ws.feed(data)
            if self.ws.open and not was:
                log.info("QRQ-Delta connected")
                for line in ("protocol:ExpertSDR3,2.1;", "device:Bluetooth radio;", "trx_count:1;", "ready;"):
                    self._ws_send(line)
            for m in messages:
                if self.ws is None:  # lost while answering the one before
                    return
                self._text(m) if isinstance(m, str) else self._binary(m)
        except OSError as e:
            self._drop_client(e)

    def _ws_send(self, message):
        """Text or a frame; nothing if the client has gone."""
        try:
            if self.ws is not None:
                self.ws.text(message) if isinstance(message, str) else self.ws.binary(message)
        except OSError as e:
            self._drop_client(e)

    def _drop_client(self, why):
        if self.ws is None:
            return
        self._unkey()  # nobody left to release it
        self.sel.unregister(self.ws.sock)
        self.ws.sock.close()
        self.ws = None
        log.info("QRQ-Delta disconnected (%s)", why)

    def _text(self, message):
        for cmd in filter(None, (c.strip() for c in message.split(";"))):
            log.debug("QRQ-Delta: %s", cmd)
            name, _, args = cmd.partition(":")
            name, args = name.lower(), args.lower().split(",")
            if name == "trx" and len(args) >= 2 and args[0] == "0":
                self.key() if args[1] == "true" else self.release()
                self._ws_send(f"trx:0,{args[1]};")
            elif name == "audio_samplerate" and args[0] != str(TCI_RATE):
                log.error("QRQ-Delta's sample rate is %s: set it to %d", args[0], TCI_RATE)
                self._ws_send(f"audio_samplerate:{TCI_RATE};")
            elif args != [""]:
                self._ws_send(cmd + ";")

    def _binary(self, frame):
        if len(frame) < 64:
            return
        h = struct.unpack("<16I", frame[:64])
        if h[6] != TX_AUDIO or h[1] != TCI_RATE or h[2] != FLOAT32 or h[7] not in (1, 2):
            return
        x = np.frombuffer(frame[64:64 + (len(frame) - 64) // 4 * 4], "<f4")[::h[7]]
        self.asked = max(0, self.asked - len(x))
        if self.keyed:
            self.send_audio(np.clip(np.nan_to_num(x), -1, 1))


# -- BlueZ --

HFP_HF, HSP_HS = "0000111e-0000-1000-8000-00805f9b34fb", "00001108-0000-1000-8000-00805f9b34fb"
HFP_AG = "0000111f-0000-1000-8000-00805f9b34fb"
SOL_BLUETOOTH, BT_DEFER_SETUP, BT_VOICE = 274, 7, 11  # <bluetooth/bluetooth.h>
ANY = b"00:00:00:00:00:00"


def sco_listen(bridge):
    """Take the audio links the radio opens."""
    srv = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_SCO)
    srv.bind(ANY)
    srv.setsockopt(SOL_BLUETOOTH, BT_DEFER_SETUP, 1)
    srv.listen(1)

    def accept():
        sock, _ = srv.accept()
        codec = bridge.hfp.codec if bridge.hfp else CVSD
        try:
            sock.setsockopt(SOL_BLUETOOTH, BT_VOICE, struct.pack("<H", (Cvsd if codec == CVSD else Msbc).voice))
            sock.recv(1)  # deferred: the first read accepts the link, with the setting above
        except OSError as e:
            log.error("the radio's audio link: %s", e)
            sock.close()
            return
        bridge.audio(sock, codec)

    bridge.sel.register(srv, selectors.EVENT_READ, accept)


def sco_connect(bridge, address):
    """Open the audio link ourselves, on a thread: connecting can take seconds."""

    def work(codec):
        sock = None
        try:
            sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_SCO)
            sock.bind(ANY)
            sock.setsockopt(SOL_BLUETOOTH, BT_VOICE, struct.pack("<H", (Cvsd if codec == CVSD else Msbc).voice))
            sock.settimeout(SCO_RETRY_S - 0.5)
            sock.connect(address().encode())
            sock.settimeout(None)
        except OSError as e:
            log.debug("no audio link yet: %s", e)
            if sock:
                sock.close()
            return
        bridge.call(lambda: sock.close() if bridge.sco else bridge.audio(sock, codec))

    return lambda codec: threading.Thread(target=work, args=(codec,), daemon=True).start()


def bluez(bridge, device):
    """Register this computer as a headset; connections arrive on GLib's thread. Returns the radio's address."""
    import dbus
    import dbus.mainloop.glib
    import dbus.service
    from gi.repository import GLib

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    peer = {"address": device or ANY.decode()}

    class Profile(dbus.service.Object):
        hsp = False

        @dbus.service.method("org.bluez.Profile1", in_signature="oha{sv}", out_signature="")
        def NewConnection(self, path, fd, properties):
            peer["address"] = str(path).rsplit("dev_", 1)[-1].replace("_", ":")
            sock = socket.socket(fileno=fd.take())
            bridge.call(bridge.radio, sock, self.hsp)

        @dbus.service.method("org.bluez.Profile1", in_signature="o", out_signature="")
        def RequestDisconnection(self, path):
            bridge.call(bridge.drop_radio)

        @dbus.service.method("org.bluez.Profile1", in_signature="", out_signature="")
        def Release(self):
            pass

    manager = dbus.Interface(bus.get_object("org.bluez", "/org/bluez"), "org.bluez.ProfileManager1")
    for uuid, path, options in (
            (HFP_HF, "/qrqdelta/hfp", {"Version": dbus.UInt16(0x0107),
                                       # SDP's own bits: remote volume, wideband speech
                                       "Features": dbus.UInt16(0x0010 | (0x0020 if MSBC in bridge.codecs else 0))}),
            (HSP_HS, "/qrqdelta/hsp", {})):
        profile = Profile(bus, path)
        profile.hsp = uuid == HSP_HS
        try:
            manager.RegisterProfile(path, uuid, {"Name": "QRQ-Delta", "RequireAuthentication": False,
                                                 "RequireAuthorization": False, **options})
        except dbus.DBusException as e:
            sys.exit(f"Bluetooth: {e.get_dbus_message()}\nAnother program is the headset already, PipeWire or "
                     "PulseAudio as a rule: docs/fm-bluetooth.md says how to turn that off.")
    if device:
        def connect():
            objects = dbus.Interface(bus.get_object("org.bluez", "/"), "org.freedesktop.DBus.ObjectManager").GetManagedObjects()
            for path, interfaces in objects.items():
                if str(interfaces.get("org.bluez.Device1", {}).get("Address", "")).upper() == device.upper():
                    dbus.Interface(bus.get_object("org.bluez", path), "org.bluez.Device1").ConnectProfile(
                        HFP_AG, timeout=30, reply_handler=lambda: None,
                        error_handler=lambda e: log.error("connecting to the radio: %s", e.get_dbus_message()))
                    return
            log.error("%s is not paired with this computer", device)
        GLib.idle_add(connect)
    threading.Thread(target=GLib.MainLoop().run, daemon=True).start()
    return lambda: peer["address"]


TEST_S, TEST_HZ = 2.0, 1000.0


def ptt_test(bridge):
    """Once the radio is up: key it for TEST_S with a tone, release, done."""
    log.info("waiting for the radio")
    while not (bridge.hfp and bridge.hfp.ready and bridge.sco):
        bridge.step()
    log.warning("TRANSMITTING for %.0f s: watch the radio's transmit light", TEST_S)
    bridge.key()
    t = np.arange(int(TEST_S * TCI_RATE)) / TCI_RATE
    for block in np.array_split(0.4 * np.sin(2 * np.pi * TEST_HZ * t), 100):  # about the modem's own rms
        while len(bridge.tx) * bridge.down.n > TX_AHEAD and bridge.keyed:
            bridge.step()
        bridge.send_audio(block)
    bridge.release()
    end = bridge.clock() + 1.0
    while bridge.keyed or bridge.clock() < end:
        bridge.step()
    log.info("released. If the light came on and went off, this is the PTT method; if it is still on, "
             "press the radio's own PTT or switch it off")


def main():
    ap = argparse.ArgumentParser(description="QRQ-Delta over a radio's Bluetooth: this computer is the radio's headset.",
                                 epilog="How to pair and set up: docs/fm-bluetooth.md")
    ap.add_argument("--device", help="the radio's Bluetooth address: connect to it. Without it, wait for the radio")
    ap.add_argument("--ptt", choices=PTT, default="redial", help="what keys the radio (default redial)")
    ap.add_argument("--ptt-test", action="store_true", help="key the radio for 2 s with a tone and exit. IT TRANSMITS")
    ap.add_argument("--tx-level-db", type=float, help="transmit level under full scale (default -15 with CVSD, -6 with mSBC)")
    ap.add_argument("--no-msbc", action="store_true", help="CVSD only: if the radio connects but the audio is noise")
    ap.add_argument("--listen", default="127.0.0.1", help="address for QRQ-Delta to connect to (default this computer only)")
    ap.add_argument("--port", type=int, default=50001, help="TCI port (default 50001)")
    ap.add_argument("-v", "--verbose", action="store_true", help="log every command both ways")
    a = ap.parse_args()
    logging.basicConfig(level=logging.DEBUG if a.verbose else logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    codecs = (CVSD,) if a.no_msbc else (CVSD, MSBC)
    if not a.no_msbc:
        try:
            Msbc()
        except OSError as e:
            log.warning("no mSBC (%s): the slower CVSD only. apt install libsbc1", e)
            codecs = (CVSD,)
    bridge = Bridge(a.port, a.listen, PTT[a.ptt], codecs, a.tx_level_db)
    try:
        bridge.connect_sco = sco_connect(bridge, bluez(bridge, a.device))
        sco_listen(bridge)
        if a.ptt_test:
            ptt_test(bridge)
        else:
            log.info("waiting for the radio; QRQ-Delta connects to TCI %s:%d", a.listen, bridge.port)
            bridge.run()
    except KeyboardInterrupt:
        pass
    finally:
        bridge.close()


if __name__ == "__main__":
    main()
