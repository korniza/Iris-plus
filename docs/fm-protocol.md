# The FM profile on the air

**Spec, draft: not frozen.** What a QRQ-Delta station built for VHF and UHF FM
(`QRQDELTA_PROFILE=fm`) sends, complete enough to write another program that can
talk to it. Session version 1, protocol version 6.

It is public so that anyone can read what such a station sends. Nothing on the
air is encrypted: the scrambler (§6) is fixed and known, every code is listed
here or in the data files, and the session key only marks whose codeword it is.

FM shares most of its protocol with HF, so this page gives what differs and
names the document for the rest:

| Part | Where |
|---|---|
| The signal: timing, bands, headers, modes | here, §1 to §7 |
| Session frames, callsigns, extensions | here (§8), then [arq.md](arq.md) and chapters 7 to 10 of the [HF specification](protocol-spec/README.md) |
| Files between stations | [files.md](files.md) |
| Broadcast over KISS | [broadcast.md](broadcast.md) |
| Show of hands | [hand-burst.md](hand-burst.md), "FM: a channel is a time slot" |
| Every table in numbers | `protocol-spec/data-fm/fm_profile.json` |
| LDPC shift tables, DEFLATE dictionary | `protocol-spec/data/ldpc_shifts.json`, `zdict.bin` (shared with HF) |

`protocol-spec/export_fm_data.py` writes the FM file from the modem's own
tables. `tests/test_fm_protocol_spec.py` checks that the file is current, and
builds bursts from this page and the data files alone: bits and waveform come
out the same as the modem's.

Words: a *codeword* is one block of the error-correcting code. A *burst* is
one transmission of 1 to 64 codewords in one mode. Numbers are big-endian and
bits go most significant first. 0x marks hexadecimal.

## 1. The channel

An FM voice radio's audio, in at the microphone or at the flat ("9600") jack,
out at the speaker or the flat jack. The audio is real, 16000 samples a second.

| Cap code | Name | Audio width | Modes' bands |
|---|---|---|---|
| 0 | 500 Hz | 500 Hz | `n10` |
| 1 | NARROW | 2700 Hz | `n10`, `w`, `f55` |
| 2 | WIDE | 5350 Hz | `n10`, `w`, `f55`, `f108` |

A session uses the smaller of the two stations' caps. A station that transmits
through its microphone input never goes above NARROW.

How wide the radio signal is depends on the radio's deviation and filter, not
on this page. For the limits in Greece see
[fm-quickstart-el.md](fm-quickstart-el.md).

## 2. Timing

OFDM only. FM has no FSK modes, no single carrier and no universal front.

| Thing | Samples | Time |
|---|---|---|
| Useful symbol (carriers 50 Hz apart) | 320 | 20 ms |
| Cyclic prefix | 32 | 2 ms |
| Symbol | 352 | 22 ms |
| Preamble: prefix 64, then 8 repeats of 320 | 2624 | 164 ms |
| Frame: 1 pilot symbol, 5 data symbols | 2112 | 132 ms |
| Silence before and after the burst | 320 each | 20 ms |

## 3. Bands and symbols

| Band | Code | Carriers | First to last | Transmit filter | Header symbols | Header copy | Most codewords |
|---|---|---|---|---|---|---|---|
| `n10` | 1 | 10 | 1300 to 1750 Hz | 1225 to 1825 Hz | 10, and 2 pilots | no | 32 |
| `w` | 0 | 24 | 950 to 2100 Hz | 850 to 2200 Hz | 4 | yes | 64 |
| `f55` | 2 | 55 | 450 to 3150 Hz | 375 to 3225 Hz | 4 | yes | 64 |
| `f108` | 3 | 108 | 300 to 5650 Hz | 225 to 5725 Hz | 4 | yes | 64 |

Carrier k of a band is at `first + 50 k` Hz. A symbol with amplitudes X_k is

    x[n] = Re sum_k X_k exp(j 2 pi ((n - 32) f_k mod 16000) / 16000),   n = 0..351

**Pilot symbol.** Every carrier has amplitude 1 and the phase
`2 pi p_k / 1024`, p_k from the data file (`pilot_phase_1024ths`).

**Preamble.** The pilot symbol again, 2624 samples long, with its phase
reference at sample 64 (put 64 in place of 32 above). It repeats every 320
samples.

**Points.** QPSK and 16-QAM are Gray-coded squares. The 64 and 256-point
constellations are learned, so their points are listed. In all of them a
label's first bit is its most significant, and point number = label.

## 4. Header

16 bits say what follows: 10 bits v, then CRC-6 of v.

    v = index << 6 | (codewords - 1)        on w, f55, f108  (index 0-15)
    v = index << 5 | (codewords - 1)        on n10           (index 0-31)

CRC-6 is x^6 + x + 1 over v's 10 bits. Its register starts at 0x26: the
protocol version (6) XOR FM's tag (0x20). HF starts elsewhere, so the two
never read each other's headers. Header word = v << 6 | CRC.

The 16 bits times the band's generator matrix (`header_generator_16xN`, mod 2)
give the coded bits. Pairs go to QPSK, carrier by carrier, symbol by symbol.

- `w`, `f55`, `f108`: 4 header symbols, then the first frame. There is no pilot
  between them: the first frame opens with one.
- `n10`: 5 header symbols, a pilot, 5 header symbols, a pilot.

**Header copy.** On `w`, `f55` and `f108` one more frame carries the header
again: after the 2nd data frame, or after the last if there are fewer. It is a
pilot symbol, then header symbols 0, 1, 2, 3, 0.

**CONNECT** has header indexes of its own, and the called station's hash where
the codeword count goes (the burst is always one codeword):

| Band | Index | The codeword is in mode | Hash bits |
|---|---|---|---|
| `w` | 15 | `qpsk-r1/5` | 6 |
| `n10` | 31 | `n10-qpsk-r1/3` | 5 |
| `n10` | 30 | `n10-qpsk-r1/5` | 5 |

The hash is 32-bit FNV-1a (offset 0x811C9DC5, prime 0x01000193) of the called
callsign, trimmed, upper case, ASCII. Then `(h XOR h >> 16)`, its low 5 or 6
bits.

## 5. Burst

    silence | preamble | header | frame | frame | [header copy] | frame ... | pilot | silence

Each codeword fills a whole number of frames (§7's table), and a pilot symbol
closes the burst. The silence is part of the burst.

**Levels.** This is the transmitter's own business, and a receiver needs none
of it. QRQ-Delta clips the envelope three times at the mode's headroom over
its mean (`clip_headroom_db`; factors 1, 1.5 and 2), filtering to the band
each time. It then sets unit RMS, and plays one unit at a fifth of full scale.
To a microphone input, 64-point modes go out at 0.70 and 256-point modes at
0.55 of that. To a flat jack the audio is tilted 3 dB per octave, and 16-QAM
and up are not clipped.

`data_gain` in the data file is what the clipper leaves of the data symbols'
amplitude against the pilots' (`data_gain_1_frame`: in a burst of one frame). A
receiver of 16-QAM and up should divide it out.

## 6. Codewords

A payload of fixed size becomes a codeword in six steps.

**1. CRC.** 24 bits for polar modes, 32 for LDPC modes with 512 information
bits or more, else 16 (`crc_bits`).

| CRC | Polynomial | Start | Form |
|---|---|---|---|
| 16 | 0x1021 | 0xFFFF | not reflected, no final XOR |
| 24 | 0xB2B117 | 0xFFFFFF | not reflected, no final XOR |
| 32 | 0xEDB88320 | 0xFFFFFFFF | reflected, final XOR 0xFFFFFFFF (zlib's) |

**2. Mask.** The CRC is XORed with a number that says whose codeword this is
([arq.md](arq.md) §2). For session key K, direction byte d and sequence byte s
it is zlib's CRC-32 of the four bytes `K >> 8, K & 255, d, s`, or 1 if that is
0, cut to the CRC's length. With key 0, used outside sessions and for the
connection's answers, the mask is 0. Only CONNECT's is 0xC0C0C0. So
identification, CQ and connection frames can be checked by anyone.

**3. Fill.** Payload, CRC, then zeros up to `k_bits`.

**4. Scramble.** XOR with a fixed sequence. For the codeword at position i in
the burst (from 0) the 9-bit register starts at `1 + (i x 0x9E3779B1) mod 511`.
Each step outputs `bit 8 XOR bit 4`, and shifts that bit in at the bottom.

**5. Encode.**

- **LDPC.** The mode names a table of shifts (`bg1_z...`: 22 information
  columns, `bg2_z...`: 10), its block size z and how many rows to use. Entry s
  at row r, column c ties check `r z + i` to bit `c z + (i + s) mod z`; -1 ties
  nothing. Put the information bits in the first columns with zeros after them.
  The first 4 rows give the first 4 parity blocks, solved together. Each
  further row gives the one parity block on its own column. Send the bits from
  2z on, leaving the added zeros out, `coded_bits` of them. A resend may carry
  the next stretch of the same code with all its rows, going round at the end:
  version v starts at v x `coded_bits`.
- **Polar.** The mother code has `mother` inputs, all zero but those in
  `info_pos`: input `info_pos[j]` gets information bit `input_order[j]`. Apply
  the butterfly (for h = 1, 2, 4 ...: the first h of every 2h bits take the XOR
  of the next h). Send the bits at `sent_pos`.

**6. Interleave.** Coded bit number `interleaver[j]` goes out j-th.

## 7. Modes, and codewords onto carriers

The number is what one station sends the other to ask for a mode. Speed is
payload over the codeword's own frames, without preamble, header, copy or
turnarounds.

| No. | Mode | Band | Index | Points | Code | Frames per codeword | k | Payload bytes | Coded bits | bit/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | `n10-qpsk-r1/5` | n10 | 5 | gray-qam4 | ldpc | 10 | 200 | 23 | 1000 | 139 |
| 1 | `n10-qpsk-r1/3` | n10 | 9 | gray-qam4 | ldpc | 10 | 336 | 40 | 1000 | 242 |
| 2 | `n10-qpsk-r1/2` | n10 | 10 | gray-qam4 | ldpc | 10 | 496 | 60 | 1000 | 364 |
| 3 | `n10-16qam-r1/3` | n10 | 11 | gray-qam16 | ldpc | 10 | 664 | 79 | 2000 | 479 |
| 4 | `n10-qpsk-r3/4` | n10 | 12 | gray-qam4 | ldpc | 10 | 752 | 90 | 1000 | 545 |
| 5 | `n10-16qam-r1/2` | n10 | 13 | gray-qam16 | ldpc | 10 | 1000 | 121 | 2000 | 733 |
| 6 | `n10-16qam-r2/3` | n10 | 14 | gray-qam16 | ldpc | 10 | 1336 | 163 | 2000 | 988 |
| 7 | `n10-16qam-r3/4` | n10 | 15 | gray-qam16 | ldpc | 10 | 1504 | 184 | 2000 | 1115 |
| 8 | `qpsk-r1/5` | w | 5 | gray-qam4 | ldpc | 8 | 384 | 46 | 1920 | 348 |
| 9 | `qpsk-r1/3` | w | 6 | gray-qam4 | ldpc | 8 | 640 | 76 | 1920 | 576 |
| 10 | `qpsk-r1/2` | w | 7 | gray-qam4 | ldpc | 8 | 960 | 116 | 1920 | 879 |
| 11 | `16qam-r1/3` | w | 8 | gray-qam16 | ldpc | 4 | 640 | 76 | 1920 | 1152 |
| 12 | `qpsk-r3/4` | w | 9 | gray-qam4 | ldpc | 8 | 1440 | 176 | 1920 | 1333 |
| 13 | `16qam-r1/2` | w | 10 | gray-qam16 | ldpc | 8 | 1920 | 236 | 3840 | 1788 |
| 14 | `f55-qpsk-r21` | f55 | 0 | gray-qam4 | ldpc | 4 | 456 | 55 | 2200 | 833 |
| 15 | `f55-qpsk-r40` | f55 | 1 | gray-qam4 | ldpc | 4 | 888 | 107 | 2200 | 1621 |
| 16 | `f55-qpsk-r60` | f55 | 2 | gray-qam4 | ldpc | 4 | 1320 | 161 | 2200 | 2439 |
| 17 | `f55-16qam-r47` | f55 | 3 | gray-qam16 | ldpc | 2 | 1040 | 126 | 2200 | 3818 |
| 18 | `f55-64l-r50` | f55 | 4 | c64-w48-r12 | ldpc | 2 | 1648 | 202 | 3300 | 6121 |
| 19 | `f55-64l-r67` | f55 | 5 | c64-w48-r12 | ldpc | 2 | 2216 | 273 | 3300 | 8273 |
| 20 | `f55-64l-r75` | f55 | 6 | c64-w48-r23 | ldpc | 2 | 2472 | 305 | 3300 | 9242 |
| 21 | `f55-64l-r80` | f55 | 7 | c64-w48-r23 | ldpc | 2 | 2640 | 326 | 3300 | 9879 |
| 22 | `f55-64l-r83` | f55 | 8 | c64-w48-r23 | ldpc | 2 | 2752 | 340 | 3300 | 10303 |
| 23 | `f55-256l-r67` | f55 | 9 | c256-w48-r12 | ldpc | 1 | 1480 | 181 | 2200 | 10970 |
| 24 | `f55-256l-r72` | f55 | 10 | c256-w48-r12 | ldpc | 1 | 1584 | 194 | 2200 | 11758 |
| 25 | `f55-256l-r80` | f55 | 11 | c256-w48-r58 | ldpc | 1 | 1760 | 216 | 2200 | 13091 |
| 26 | `f55-256l-r83` | f55 | 12 | c256-w48-r58 | ldpc | 1 | 1832 | 225 | 2200 | 13636 |
| 27 | `f55-256l-r88` | f55 | 13 | c256-w48-r58 | ldpc | 1 | 1928 | 237 | 2200 | 14364 |
| 28 | `f108-qpsk-r21` | f108 | 0 | gray-qam4 | ldpc | 2 | 456 | 55 | 2160 | 1667 |
| 29 | `f108-qpsk-r41` | f108 | 1 | gray-qam4 | ldpc | 2 | 888 | 107 | 2160 | 3242 |
| 30 | `f108-qpsk-r60` | f108 | 2 | gray-qam4 | ldpc | 2 | 1296 | 158 | 2160 | 4788 |
| 31 | `f108-16qam-r41` | f108 | 3 | gray-qam16 | ldpc | 1 | 888 | 107 | 2160 | 6485 |
| 32 | `f108-64l-r40` | f108 | 4 | c64-w48-r12 | ldpc | 1 | 1296 | 158 | 3240 | 9576 |
| 33 | `f108-64l-r50` | f108 | 5 | c64-w48-r12 | ldpc | 1 | 1616 | 198 | 3240 | 12000 |
| 34 | `f108-64l-r59` | f108 | 6 | c64-w48-r12 | ldpc | 1 | 1920 | 236 | 3240 | 14303 |
| 35 | `f108-64l-r67` | f108 | 7 | c64-w48-r23 | ldpc | 1 | 2176 | 268 | 3240 | 16242 |
| 36 | `f108-64l-r75` | f108 | 8 | c64-w48-r23 | ldpc | 1 | 2432 | 300 | 3240 | 18182 |
| 37 | `f108-64l-r80` | f108 | 9 | c64-w48-r23 | ldpc | 1 | 2592 | 320 | 3240 | 19394 |
| 38 | `f108-256l-r67` | f108 | 10 | c256-w48-r12 | ldpc | 1 | 2896 | 358 | 4320 | 21697 |
| 39 | `f108-256l-r75` | f108 | 11 | c256-w48-r58 | ldpc | 1 | 3240 | 401 | 4320 | 24303 |
| 40 | `f108-256l-r80` | f108 | 12 | c256-w48-r58 | ldpc | 1 | 3456 | 428 | 4320 | 25939 |
| 41 | `f108-256l-r87` | f108 | 13 | c256-w48-r58 | ldpc | 1 | 3776 | 468 | 4320 | 28364 |
| 42 | `polar-k96-f8` | w | 1 | gray-qam4 | polar | 8 | 104 | 10 | 1920 | 76 |
| 43 | `polar-k96-f4` | w | 2 | gray-qam4 | polar | 4 | 104 | 10 | 960 | 152 |
| 44 | `polar-k192-f8` | w | 3 | gray-qam4 | polar | 8 | 200 | 22 | 1920 | 167 |
| 45 | `ack-4f` | w | 0 | gray-qam4 | polar | 4 | 56 | 4 | 960 | 61 |
| 46 | `ack-1f` | w | 4 | gray-qam4 | polar | 1 | 56 | 4 | 240 | 242 |
| 47 | `n10-ack-4f` | n10 | 2 | gray-qam4 | polar | 4 | 56 | 4 | 400 | 61 |

Numbers 42 to 47 carry control and short messages.

**Dealing.** Codewords are dealt in groups of `max(1, 8 / frames per
codeword)` (whole division), each group over its own stretch of the burst.
Within a group of n codewords, symbol by symbol (a symbol's bits stay
together): the first symbol of each codeword in turn, then the second of each,
and so on. Each OFDM symbol takes the next N of these, N the band's carriers.

**Rotation.** If g = gcd(n, N) is over 1, OFDM symbol t of the group (from 0)
is rotated: what was for carrier c goes to carrier `(c + r) mod N`.

- b = t g / n (whole division), q = b / g (whole division), and
  `r = (order[b mod g] + g q) mod N`.
- `order` is 0 .. g-1 shuffled: for i = g-1 down to 1, swap `order[i]` with
  `order[x mod (i + 1)]`. Each x is the next output of splitmix64, whose state
  starts at `n << 32 | N << 16 | q`.

## 8. Sessions

[arq.md](arq.md) holds. What is FM's own:

**Connecting.** CONNECT is 20 bytes (arq.md §7: version, both callsigns, a
nonce, the cap and what the caller can do), zero-filled to the mode's payload.
The first try is in `n10-qpsk-r1/3` for a 500 Hz cap and in `qpsk-r1/5` for the
other two. Every retry is in `n10-qpsk-r1/5`. The answer comes in the mode the
CONNECT came in.

**Callsigns.** The caller's is in CONNECT. The called station's goes in an ID
frame right ahead of its first answer, on the same transmission and in the
same mode. Each station sends its ID again at least every 10 minutes and once
after the session (arq.md §7a). Anyone listening can read them: their mask
is 0.

**Recommended mode.** The number in §7's table, in the control word's 6 bits.

**Fallback modes.** When replies are lost, control goes in `n10-ack-4f` for a
500 Hz cap, else in `ack-4f`, then `n10-ack-4f`.

**Nods.** As arq.md §3b: the tones are HF's (16 tones, 25 Bd), made at 16000
samples a second.

**What a station can't require.** No bit of `req` means anything on FM: a
CONNECT with one set is refused.

**Longest burst.** A receiver drops a header that promises more than 16 s.

## 9. Ping

A level check with no session. One transmission is an identity burst, 50 ms of
silence and a test signal. The station that is called measures the signal and
answers in the same way, with what it measured.

**Identity burst.** A control frame like an ID, in `f55-qpsk-r21`, carrying
extension 21: the sender's callsign (8 bytes), the called station's (8), a
flags byte (bit 0: this is an answer), and in an answer the 21-byte report. A
station answers the same caller once in 10 s at most.

**Test signal.** Periods of 320 samples, made of tones at odd multiples of
50 Hz. The data file's `sounding` lists them by multiple.

1. 22 periods of all 47 tones, 12 dB under the reference level.
2. Six steps of 12 periods with the 22 tones inside `f55`, at +4, 0, -6, -12,
   -18 and 0 dB.

The first 2 periods of each part let the radio settle. The odd multiples that
carry no tone (`empty_odd_bins`) show the radio's distortion, and the even ones
its noise. The tones' phases don't matter to a receiver that measures power.

**Report.** 21 bytes, signed unless noted:

| Byte | What | Unit |
|---|---|---|
| 0, 1 | lowest and highest frequency that gets through (unsigned) | 50 Hz |
| 2, 3 | signal to noise in `f55`, and in the top third of WIDE | 0.5 dB |
| 4, 5 | slope of the signal to noise, and of the noise, across `f55` | 0.5 dB |
| 6-11 | signal to noise at each step | 0.5 dB |
| 12-17 | signal to noise and distortion at each step | 0.5 dB |
| 18, 19 | input level, average and peak | 0.5 dB under full scale |
| 20 | clipped samples (unsigned) | per thousand |

Bytes after the report are to be ignored.

## 10. Checking an implementation

`test_vectors` in the data file has eight bursts: the mode, the payloads' rule,
the CRC masks, the header word, the first 64 bits in the order of §7, the
SHA-256 of all of them (one byte a bit) and the burst's length in samples.

## 11. What may change

The profile is a draft until it has been tried between real radios. A change
another station couldn't read raises the protocol version, which changes every
header's CRC, or the session version, which CONNECT carries.
