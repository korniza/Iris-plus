"""Emergency-communications scenarios on one FM channel, as the modem is today
and with fixes tried on top of it (scripts/emcomm_net.py: live native engines on
a shared RF channel). docs/emcomm-study.md has the scenarios and the results.

The fixes are `Mac`, a layer between the message app and the KISS port: nothing
in the modem or on air changes, and a station without it still hears the bursts.
It is a study prototype, not the product. Arms (ARMS), each adding to the last:

    now      a message goes to KISS as it is written: port 0, qpsk-r1/5, the
             engine's own channel access, mid-burst BUSY off (FM as shipped)
    sense    now, with mid-burst BUSY on (--busy-sense)
    fast     now, in f55-qpsk-r21: the same bytes in 2.0 s of air for 3.6
    cs       fast + carrier sense on the receiver's hiss, a wait and a random backoff
    ack      cs + every message acknowledged by its destination and resent
    relay    ack + a station that hears the base takes over a message the base
             didn't acknowledge
    poll     fast + the base asks each station in turn (no contention), its next
             round acknowledging; a deputy takes over if the base goes silent

    QRQDELTA_PROFILE=fm python scripts/emcomm_study.py run [--only quake fire] [--seeds 1 2 3]
    QRQDELTA_PROFILE=fm python scripts/emcomm_study.py report
"""

import os

for _v in ("OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "QRQDELTA_THREADS"):
    os.environ.setdefault(_v, "1")

import argparse
import json
import sys
import time
from concurrent.futures import ProcessPoolExecutor, as_completed
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import emcomm_net as E  # noqa: E402

OUT = E.ROOT / "runs" / "emcomm"
MSG_B = 80  # a status message: who, where, how many hurt, what is needed
STOCK, FAST = "qpsk-r1/5", "f55-qpsk-r21"
ALL = 255

# Mac timing (s). The gap between a burst and its ack is the receiver's decode plus key-up, ~0.35 s with
# BLOCK_S's latency, so a newcomer waits longer than that (DIFS); a slot outlasts key-up and sensing.
DIFS_S, DIFS_OTHER_S = 1.0, 3.0  # the second after a carrier that gave no frame: voice or an ARQ session
SLOT_S, CW0, CW_MAX = 0.3, 8, 64
ACK_WAIT_S = 3.2
MAX_TRIES = 8
CS_RATIO = 0.75  # carrier: the audio under this share of the open squelch's hiss...
CS_HANG_S = 0.5  # ... at any time in the last this long (loud speech reaches the hiss's level)
ACK_SLOT_S = 2.0  # an alert's acks, one station after another
POLL_REPLY_S = 1.4  # no carrier this long after a poll: nobody there
DEPUTY_S, FALLBACK_S = 45.0, 120.0
DATA, ACK, ALERT, ALERT_ACK, POLL, NIL, BEACON = range(1, 8)


class Log:
    def __init__(self):
        self.sent = {}  # id -> (src, time, dst)
        self.got = {}  # (id, station) -> first time
        self.dup = 0

    def deliver(self, mid, st, t):
        self.dup += (mid, st) in self.got
        self.got.setdefault((mid, st), t)


class Mac:
    """One station's message layer. `flags`: the arm's parts."""

    def __init__(self, s, log: Log, flags, n: int, base: int = 0, deputy: int | None = None):
        self.s, self.log, self.f, self.n, self.base, self.deputy = s, log, flags, n, base, deputy
        self.rng = np.random.default_rng([s.net.seed, 9, s.i])
        self.q = []  # my messages: kind, mid, dst, body, tries so far, at (not before), via (ask another station)
        self.wait = None  # (message, deadline): its ack is due
        self.t = 0.0
        self.lv, self.hiss = [], 0.0
        self.low_t = -9.0
        self.busy_end, self.was_busy, self.framed = -9.0, False, True
        self.back = None
        self.was_on = False
        self.base_heard = -1e9
        self.alert = None
        self.flight = None
        self.pq = None  # poller: [station asked, "sent" / "reply" / "next", reply deadline, a carrier heard]
        self.last_poll_ack = []
        self.beacon_at = 5.0
        self.timed = []  # replies due at a set time: [at, frame]
        self.held = {}
        self.via_ok = False  # my last message got through by another station: ask for one at once

    # -- app --
    def send(self, mid, size=MSG_B, dst=None):
        dst = self.base if dst is None else dst
        self.log.sent[mid] = (self.s.i, self.t, dst)
        body = bytes(1 + (mid * 7 + k) % 255 for k in range(size - 5))
        if not self.f & {"cs", "poll"}:
            self.s.kiss.enqueue(bytes([DATA, self.s.i + 1, mid % 250 + 1, dst % 250 + 1, 1]) + body)
            return
        if dst == ALL and "ack" in self.f:
            self.alert = dict(mid=mid, body=body, missing=[k for k in range(self.n) if k != self.s.i], round=0, at=self.t)
            return
        self.q.append(dict(k=DATA, mid=mid, dst=dst, body=body, tries=0, at=self.t, via=int(self.via_ok)))

    def frame(self, m):
        return bytes([m["k"], m.get("fwd", self.s.i) + 1, m["mid"] % 250 + 1, m["dst"] % 250 + 1, 1 + m.get("via", 0)]) + m["body"]

    @property
    def polled(self):
        """Poll mode, and a poller is there."""
        return "poll" in self.f and self.t - self.base_heard < FALLBACK_S

    @property
    def polls(self):
        """This station does the asking."""
        return "poll" in self.f and (self.s.i == self.base or (
            self.s.i == self.deputy and self.t - self.base_heard > DEPUTY_S and self.t > DEPUTY_S))

    def _sense(self):
        y = self.s.y
        if self.s.on or not y.any():
            return True
        r = float(np.sqrt(np.mean(y**2)))
        self.lv = (self.lv + [r])[-20:]
        if len(self.lv) == 20:
            self.hiss = max(self.hiss * 0.99999, float(np.mean(self.lv)))
        if r < CS_RATIO * self.hiss:
            self.low_t = self.t
        return self.t - self.low_t < CS_HANG_S or self.hiss == 0

    def _tx(self, frames, m=None):
        for f in frames:
            self.s.kiss.enqueue(f)
        self.flight = (m, self.t)

    def step(self, t):
        self.t = t
        e = self.s.engine
        for _, f, _ in e.take_kiss_rx():
            self.rx(bytes(f))
        self.s.kiss.take_events()
        e.events()
        if not self.f & {"cs", "poll"}:
            return
        busy = self._sense()
        if busy and not self.was_busy:
            self.framed = False
        if self.was_busy and not busy:
            self.busy_end = t - CS_HANG_S
        self.was_busy = busy
        if self.was_on and not self.s.on:  # my burst just ended
            self.framed = True
            self.busy_end = t
            m = self.flight and self.flight[0]
            if m is not None:
                self.wait = (m, t + ACK_WAIT_S)
            self.flight = None
            if self.pq is not None and self.pq[1] == "sent":  # my poll went: its answer is due
                self.pq = [self.pq[0], "reply", t + POLL_REPLY_S, False]
        self.was_on = self.s.on > 0
        if self.s.on or self.flight is not None:
            if self.flight is not None and not self.s.on and t - self.flight[1] > 20:  # the engine never sent it
                self.flight = None
            return
        if self.replies():
            return
        if self.polls:
            return self.poller(busy)
        if self.polled:
            return
        if self.wait is not None:
            if t < self.wait[1] or busy:
                return
            m = self.wait[0]
            m["tries"] += 1
            self.back = None
            if m["tries"] >= MAX_TRIES:
                self.q.remove(m)
            elif "relay" in self.f and m["tries"] >= 2:
                m["via"] = 1
            self.wait = None
        if self.alert is not None:
            return self.alerting(busy)
        if "relay" in self.f and self.s.i == self.base and t > self.beacon_at:
            if self.access(busy, 2):
                self.beacon_at = t + 60
                self._tx([bytes([BEACON, self.s.i + 1, 1, 1, 1])])
            return
        ready = [m for m in self.q if m["at"] <= t]
        if ready and self.access(busy, min(CW_MAX, CW0 << ready[0]["tries"])):
            m = ready[0]
            if m["k"] == DATA and self.f & {"ack", "poll"}:
                self._tx([self.frame(m)], m)
            else:
                self.q.remove(m)
                self._tx([self.frame(m)])

    def access(self, busy, cw):
        """CSMA: the channel free for DIFS, then a random number of free slots."""
        if self.back is None:
            self.back = float(self.rng.integers(0, cw)) * SLOT_S
        if busy or self.t - self.busy_end < (DIFS_S if self.framed else DIFS_OTHER_S):
            return False
        self.back -= E.BLOCK_S
        if self.back > 0:
            return False
        self.back = None
        return True

    # -- the base's alert to all --
    def alerting(self, busy):
        a = self.alert
        if self.t < a["at"]:
            return
        if not a["missing"] or a["round"] >= MAX_TRIES:
            self.alert = None
            return
        if not self.access(busy, 2):
            return
        a["round"] += 1
        bits = sum(1 << k for k in a["missing"])
        via = 0
        if "relay" in self.f and a["round"] >= 2:  # one that has it says it again, for those who can't hear me
            have = [k for k in range(self.n) if k != self.s.i and k not in a["missing"]]
            via = have[a["round"] % len(have)] + 1 if have else 0  # another each round
        self._tx([bytes([ALERT, self.s.i + 1, a["mid"] % 250 + 1, 1 + via, 1]) + bits.to_bytes(3, "big") + a["body"]])
        k = len(a["missing"])
        # my burst, the relay's and its acks
        a["at"] = self.t + 4.5 + (k * ACK_SLOT_S + 1) + ((6.0 + k * ACK_SLOT_S) if via else 0)

    # -- the base's polling --
    def poller(self, busy):
        if self.pq is None:
            self.pq = [self.s.i, "next", 0.0, False]
        k, state, due, heard = self.pq
        if state == "reply":
            if busy:
                self.pq[3] = True
                return
            if not heard and self.t < due:
                return
            if heard and self.t < self.busy_end + CS_HANG_S + 0.3:
                return
            self.pq[1] = "next"
        if busy or self.t < 3:
            return
        k = self.pq[0]
        while True:
            k = (k + 1) % self.n
            if k != self.s.i:
                break
        acks = self.last_poll_ack[-8:]
        self.last_poll_ack = self.last_poll_ack[-8:]
        fr = [bytes([POLL, self.s.i + 1, 1, k + 1, 1] + [x for a in acks for x in a])]
        mine = [m for m in self.q if m["dst"] == ALL][:1]
        for m in mine:
            self.q.remove(m)
            fr.append(self.frame(m))
        self._tx(fr)
        self.pq = [k, "sent", 0.0, False]

    def rx(self, f):
        t, me, i = self.t, self.s.i, self.s.i
        if not self.f & {"cs", "poll"}:
            self.app(f)
            return
        if len(f) < 5:
            return
        self.framed = True
        k, src, mid, dst, via = f[0], f[1] - 1, f[2], f[3] - 1, f[4] - 1
        if k in (POLL, BEACON) or src == self.base:
            self.base_heard = t
        if k == POLL:
            if "poll" in self.f and i != src:
                acked = {(f[j] - 1, f[j + 1]) for j in range(5, len(f) - 1, 2)}
                for m in list(self.q):
                    if (i, m["mid"] % 250 + 1) in acked:
                        self.q.remove(m)
                self.wait = None
                if dst == i:
                    now = self.q[:3]
                    self._tx([self.frame(m) for m in now] or [bytes([NIL, i + 1, 1, src + 1, 1])])
        elif k == DATA:
            self.app(f)
            if dst == i or (self.polls and dst == self.base):
                self.last_poll_ack = [x for x in self.last_poll_ack if x != (src + 1, mid)] + [(src + 1, mid)]
                if ("ack" in self.f or "poll" in self.f) and not self.polls:
                    self._tx([bytes([ACK, i + 1, mid, src + 1, 1])])
            elif via and "relay" in self.f and t - self.base_heard < 150 and (src, mid) not in self.held:
                # custody: mine now, if I am first (a few slots apart by who I am)
                self.held[(src, mid)] = [t + 0.05 + SLOT_S * int(self.rng.integers(0, 4)), f]
        elif k == ACK:
            if dst == i and self.wait is not None and self.wait[0]["mid"] % 250 + 1 == mid:
                m = self.wait[0]
                if m in self.q:
                    self.q.remove(m)
                self.via_ok = src != self.base
                self.wait = None
                self.back = None
            for h in [h for h in self.held if h == (dst, mid)]:
                self.held[h][0] = None
        elif k == ALERT and "ack" in self.f:
            self.app(f[:5] + f[8:])
            miss = [x for x in range(self.n) if int.from_bytes(f[5:8], "big") >> x & 1]
            if dst == i and not via:  # asked to say it again once the acks are in
                self.timed.append([t + 0.1 + len(miss) * ACK_SLOT_S, bytes([ALERT, i + 1, mid, 1, 2]) + f[5:]])
            if i in miss:
                self.timed.append([t + 0.05 + miss.index(i) * ACK_SLOT_S, bytes([ALERT_ACK, i + 1, mid, src + 1, 1])])
        elif k == ALERT:
            self.app(f[:5] + f[8:])
        elif k == ALERT_ACK:
            if self.alert is not None and src in self.alert["missing"]:
                self.alert["missing"].remove(src)
            elif dst == i and i != self.base:  # an ack for the alert I said again: passed on to the base
                self.q.append(dict(k=ALERT_ACK, mid=self.mid(mid), dst=self.base, body=b"", tries=0, at=t, fwd=src))

    def replies(self):
        """What is due at a set time, ahead of any queue: alert acks and repeats, a message taken over."""
        for v in self.timed:
            if self.t >= v[0]:
                self.timed.remove(v)
                self._tx([v[1]])
                return True
        for (src, mid), v in self.held.items():
            if v[0] is not None and self.t >= v[0]:
                v[0] = None
                self._tx([bytes([ACK, self.s.i + 1, mid, src + 1, 1])])
                self.q.append(dict(k=DATA, mid=self.mid(mid), dst=self.base, body=v[1][5:], tries=0, at=self.t))
                return True
        return False

    def mid(self, b):
        """A frame's message number: its byte on air is the number mod 250 (a run has fewer)."""
        return next((m for m in self.log.sent if m % 250 + 1 == b), None)

    def app(self, f):
        """A message's text, whoever it is for: everyone who hears it reads it."""
        mid = self.mid(f[2])
        if mid is not None and self.log.sent[mid][0] != self.s.i and f[0] in (DATA, ALERT):
            self.log.deliver(mid, self.s.i, self.t)


# --- scenarios ----------------------------------------------------------------------------------

ARMS = {"now": (STOCK, False, ()), "sense": (STOCK, True, ()), "fast": (FAST, False, ()),
        "cs": (FAST, False, ("cs",)), "ack": (FAST, False, ("cs", "ack")), "relay": (FAST, False, ("cs", "ack", "relay")),
        "poll": (FAST, False, ("poll",)), "poll-solo": (FAST, False, ("poll",))}
HAND, FIX = dict(ptt_delay_s=0.6), dict(ptt_delay_s=0.3)  # profiles/foritos.conf, vasi-mikrofono.conf


def poisson(rng, n_from, n_to, every_s, t0, t1):
    """(time, station)s: each station writes one message per `every_s` on average."""
    out = []
    for i in range(n_from, n_to):
        t = t0 + rng.exponential(every_s)
        while t < t1:
            out.append((t, i))
            t += rng.exponential(every_s)
    return sorted(out)


def quake(net, rng):
    """Ten stations in one town, all in range of each other: base, 2 cars, 7 handhelds on foot. Everyone reports
    within 10 s of the shock, then one message per station every 90 s."""
    kind = ["fix", "car", "car"] + ["foot"] * 7
    cond = {"fix": "fixed", "car": "mobile-urban", "foot": "pedestrian"}
    links = [(i, j, rng.uniform(14, 30), cond[kind[j]]) for j in range(10) for i in range(j)]
    msgs = [(20 + rng.uniform(0, 10), i) for i in range(1, 10)] + poisson(rng, 1, 10, 90, 40, 330)
    return [FIX] * 3 + [HAND] * 7, links, msgs, 420


def fire(net, rng):
    """A forest fire: the command post on a ridge hears eight teams in the ravines, and they don't hear each
    other (two neighbours in four may). One report per team every 90 s. Station 9: a second post beside the first."""
    links = [(0, j, rng.uniform(14, 26), "pedestrian") for j in range(1, 9)]
    links += [(j, 9, rng.uniform(14, 26), "pedestrian") for j in range(1, 9)] + [(0, 9, 30.0, "static")]
    links += [(j, j + 1, rng.uniform(8, 16), "pedestrian") for j in (1, 5)]
    return [FIX] + [HAND] * 8 + [FIX], links, poisson(rng, 1, 9, 90, 20, 330), 420


def village(net, rng):
    """A road cut by a landslide: stations 1 and 2 have no path to the base. 3, on the pass, hears both sides;
    4 and 5 are on the base's side. One message per station every 100 s."""
    links = [(0, 3, 20.0, "fixed"), (0, 4, 22.0, "pedestrian"), (0, 5, 18.0, "pedestrian"), (3, 4, 16.0, "pedestrian"),
             (4, 5, 20.0, "pedestrian"), (1, 2, 24.0, "pedestrian"), (1, 3, rng.uniform(12, 20), "pedestrian"),
             (2, 3, rng.uniform(12, 20), "pedestrian")]
    return [FIX] + [HAND] * 5, links, poisson(rng, 1, 6, 100, 20, 330), 420


def alert(net, rng):
    """An evacuation order from the base to nine stations, twice, 3 minutes apart: 3 strong, 3 middling,
    2 at the edge of range, and one behind a hill that only two others hear."""
    cn = [26, 24, 22, 15, 13, 12, 7, 6]
    links = [(0, j + 1, float(c), "pedestrian") for j, c in enumerate(cn)]
    links += [(i, j, rng.uniform(10, 22), "pedestrian") for j in range(1, 9) for i in range(1, j)]
    links += [(1, 9, 18.0, "pedestrian"), (2, 9, 16.0, "pedestrian")]
    return [FIX] + [HAND] * 9, links, [(20 + 170 * k, 0) for k in range(2)], 360


def voice(net, rng):
    """One channel for voice and data: two operators talk with overs of 5-12 s about half the time, and six
    stations send a message every 90 s. Everyone hears everyone."""
    links = [(i, j, rng.uniform(16, 28), "pedestrian" if j > 2 else "fixed") for j in range(7) for i in range(j)]
    t, wins = 10.0, [[], []]
    while t < 410:
        for k in range(int(rng.integers(2, 6))):
            d = rng.uniform(5, 12)
            wins[k % 2].append((t, t + d))
            t += d + rng.uniform(0.7, 1.8)
        t += rng.uniform(15, 45)
    for w in wins:
        net.add_voice(w, {i: rng.uniform(16, 28) for i in range(7)})
    return [FIX] + [HAND] * 6, links, poisson(rng, 1, 7, 90, 20, 330), 420


SCEN = {"quake": quake, "fire": fire, "village": village, "alert": alert, "voice": voice}
RUNS = {"quake": ("now", "sense", "fast", "cs", "ack", "poll"), "fire": ("now", "ack", "relay", "poll"),
        "village": ("now", "ack", "relay"), "alert": ("now", "ack", "relay"), "voice": ("now", "cs", "ack"),
        "basefail": ("ack", "poll-solo", "poll"), "flood": ("now-alone", "now", "cs", "cs-parts", "ack")}


def one(name, arm, seed):
    w0 = time.time()
    if name == "flood":
        return flood(arm, seed)
    scen = "fire" if name == "basefail" else name
    mode, sense, flags = ARMS[arm]
    rng = np.random.default_rng([seed, 3, list(SCEN).index(scen)])
    net = E.Net(seed, 420)
    log = Log()
    kinds, links, msgs, T = SCEN[scen](net, rng)
    for i, k in enumerate(kinds):
        s = net.add(f"SY{i}AA", mode=mode, sense=sense, **k)
        dep = 9 if scen == "fire" and arm != "poll-solo" else None
        s.mac = Mac(s, log, set(flags), len(kinds), deputy=dep)
    for i, j, c, cond in links:
        net.path(i, j, c, cond)
    todo = list(msgs)
    n = 0
    while net.t < T:
        while todo and todo[0][0] <= net.t:
            _, i = todo.pop(0)
            net.st[i].mac.send(n, dst=ALL if scen == "alert" else None)
            n += 1
        if name == "basefail" and net.t >= 140 and net.st[0].alive:
            net.st[0].alive = False
            net.st[0].on = 0
        net.step()
    hq = {0, 9} if scen == "fire" else {0}
    rows = [dict(src=src, t=round(t, 2), got={str(st): round(g - t, 2) for (m2, st), g in log.got.items() if m2 == m})
            for m, (src, t, _) in log.sent.items()]
    tx = [round(s.tx_s, 1) for s in net.st]
    spans = [tuple(x) for s in net.st for x in s.spans]
    grid = np.zeros(int(T / E.BLOCK_S) + 2, int)
    for a, b in spans:
        grid[int(a / E.BLOCK_S):int(b / E.BLOCK_S)] += 1
    v = np.zeros(len(grid), bool)
    for w in net.voice:
        for a, b in w["win"]:
            v[int(a / E.BLOCK_S):int(b / E.BLOCK_S)] = True
    return dict(scen=name, arm=arm, seed=seed, T=T, hq=sorted(hq), msgs=rows, tx=tx, bursts=len(spans),
                busy=float(np.mean(grid > 0)), collide=float(np.sum(grid > 1) / max(1, np.sum(grid > 0))),
                voice=float(v.mean()), voice_hit=float(np.sum(v & (grid > 0)) / max(1, v.sum())), dup=log.dup,
                wall=round(time.time() - w0))


PART_B, PART_GAP_S = 5_000, 12.0  # cs-parts: the file goes a part at a time, the channel left free between them


def flood(arm, seed, size=20_000, T=300.0):
    """A 20 kB file (a photo, a list of names) from a handheld to the base over the connected ARQ, while four other
    stations on the channel send a message a minute each to a fifth. now-alone: nobody else. cs-parts: in PART_B parts,
    PART_GAP_S apart."""
    w0 = time.time()
    rng = np.random.default_rng([seed, 3, 9])
    net = E.Net(seed, T)
    log = Log()
    mode, sense, flags = ARMS[arm.removesuffix("-alone").removesuffix("-parts")]
    a, b = net.add("SY0AA", kiss=False, **HAND), net.add("SY1AA", kiss=False, **FIX)
    net.path(0, 1, rng.uniform(16, 24), "pedestrian")
    msgs = []
    others = [(i, j, rng.uniform(14, 26)) for j in range(2, 7) for i in range(j)]
    traffic = poisson(rng, 3, 7, 60, 15, T - 60)  # to station 2, their collector
    if arm != "now-alone":
        for i in range(2, 7):
            s = net.add(f"SY{i}AA", mode=mode, sense=sense, **HAND)
            s.mac = Mac(s, log, set(flags), 7, base=2)
        for i, j, c in others:
            net.path(i, j, c, "pedestrian")
        msgs = traffic
    b.engine.listen()
    net.run(5)
    data, got = rng.bytes(size), bytearray()
    a.engine.connect("SY1AA", 1)
    part = PART_B if arm == "cs-parts" else size
    a.engine.session.write(data[:part])
    n, done, wrote, pause = 0, None, part, None
    while net.t < T:
        while msgs and msgs[0][0] <= net.t:
            i = msgs.pop(0)[1]
            net.st[i].mac.send(n)
            n += 1
        net.step()
        got += bytes(b.engine.session.read())
        if len(got) >= size:
            if done is None:
                done = net.t - 5
                a.engine.disconnect()
            if arm == "now-alone":
                break
        elif len(got) >= wrote:
            pause = net.t + PART_GAP_S if pause is None else pause
            if net.t >= pause:
                a.engine.session.write(data[wrote:wrote + part])
                wrote, pause = wrote + part, None
    assert bytes(got) == data[:len(got)]
    ev = [e for e in a.engine.events() if e.split()[0] in ("CONNECTED", "DISCONNECTED")]
    rows = [dict(src=src, t=round(t, 2), got={str(st): round(g - t, 2) for (m2, st), g in log.got.items() if m2 == m})
            for m, (src, t, _) in log.sent.items()]
    return dict(scen="flood", arm=arm, seed=seed, T=T, hq=[2], msgs=rows, tx=[round(s.tx_s, 1) for s in net.st],
                file_s=done, file_bytes=len(got), events=ev, bps=round(8 * len(got) / (done or net.t - 5)), wall=round(time.time() - w0))


# --- report ---------------------------------------------------------------------------------------


def boot(x, rng=np.random.default_rng(0)):
    x = np.asarray(x, float)
    m = [np.mean(x[rng.integers(0, len(x), len(x))]) for _ in range(2000)]
    return np.percentile(m, [5, 95])


def summary(rs):
    """One scenario and arm over its seeds -> figures (shares are means of the seeds' shares)."""
    hq, every, lat, tx, per = [], [], [], [], []
    for r in rs:
        if not r["msgs"]:
            continue
        ok = [min((m["got"][str(h)] for h in r["hq"] if str(h) in m["got"]), default=None) for m in r["msgs"]]
        if r["scen"] == "alert":  # every station is a destination
            ok = [m["got"].get(str(k)) for m in r["msgs"] for k in range(1, len(r["tx"]))]
        hq.append(np.mean([o is not None for o in ok]))
        lat += [o if o is not None else np.inf for o in ok]
        others = len(r["tx"]) - 1
        every.append(np.mean([len(m["got"]) / others for m in r["msgs"]]))
        tx.append(sum(r["tx"]) / max(1, sum(len(m["got"]) > 0 for m in r["msgs"])))
        per.append(np.mean([t / r["T"] * 60 for t in r["tx"][1:]]))
    q = lambda p: float(np.percentile(lat, p, method="inverted_cdf")) if lat else float("nan")  # noqa: E731
    return dict(hq=hq, every=every, med=q(50), p90=q(90), tx_msg=np.mean(tx) if tx else float("nan"), tx_min=np.mean(per) if per else 0)


def report(path):
    rows = [json.loads(x) for x in open(path)]
    for sc in RUNS:
        rs = [r for r in rows if r["scen"] == sc]
        if not rs:
            continue
        print(f"\n## {sc} ({len({r['seed'] for r in rs})} seeds)")
        print("| arm | delivered | 90% | to all | median s | p90 s | air s/msg | TX s/min/stn | overlap | extra |\n" + "|---" * 10 + "|")
        for arm in RUNS[sc]:
            x = [r for r in rs if r["arm"] == arm]
            if not x:
                continue
            s = summary(x)
            ex = ""
            if sc == "voice":
                ex = f"voice covered {100 * np.mean([r['voice_hit'] for r in x]):.1f}%"
            if sc == "flood":
                ex = (f"file done {sum(r['file_s'] is not None for r in x)}/{len(x)}, mean {np.mean([r['bps'] for r in x]):.0f} bps, "
                      f"times {sorted(round(r['file_s']) if r['file_s'] else 999 for r in x)}")
            lo, hi = boot(s["hq"]) if s["hq"] else (0, 0)
            co = np.mean([r.get("collide", 0) for r in x])
            print(f"| {arm} | {100 * np.mean(s['hq'] or [0]):.1f}% | {100 * lo:.0f}-{100 * hi:.0f} | {100 * np.mean(s['every'] or [0]):.1f}% | "
                  f"{s['med']:.1f} | {s['p90']:.1f} | {s['tx_msg']:.1f} | {s['tx_min']:.1f} | {100 * co:.1f}% | {ex} |")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["run", "report"])
    ap.add_argument("--only", nargs="+", default=list(RUNS))
    ap.add_argument("--arms", nargs="+")
    ap.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 9)))
    ap.add_argument("--workers", type=int, default=4)
    ap.add_argument("--out", default=str(OUT / "results.jsonl"))
    a = ap.parse_args()
    if a.what == "run":
        OUT.mkdir(parents=True, exist_ok=True)
        jobs = [(n, arm, s) for s in a.seeds for n in a.only for arm in RUNS[n] if not a.arms or arm in a.arms]
        with ProcessPoolExecutor(a.workers, max_tasks_per_child=1) as ex, open(a.out, "a") as fh:
            for f in as_completed([ex.submit(one, *j) for j in jobs]):
                fh.write(json.dumps(f.result()) + "\n")
                fh.flush()
    report(a.out)


if __name__ == "__main__":
    main()
