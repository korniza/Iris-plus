# Emergency nets on one FM channel

TLDR: station to station the modem is solid, but as a net of 6-10 stations it loses 18-46% of the messages sent
over KISS. A message layer above KISS (carrier sense, acks with resends, a relay) brings delivery to 99-100% in
simulation, with nothing changed on air. The layer exists only as the prototype in `scripts/emcomm_study.py`.

Simulation only. Nothing here was measured on radios.

## Method

`scripts/emcomm_net.py` runs one live native engine per station (FM profile) on a shared RF channel at complex
baseband: each receiver sums the carriers it hears, so collisions, capture, hidden stations and voice over data come
from the discriminator. Its decode knees agree with `qrqdelta.fmchannel` within about 0.2 dB (static, 16 bursts a point:
`f55-qpsk-r21` 94% against 75% at CNR 1 dB, both 0% at 0 and 100% at 2; `f55-qpsk-r40` 6% against 12% at 2 dB, both
100% at 3).

- 146 MHz, mic path, squelch open. PTT delay 0.6 s on handhelds, 0.3 s on bases.
- 80-byte messages to one base, or to everyone in `alert`.
- Seeds 1-5, the same channels and messages in every arm. The prototype was debugged on seed 101.
- "now" is the modem as shipped: port 0, `qpsk-r1/5`, mid-burst BUSY off.

## Results

Delivered: the share of messages that reached the base (`fire`, `basefail`: either post; `alert`: of station-message
pairs). Times are from writing a message to its arrival, a lost message counting as infinite. TX: seconds on air per
minute for each station but the base.

| scenario | arm | delivered | median s | p90 s | TX s/min |
|---|---|---|---|---|---|
| quake: 10 stations in one town, all at once, then 1 per 90 s each | now | 73.8% | 5.5 | lost | 2.6 |
| | sense (mid-burst BUSY on) | 71.2% | 5.5 | lost | 2.6 |
| | fast (`f55-qpsk-r21`) | 69.4% | 2.7 | lost | 1.6 |
| | cs (fast + carrier sense) | 92.0% | 5.7 | 22.9 | 1.6 |
| | ack (cs + acks) | 100% | 9.3 | 35.1 | 1.9 |
| | poll | 100% | 24.0 | 39.5 | 3.0 |
| fire: 8 teams hidden from each other | now | 76.9% | 4.3 | lost | 1.8 |
| | ack | 100% | 6.7 | 55.5 | 2.1 |
| | relay (ack + relay) | 99.0% | 10.8 | 71.5 | 3.2 |
| | poll | 100% | 23.6 | 37.6 | 2.9 |
| village: 2 of 5 stations can't hear the base | now | 61.8% | 4.3 | lost | 1.6 |
| | ack | 61.8% | 5.5 | lost | 2.8 |
| | relay | 100% | 10.5 | 83.2 | 2.4 |
| alert: one order to 9 stations | now | 82.2% | 4.0 | lost | |
| | ack | 88.9% | 2.8 | lost | |
| | relay | 98.9% | 2.8 | 128.1 | |
| voice: two talkers share the channel | now | 54.4% | 7.0 | lost | 2.1 |
| | cs | 93.5% | 14.2 | 51.5 | 1.3 |
| | ack | 98.9% | 21.1 | 97.8 | 1.6 |
| basefail: `fire`, the base dies at 140 s | ack | 82.3% | 27.4 | lost | 4.5 |
| | poll, no deputy | 73.9% | 102 | lost | 4.1 |
| | poll, with a deputy | 100% | 27.2 | 58.0 | 3.7 |
| flood: a 20 kB ARQ file beside 4 stations' messages | now | 73.1% | 4.3 | lost | 2.6 |
| | cs | 96.0% | 4.8 | 56.6 | 1.7 |
| | cs, file in 5 kB parts | 95.0% | 7.8 | 39.8 | 1.8 |
| | ack | 100% | 9.3 | 65.6 | 2.7 |

- The voice talkers lost 17.4% of their time to data in "now", 1.1% in cs, 3.7% in ack.
- The file arrived whole in all 25 runs. Median times: 61 s alone, 67 s in now, 42 s in cs, 108 s in parts.
- In `village` none of the 26 messages from the cut-off stations arrived without the relay; all did with it.

## What it says

- Carrier sense first: the largest gain for the least work, and the only one that protects voice. It reads the
  receiver's hiss, so it needs an open squelch.
- Acks next. On their own they make a cut-off station transmit for nothing (`village`), so they need the relay.
- The relay should act only when the base doesn't answer. In `fire` it cost half as much TX again for no gain.
- Polling never collides, at 24-27 s median. It needs a deputy.
- A faster mode alone halves the arrival time and loses as many messages.
- Mid-burst BUSY did nothing measurable: it needs over 2 s to see a burst.

Open: an alert takes over 2 minutes to reach a station only a relay hears, because the base tries relays one by one,
and missed it once in 10. Not simulated: squelch, wrong audio levels, recorded speech, two relays in a row, echoes
past 7 us. `alert` is 10 orders in all, so its shares are rough.

## Reproduce

```
QRQDELTA_PROFILE=fm tools/build_native.sh
QRQDELTA_PROFILE=fm .venv/bin/python scripts/emcomm_study.py run --seeds 1 2 3 4 5   # ~1.2 h on 4 cores, 0.6 GB a worker
QRQDELTA_PROFILE=fm .venv/bin/python scripts/emcomm_study.py report
```
