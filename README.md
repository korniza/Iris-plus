<img src="native/packaging/icons/qrq-delta-128.png" width="96" alt="">

# QRQ-Delta

QRQ-Delta is a data modem for VHF/UHF FM: connected sessions, file transfer, chat and broadcast over an ordinary analog FM channel, for any station. Base, mobile or handheld, run from a PC, a Raspberry Pi or an Android phone.

QRQ-Delta is created and maintained by **SY1EKQ**. It is a fork of [Data2G](https://github.com/arodland/Data2G), the HF data modem by Andrew Rodland, KC2G, whose modem and protocol it is built on. QRQ-Delta turns the FM side into programs you can install, makes different kinds of FM stations work together, and is where features of its own will be added.

## Why choose QRQ-Delta

- **Much faster than 1200-baud packet and DMR data.** About 9 kbps between two handhelds in simulation, where 1200-baud packet [carries about 0.5 to 1.1 kbps](https://cloud.xlxbra.net/direwolf/direwolf_git_v1.6/doc/Why-is-9600-only-twice-as-fast-as-1200.pdf) and DMR packet data about 1 kbps by our calculation.
- **In the same speed class as a licensed VARA FM, for free.** VARA FM was [measured by others over an audio cable](https://github.com/cgrant417/modem73fm#readme) at 9.5 kbps narrow and 16 kbps wide. Our simulated figures are about 9 and 18 kbps. There is no licence key, and no speed is held back.
- **It works with the radio you have.** Any analog FM radio with an audio interface will do. A 9600 port gives the highest speed, but a handheld's microphone input is enough.
- **It runs on what you have.** Windows, Linux, Raspberry Pi and Android.
- **It is open.** You can read the code, study the protocol, watch every packet in the monitor, and change what you don't like.
- **Your applications can use it.** Programs written for VARA's TNC or for KISS can connect to it, and broadcast groups let one station reach many at once.

**Choose something else if** you need to talk to stations that run VARA FM or packet, because both ends of a link must run QRQ-Delta, or if you need a modem already proven on the air (see [Status](#status)).

## What QRQ-Delta adds

- **Mixed stations work together.** Stations on a 9600/data port use the full WIDE bandwidth between them. A station that transmits through a microphone input stays NARROW by itself, whatever the application asks for, because that is what a microphone input carries.
- **Send a file with one button.** Pick the file, pick the station, and see how long it will take. No other program is needed.
- **Your language.** The screens are in English or Greek, and [anyone can add a language](docs/translation.md) without programming.
- **FM programs, ready to download**, for Windows, Linux, Raspberry Pi and Android.
- **Station profiles** for a 9600 port, a microphone input, a handheld and Bluetooth, in [profiles](profiles).

## Sending a file

<img src="docs/user-guide-img/files.png" width="820" alt="The Files page on a computer, and the same screens on an Android phone">

The first start asks four questions: your language, your callsign, your radio, and a test. It finds the radio's USB interface and sets the sound card and the PTT port. Then there is one button, **Send file…**.

- A station appears in the list when your radio hears it. Save it as a contact and its files arrive without a question. Anyone else's file waits for your answer.
- A photo is made smaller before it is sent, if you like: minutes instead of an hour.
- If the contact is lost, the next try goes on from where it stopped.

It is the same on Windows, Linux, the web page and Android. Anyone on the frequency can receive what is sent, as with everything in amateur radio. How it works: [docs/files.md](docs/files.md).

## Speeds

Net throughput in simulation, with a strong signal, fixed stations and a 25 kHz channel:

| Link | Bandwidth | Speed |
|---|---|---|
| Base to base, both on a 9600 port | WIDE | about 18 kbps |
| Handheld to a base on a 9600 port | NARROW | about 9.5 kbps |
| Handheld to handheld | NARROW | about 9 kbps |

Weak signals and moving stations are slower.

## How much noise it stands

Also simulation, not measured on the air. The signal is the carrier over the noise in a 15 kHz receiver, and the speeds are what a file transfer gets over two minutes, connecting included:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/fm-noise-study/speed-dark.svg">
  <img src="docs/fm-noise-study/speed-light.svg" alt="Simulated speed against signal over noise for a 9600 port, a microphone input and a microphone station driving in town. The table below has the numbers.">
</picture>

| Signal over noise | Microphone input, NARROW | 9600 port, WIDE | NARROW, driving in town |
|---|---|---|---|
| 30 dB | 10.5 kbps | 20.9 kbps | 4.5 kbps |
| 20 dB | 9.5 kbps | 17.6 kbps | 2.2 kbps |
| 15 dB | 7.4 kbps | 13.4 kbps | 1.3 kbps |
| 10 dB | 6.1 kbps | 8.4 kbps | 0.5 kbps |
| 4 dB | 1.2 kbps | 1.7 kbps | 0.1 kbps |
| 0 dB | 0.24 kbps | 0.42 kbps | under 0.05 kbps |
| -2 dB | 0.09 kbps | 0.10 kbps | not simulated |
| -4 dB | connects, but carries almost nothing | connects, but carries almost nothing | not simulated |
| -6 dB | no connection | no connection | not simulated |

- **A fixed link carries data down to about -2 dB**, roughly 7 dB below the level where the same simulated receiver gives 12 dB SINAD, the usual measure of an FM radio's sensitivity.
- **If the signal drops in the middle of a session**, the modem slows down and carries on. When it hears nothing for 90 seconds, it closes the connection. In every run, the data that arrived was correct.
- **Keep the squelch open.** A closed squelch mutes weak signals that the modem could still decode.

The [noise study](docs/fm-noise-study.md), written as a paper ([PDF](docs/fm-noise-study/fm-noise-study.pdf)), has every level, 12.5 kHz channels, and what the simulation leaves out.

## Without a cable, over Bluetooth

A radio with Bluetooth audio, such as the AnyTone D878UVII, can be used with no cable or interface: a Linux computer or a Raspberry Pi acts as its headset, with audio and PTT. Simulated, with both stations on Bluetooth, a strong signal carries 9.2 kbps with the better headset codec (mSBC) and 7.5 kbps with the basic one (CVSD), against 10.5 kbps over a cable:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/fm-bluetooth/speed-dark.svg">
  <img src="docs/fm-bluetooth/speed-light.svg" alt="Simulated speed against signal over noise, over a cable and over Bluetooth with each codec: 10.5, 9.2 and 7.5 kbps at 30 dB, and about the same 1.6 to 1.7 kbps at 5 dB.">
</picture>

It has been tested with a software radio, not with a real one yet. [How to set it up, and the numbers](docs/fm-bluetooth.md).

## Status

QRQ-Delta is experimental. The FM profile has run in simulation and over cross-connected audio, but these figures have not been measured on the air yet. The on-air format may still change, so keep both stations on the same build.

It is free software provided without warranty. Use your judgment before making it a part of any critical or life-safety application.

## Getting started

You need an analog FM radio and an audio interface with PTT, such as a Digirig, or [Bluetooth](docs/fm-bluetooth.md). A radio's built-in packet TNC mode is a different, slower modem and is not used.

- **Windows, Linux, Raspberry Pi and Android:** open the latest [FM build](../../actions/workflows/fm-build.yml) and download from the bottom of its page. You need to be signed in to GitHub. Linux needs Ubuntu 24.04, Debian 13 or later; a Raspberry Pi 4 or 5 needs 64-bit Raspberry Pi OS based on Debian 13 or later.
- **Both stations need QRQ-Delta.** It does not talk to the HF modem it came from.
- **At the first start** QRQ-Delta asks for what it needs. You can do it again from Menu, **Set up the radio…**
- **Radio settings** are in the [quick start (in Greek)](docs/fm-quickstart-el.md).

The [User's Guide](docs/user-guide.md) covers the windows, settings and applications. It is written for HF, and most of it applies here too.

## Versatile

QRQ-Delta has a VARA-compatible TNC for connected mode (Winlink, BBS), and a KISS TNC for applications like APRS. But there is also an extended non-connected mode where apps can send frames to designated "broadcast groups", with full control over the mode they're using, and subscribe to those groups on KISS ports. This lets you build chat or other sorts of interesting apps on top of it without having to stick to the in-order guaranteed-delivery ARQ model.

There is also an experimental option to detect connected-mode AX.25 over KISS and enable automatic rate shifting using metadata injected into the burst headers, so that you can go much faster than the default robust KISS mode, under good conditions.

## Monitorable

The spec is open, and QRQ-Delta comes with a built-in monitor mode that shows all decoded packets, with session reconstruction, and sender and receiver callsigns if you've heard the CONNECT or ID bursts. In the GUI, monitoring is a switch that runs whether or not the Monitor page is showing, and it includes your own transmissions (in their own color), so both sides of your sessions are followed.

## Under the hood

OFDM with crest-factor control, optimized constellations, long-block LDPC and polar codes, hybrid ARQ with soft combining, decision-directed channel re-estimation, transparent compression and receiver-driven rate shifting.

## Developing

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains the code and how to build and test it. Report problems in this repository.

## License

[Artistic License 2.0](LICENSE), with an [additional permission](LICENSE_exception). It incorporates features from [Ion](https://github.com/jesseforkum/ion-hf) by N0JLF, distributed under the [Apache License, v2.0](LICENSE_ion).
