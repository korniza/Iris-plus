# What is inside the modem

The techniques QRQ-Delta uses on the air, and the applications tried with it. The
figures are for the HF modem. The FM modem is built from the same parts.

## Modern Techniques

QRQ-Delta uses a number of advanced techniques, and all of them have been extensively tested and optimized through
simulated end-to-end QSOs to prove their value.

* **Orthogonal Frequency-Division Multiplexing**: OFDM with pilots for equalization and cyclic prefix for multipath resistance is hardly a new idea anymore, but it's incredibly reliable and widely used.
* **Crest-Factor Control**: The biggest problem with OFDM, especially for hams, is that combining multiple carriers increases "crest factor", or peak-to-average power ratio. Our equipment and our regulatory limits cap our peak envelope power (PEP), and a high PAPR means a low average power, which means less energy received, which means less bitrate (or less reliability). QRQ-Delta uses an advanced iterative clipper tuned to every single submode to give the best "PEP-fair" sensitivity. All of VARA HF's data modes have 9 dB PAPR, while QRQ-Delta's range from 0.14 dB to 8.38 dB, with 30% being above 4 dB. This translates directly into reliability.
* **Optimized Constellations**: Instead of square constellations, the 64-QAM and 256-QAM modes use constellations that are optimized for SNR through the clipper, giving them lower PAPR at their optimal decode points.
* **Active Constellation Extension**: 16-QAM doesn't benefit from the above tuning. Instead, 16-QAM modes work with the clipper to push distortion onto the 12 "outer" constellation points (which are free move away from the center without harming decode accuracy) and keep it off of the 4 "inner" points (which have neighbors on all sides and can't afford to move at all). This allows tighter clipping, and lower PAPR.
* **Long-block QC-LDPC codes**: Similar to the ones used in WiFi and 5G, these provide incredibly strong error recovery on the data frames with an affordable soft-decoding algorithm.
* **Polar codes**: Also found in 5G, these protect acknowledgments (and a few data submodes) with even higher redundancy.
* **Hybrid ARQ**: When noise and fading prevent a codeword from being decoded, the re-sent codeword carries different parity bits from what was sent the first time. The receiver can soft-combine the two copies of the data bits with the two different sets of parity bits, giving an even higher chance of recovery than with a simple resend.
* **Decision-Directed Channel Re-Estimation**: With enough CPU, every symbol can be an equalization pilot. Pulls a few dB out of thin air under fast QSB, improving usable transfer rates by 5 to 20 percent in some cases.
* **Transparent Compression**: Text takes up less airtime, automatically, with no cost to binary data.
* **Intelligent Rate Shifting**: The receiver feeds the current band conditions to a very small neural net model which was trained on thousands of simulated sessions spanning over a quarter million transmissions in varying conditions. The model is used to predict which mode has the best balance of speed and probability of being decoded.
* **Submode Zoo**: Many modems have a carefully crafted set of modulations, arranged in a "ladder" from slowest and most robust to fastest and most fragile, so that their rate-shifters can "climb the ladder" when conditions are good and go back down it when conditions are poor. QRQ-Delta has 79 submodes spanning four bandwidths, OFDM, single-carrier and FSK waveforms, and a gamut of parity levels. They don't fall into a "ladder", but each one is the best possible mode under _some_ set of conditions, whether that's high SNR, low SNR, fast fading, slow fading, or acknowledging packets as fast as possible. If it isn't somewhere on the Pareto frontier, it gets dropped.

## Applications Tested with QRQ-Delta

* [Ragtime](https://github.com/baitisj/ragtime) by AG7EW: a very nice chat client made for this modem, with broadcast and connected messaging, direct file-transfer, broadcast file-transfer with fill-ins (a la FLAMP), and experimental chat fill-ins.
* [PixelQSO](https://github.com/tcarwash/pixelqso) by AG7SU: Some people say FT8 is like stamp collecting. What if it was card collecting instead, and you got to make the art for your own cards?
* [Pat](https://github.com/la5nta/pat) by LA5NTA: The Pat Winlink client can send and receive email using QRQ-Delta if you configure it as VARA HF. There are (as of this writing) no RMS servers running QRQ-Delta, but P2P works fine.
* [VarAC](https://www.varac-hamradio.com/) by 4Z1AC: Has a few glitches, and is full of VARA-specific opinions about operating procedures and frequencies. Consider using Glissando instead. But if you configure it to avoid stepping on actual VARA users, it's possible to use all of VarAC's features with QRQ-Delta.

Honorable mention:

* [Glissando](https://github.com/baitisj/glissando) by AG7EW: a nifty (and cool-sounding) chat mode of its own, that works down to lower SNR than QRQ-Delta. The Glissando client was the original testing ground for what ended up becoming Ragtime.
