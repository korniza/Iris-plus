<img src="native/packaging/icons/qrq-delta-128.png" width="96" alt="">

# QRQ-Delta

QRQ-Delta is a data modem for VHF/UHF FM: connected sessions, file transfer, chat and broadcast over an ordinary analog FM channel, for any station. Base, mobile or handheld, run from a PC, a Raspberry Pi or an Android phone.

QRQ-Delta is created and maintained by **SY1EKQ**. It is a fork of [Data2G](https://github.com/arodland/Data2G), the HF data modem by Andrew Rodland, KC2G, whose modem and protocol it is built on. QRQ-Delta turns the FM side into programs you can install, makes different kinds of FM stations work together, and is where features of its own will be added.

## What QRQ-Delta adds

- **Mixed stations work together.** Stations on a 9600/data port use the full WIDE bandwidth between them. A station that transmits through a microphone input stays NARROW by itself, whatever the application asks for, because that is what a microphone input carries.
- **Send a file with one button.** Pick the file, pick the station, and see how long it will take. No other program is needed.
- **Your language.** The screens are in English or Greek, and [anyone can add a language](docs/translation.md) without programming.
- **FM programs, ready to download**, for Windows, Linux, Raspberry Pi and Android.
- **Station profiles** for a 9600 port, a microphone input and a handheld, in [profiles](profiles).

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

## Status

QRQ-Delta is experimental. The FM profile has run in simulation and over cross-connected audio, but these figures have not been measured on the air yet. The on-air format may still change, so keep both stations on the same build.

It is free software provided without warranty. Use your judgment before making it a part of any critical or life-safety application.

## Getting started

You need an analog FM radio and an audio interface with PTT, such as a Digirig. A radio's built-in packet TNC mode is a different, slower modem and is not used.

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
