# How much noise an FM session stands

Simulation only. Nothing here was measured on real radios.

Whole sessions (connect, then one station sends without stopping) through the
real modem, ARQ and gear shifter, and a simulated pair of FM radios
(`data2g/fmchannel.py`), at falling signal levels. Modem as of commit
aab6a6e (2027-01-02). Script: `scripts/fm_noise_study.py`, whose docstring has the
commands. Seeds 0 up, the same ones at every level. The C++ core, decision-directed
passes without a time limit (`--dd-budget inf`).

**CNR** is the mean carrier power over the noise in 15 kHz, for 12.5 kHz
radios too. **SINAD** is what the same simulated receiver gives a 1 kHz tone
at 60% of full deviation, which ties the scale to a radio's data sheet: the
usual sensitivity figure is the level for 12 dB SINAD, here about 5.5 dB CNR.
A dB more or less at the antenna is a dB of CNR.

## Fixed stations

Net bps over 120 s, connecting included: mean (lowest-highest). "None": no
session connected. 12 seeds from 2 dB down and 4 above, except 4 throughout
for the 12.5 kHz radio.

| CNR, dB | SINAD, dB (25 / 12.5 kHz) | mic, 25 kHz, NARROW | flat, WIDE | mic, 12.5 kHz, NARROW |
|---|---|---|---|---|
| 30 | 41.3 / 37.5 | 10544 (10047-10710) | 20868 (20825-20910) | 10306 (10081-10523) |
| 25 | 38.3 / 33.2 | 10208 (10081-10455) | 19202 (19159-19244) | 8925 (8925-8925) |
| 20 | 34.1 / 28.4 | 9528 (9146-9843) | 17616 (17119-18020) | 7582 (7582-7582) |
| 15 | 29.4 / 23.4 | 7382 (6919-7582) | 13396 (12580-13668) | 5958 (5321-6171) |
| 12 | - | 7310 (7310-7310) | 10846 (10846-10846) | 4088 (3927-4148) |
| 10 | 24.2 / 18.4 | 6069 (5865-6528) | 8432 (8279-8534) | 3927 (3927-3927) |
| 8 | 20.4 / 16.3 | 3940 (3587-4386) | 5380 (5321-5559) | 1394 (1394-1394) |
| 6 | 13.6 / 12.7 | 2716 (2448-2805) | 3272 (3094-3485) | 2558 (2312-2805) |
| 4 | 7.8 / 7.3 | 1198 (1190-1207) | 1670 (1615-1700) | 1194 (1088-1445) |
| 2 | 3.9 / 3.4 | 572 (510-578) | 1104 (1037-1122) | 574 (561-578) |
| 0 | 1.8 / 1.4 | 242 (204-272) | 421 (340-476) | 204 (204-204) |
| -2 | 0.8 / 0.6 | 94 (85-102) | 102 (102-102) | 26 (0-51) |
| -3 | - | 7 (0-17) | 37 (0-68) | 0 (0-0) |
| -4 | 0.3 / 0.2 | 0 (0-0) | 1 (0-17) | none |
| -5 | - | none | 0 (0-0), 2 of 12 connect | none |
| -6 | - | none | none | none |
| -8 | - | none | none | - |

- **Connecting** works down to -4 dB on a 25 kHz channel and -3 dB on a
  12.5 kHz one. One or two dB lower, no call is answered.
- **Carrying data** needs about 2 dB more: at -2 dB every 25 kHz session
  delivers, slowly (10 kB takes about 14 minutes). At -4 dB sessions are
  connected and almost nothing gets through.
- The 12.5 kHz radio is slower at 8 dB than at 6 dB, in all four seeds. The
  gear shifter sends about half its bursts there in `f55-64l-r50`, which seems
  to be too fast for that level; at 6 dB it stays on `f55-16qam-r47` (modes
  looked at in seed 1 only). Not fixed here.

## Moving in town

`mobile-urban` at 440 MHz, 40 km/h: multipath fading and 8 dB of shadowing.
CNR is the average, and the signal swings well above and below it. 12 seeds.

| CNR, dB | mic, NARROW | flat, WIDE |
|---|---|---|
| 30 | 4504 (3706-5100) | 8180 (5831-10115) |
| 25 | 3732 (2448-4692) | 5752 (3978-8483) |
| 20 | 2245 (1139-3604) | 3299 (2159-5644) |
| 15 | 1337 (663-2618) | 1920 (1071-2567) |
| 12 | 1102 (493-2210) | 1160 (578-2210) |
| 10 | 484 (34-850) | 932 (238-1751) |
| 8 | 354 (0-629) | 679 (306-1071) |
| 4 | 110 (0-391) | 147 (0-391) |
| 0 | 37 (0-187) | 27 (0-119) |

Every session connected and was still connected after 120 s, but from 8 dB
down some delivered nothing in that time (7 of 12 at 0 dB). For the same speed
as a fixed station, a vehicle needs about 7 dB more at the slowest speeds and
15 dB or more at 3-4 kbps.

## The signal drops mid-session

A fixed link at 25 dB for 45 s, then the level below for the remaining 165 s.
25 kHz mic and flat radios, 8 seeds each. "Still delivers": a further 1000
bytes completed more than 30 s after the drop.

| CNR after the drop, dB | mic: still delivers | mic: closed | flat: still delivers | flat: closed |
|---|---|---|---|---|
| 0 | 8 of 8 | 0 | 8 of 8 | 0 |
| -2 | 7 of 8 | 0 | 8 of 8 | 0 |
| -3 | 3 of 8 | 0 | 8 of 8 | 0 |
| -4 | 0 | 0 | 0 | 0 |
| -5 | 0 | 8 of 8 | 0 | 1 of 8 |
| -6, -8 | 0 | 8 of 8 | 0 | 8 of 8 |

A session closes (`LINK_LOST`) after 90 s in which it hears nothing. Around
-4 dB it hears just enough to stay connected without moving data.

The simulator checks every delivered byte against what was sent. None was
wrong in any run.

## What this leaves out

- Real radios' receivers, audio levels and squelch. The levels are set
  ideally and the squelch is open. A closed squelch would mute
  the bottom of these tables.
- Interference, other stations on the channel, and ignition noise: the noise
  is white.
- Frequency error between the radios.
- Radios slow to key up: 0.1 s is assumed.
