# How much noise does an FM data session stand? A simulation of the QRQ-Delta modem

**SY1EKQ**, QRQ-Delta project. 2 January 2027.

## Abstract

QRQ-Delta sends data between ordinary analog FM radios on VHF and UHF. This
study asks how weak a signal it can use. Whole sessions of the real modem were
run over a simulated pair of FM radios, at carrier-to-noise ratios (CNR, in
15 kHz) from 30 dB down to -8 dB. On a fixed 25 kHz link through the microphone
input, the net rate falls from 10.5 kbps at 30 dB to 6.1 kbps at 10 dB and
0.09 kbps at -2 dB, the lowest level at which every session still delivered data. That is
about 7.5 dB below the level where the same simulated receiver gives 12 dB
SINAD, the usual measure of an FM radio's sensitivity. Sessions connect at
-4 dB and never at -6 dB. A station driving in town gets 4.5 kbps at 30 dB and 0.5 kbps at
10 dB. Every byte delivered was correct. **All results are simulated. Nothing
here was measured on the air.**

## 1. Introduction

An FM voice channel degrades suddenly. Above a threshold near 10 dB CNR the
audio is clean, and below it the discriminator produces clicks that soon bury
speech [1]. A data modem can spend time to get through: it can send more slowly,
repeat what was lost, and check the result.

QRQ-Delta does all three. It has a ladder of modes from robust to fast, an ARQ
protocol that resends what did not decode, and a receiver-driven gear shifter
that picks the mode. What an operator gets depends on all of them together, so
this study measures whole sessions and not single transmissions. It asks:

1. What net rate does a session reach at each signal level?
2. At what level does it stop delivering, and stop connecting?
3. What happens when the signal drops in the middle of a session?

## 2. Method

**Sessions.** One station calls the other, connects and sends without stopping
for 120 s. The modem, the ARQ and the gear shifter are the real ones, at commit
`aab6a6e`. The net rate is every byte delivered in the 120 s, connecting included.

**Radios.** Audio goes through a simulated transmitter, a radio path and a
simulated receiver (`qrqdelta/fmchannel.py`) at complex baseband. Three radio pairs
were used:

| Radio | Audio path | Channel | Modem bandwidth |
|---|---|---|---|
| mic | microphone and speaker, 300-3000 Hz, pre-emphasis and limiter | 25 kHz | NARROW |
| flat | 9600 port, 10-6000 Hz | 25 kHz | WIDE |
| mic, 12.5 kHz | as mic, at half the deviation | 12.5 kHz | NARROW |

**Paths.** *Fixed* is a steady path with noise only. *Moving in town* is a
station at 40 km/h on 440 MHz, with six-path urban fading from COST 207 [2] and
8 dB of shadowing that changes over 50 m [3].

**Signal level.** CNR is the mean carrier power over the noise in 15 kHz, for
12.5 kHz radios too. One dB more at the antenna is one dB more CNR. To tie the
scale to a radio's data sheet, the SINAD of a 1 kHz tone at 60% of full
deviation was measured through the same simulated receivers.

**Runs.** Trial *k* uses the same random seed at every level. Fixed stations have
12 seeds from 2 dB down and 4 above, except 4 throughout for the 12.5 kHz radio.
The moving station has 12 throughout. The modem's C++ core was used, with no
time limit on its decoding passes.

**Signal drop.** A fixed link runs at 25 dB for 45 s, then at a lower level for
165 s, with 8 seeds. A session "still delivers" if a further 1000 bytes complete
more than 30 s after the drop.

## 3. Results

### 3.1 Fixed stations

![Net rate of fixed stations against carrier-to-noise ratio](fm-noise-study/fig1-fixed.svg)

*Figure 1. Net rate of fixed stations, mean over seeds. The scale is logarithmic, so levels where nothing was delivered are not drawn.*

**Table 1.** Net bps for fixed stations: mean (lowest-highest). "None": no
session connected.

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

- **Rate.** From 30 dB to 10 dB the rate falls by 40-60%. Below 10 dB it falls
  faster, as the receiver passes its threshold.
- **Lowest level for data.** At -2 dB every 25 kHz session delivers, slowly:
  10 kB takes about 14 minutes. At -4 dB almost nothing gets through.
- **Lowest level for a connection.** All 25 kHz sessions connect at -4 dB and
  none at -6 dB. The 12.5 kHz radio connects at -3 dB and not at -4 dB.
- **An anomaly.** The 12.5 kHz radio is slower at 8 dB than at 6 dB, in all four
  seeds. In the one seed examined, the gear shifter sent about half its bursts at
  8 dB in a mode that seems too fast for that level (`f55-64l-r50`), and stayed on
  a slower one (`f55-16qam-r47`) at 6 dB. This is not fixed.

### 3.2 Compared with voice

![SINAD against carrier-to-noise ratio for two simulated radios](fm-noise-study/fig3-sinad.svg)

*Figure 2. SINAD of a test tone through the same simulated receivers. Dashed: the lowest level where every 25 kHz session delivered data, and the 25 kHz radio's 12 dB SINAD level.*

The 25 kHz radio gives 12 dB SINAD at 5.5 dB CNR. Data still passes 7.5 dB lower,
where the tone's SINAD is under 1 dB. Intelligibility of speech was not tested.

### 3.3 Moving in town

![Net rate of a fixed and a moving microphone station](fm-noise-study/fig2-moving.svg)

*Figure 3. Net rate of a mic radio on a 25 kHz channel, fixed and moving. The shaded band spans the lowest and highest of the 12 seeds.*

**Table 2.** Net bps for a station moving in town: mean (lowest-highest).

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

Here CNR is an average, and the signal swings well above and below it. Every
session connected and was still connected after 120 s, but from 8 dB down some
delivered nothing in that time (7 of 12 at 0 dB). For the same speed as a fixed
station, a moving one needs about 7 dB more at the slowest speeds and 15 dB or
more at 3-4 kbps.

### 3.4 When the signal drops

![Sessions that still deliver or close after the signal drops](fm-noise-study/fig4-drop.svg)

*Figure 4. What became of 8 mic sessions after the signal fell from 25 dB to the level shown.*

**Table 3.** Sessions after the drop, of 8.

| CNR after the drop, dB | mic: still delivers | mic: closed | flat: still delivers | flat: closed |
|---|---|---|---|---|
| 0 | 8 of 8 | 0 | 8 of 8 | 0 |
| -2 | 7 of 8 | 0 | 8 of 8 | 0 |
| -3 | 3 of 8 | 0 | 8 of 8 | 0 |
| -4 | 0 | 0 | 0 | 0 |
| -5 | 0 | 8 of 8 | 0 | 1 of 8 |
| -6, -8 | 0 | 8 of 8 | 0 | 8 of 8 |

The modem closes a session after 90 s in which it hears nothing. Around -4 dB it
hears just enough to stay connected without moving data.

### 3.5 Correctness

The simulator compares every delivered byte with what was sent. None was wrong
in any run.

## 4. Discussion

For an operator, the useful range of a fixed link ends near -2 dB. The last few
dB are slow, so they suit a short message and not a file. The step from fixed to
moving costs more than the step from a 9600 port to a microphone, so a better
antenna or a stop at the roadside may gain more than a better audio connection.

A radio's squelch normally closes well above these levels. It must be open, or
it mutes signals the modem could still decode.

**Limits of the simulation:**

- Audio levels are set ideally, and no real radio's receiver was measured.
- The noise is white. Interference, other stations on the channel and ignition
  noise are left out.
- The two radios are exactly on frequency.
- The transmitter is assumed to key up in 0.1 s. A slower one lowers every rate.
- Above 2 dB each fixed point has only 4 seeds.

## 5. Conclusion

In simulation, a fixed QRQ-Delta link on a 25 kHz FM channel delivers correct data
down to about -2 dB CNR, about 7.5 dB below the 12 dB SINAD level, and connects down to
about -4 dB. Motion in town costs 7 to 15 dB or more. The next step is the same
measurement on the air, with two real radios and an attenuator, and a correction
of the gear shifter on 12.5 kHz channels.

## Reproducing this

```
QRQDELTA_PROFILE=fm tools/build_native.sh
R="python tools/with_native.py --dd-budget inf scripts/fm_noise_study.py"
export QRQDELTA_PROFILE=fm
$R level --radios mic flat mic-narrow --conditions static --cnrs -8 -6 -5 -4 -3 -2 0 2 --seeds 12
$R level --conditions static --cnrs 4 6 8 10 12 15 20 25 30 --seeds 4
$R level --radios mic flat --conditions mobile-urban --cnrs 0 4 8 10 12 15 20 25 30 --seeds 12
$R drop --radios mic flat --conditions static --cnrs -8 -6 -5 -4 -3 -2 0 --seeds 8
```

About 40 minutes on 4 cores. These give the 12.5 kHz radio 12 seeds at the low
levels, where the tables have 4. The runs behind this paper are
[level.csv](fm-noise-study/level.csv) and [drop.csv](fm-noise-study/drop.csv).
`fm-noise-study/make_figures.py` draws the figures, and
`fm-noise-study/make_pdf.sh` makes the [PDF](fm-noise-study/fm-noise-study.pdf).

## Acknowledgements

The modem and the FM channel simulator come from the project credited in the
[README](../README.md). The simulations were run, and this text was drafted,
with Claude (Anthropic).

## References

1. S. O. Rice, "Noise in FM receivers", in M. Rosenblatt (ed.), *Time Series
   Analysis*, Wiley, 1963.
2. M. Failli (ed.), *Digital land mobile radio communications: COST 207 final
   report*, Commission of the European Communities, 1989.
3. M. Gudmundson, "Correlation model for shadow fading in mobile radio systems",
   *Electronics Letters*, vol. 27, 1991.
