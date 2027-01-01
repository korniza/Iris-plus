# Iris-plus

Iris-plus is a data modem for VHF/UHF FM: connected sessions, file transfer, chat and broadcast over an ordinary analog FM channel, for any station. Base, mobile or handheld, run from a PC, a Raspberry Pi or an Android phone.

It is a fork of [Data2G](https://github.com/arodland/Data2G), the open-source HF data modem by Andrew Rodland, KC2G. The modem, its error correction and its protocol are Data2G's work. Data2G's releases are for HF; Iris-plus builds its FM profile into programs you can install, makes different kinds of FM stations work together, and is where features of its own will be added.

## What Iris-plus adds

- **Mixed stations work together.** Stations on a 9600/data port use the full WIDE bandwidth between them. A station that transmits through a microphone input stays NARROW by itself, whatever the application asks for, because that is what a microphone input carries.
- **FM programs, ready to download**, for Windows, Linux, Raspberry Pi and Android.
- **Station profiles** for a 9600 port, a microphone input and a handheld, in [profiles](profiles).

## Speeds

Net throughput in simulation, with a strong signal, fixed stations and a 25 kHz channel:

| Link | Bandwidth | Speed |
|---|---|---|
| Base to base, both on a 9600 port | WIDE | about 18 kbps |
| Handheld to a base on a 9600 port | NARROW | about 9.5 kbps |
| Handheld to handheld | NARROW | about 9 kbps |

Weak signals and moving stations are slower.

## Status

Iris-plus is experimental. The FM profile has run in simulation and over cross-connected audio, but these figures have not been measured on the air yet. Data2G's own FM format is unreleased and may still change, so keep both stations on the same build.

It is free software provided without warranty. Use your judgment before making it a part of any critical or life-safety application.

## Getting started

You need an analog FM radio and an audio interface with PTT, such as a Digirig. A radio's built-in packet TNC mode is a different, slower modem and is not used.

- **Windows, Linux, Raspberry Pi and Android:** open the latest [FM build](../../actions/workflows/fm-build.yml) and download from the bottom of its page. You need to be signed in to GitHub. Linux needs Ubuntu 24.04, Debian 13 or later; a Raspberry Pi 4 or 5 needs 64-bit Raspberry Pi OS based on Debian 13 or later.
- **Both stations need an FM build.** It does not talk to Data2G's HF version.
- **Radio settings and the first test** are in the [quick start (in Greek)](docs/fm-quickstart-el.md).

Data2G's [User's Guide](docs/user-guide.md) covers the windows, settings and applications. It is written for HF, and most of it applies here too.

## Versatile

Iris-plus keeps all of Data2G's interfaces. It has a VARA-compatible TNC for connected mode (Winlink, BBS), and a KISS TNC for applications like APRS. But there is also an extended non-connected mode where apps can send frames to designated "broadcast groups", with full control over the mode they're using, and subscribe to those groups on KISS ports. This lets you build chat or other sorts of interesting apps on top of Data2G without having to stick to the in-order guaranteed-delivery ARQ model.

There is also an experimental option to detect connected-mode AX.25 over KISS and enable automatic rate shifting using metadata injected into the burst headers, so that you can go much faster than the default robust KISS mode, under good conditions.

## Monitorable

The spec is open, and Iris-plus comes with a built-in monitor mode that shows all decoded packets, with session reconstruction, and sender and receiver callsigns if you've heard the CONNECT or ID bursts. In the GUI, monitoring is a switch that runs whether or not the monitor window is open, and it includes your own transmissions (in their own color), so both sides of your sessions are followed.

## Under the hood

These come from Data2G: OFDM with crest-factor control, optimized constellations, long-block LDPC and polar codes, hybrid ARQ with soft combining, decision-directed channel re-estimation, transparent compression and receiver-driven rate shifting. [Data2G's README](README.data2g.md) explains each one, and lists the applications tested with it.

## Developing

```
uv sync --extra dev
DATA2G_PROFILE=fm uv run pytest tests -q       # the Python reference
DATA2G_PROFILE=fm tools/build_native.sh --test # build native/, then ctest and pytest --native
```

Start with [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). The source keeps Data2G's names (`data2g/`, `DATA2G_*`), so that its improvements can be merged. Report Iris-plus problems here, not to Data2G.

## License

Same as Data2G: [Artistic License 2.0](LICENSE), with an [additional permission](LICENSE_exception). Data2G incorporates features from [Ion](https://github.com/jesseforkum/ion-hf) by N0JLF, distributed under the [Apache License, v2.0](LICENSE_ion).
