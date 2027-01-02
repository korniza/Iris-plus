# QRQ-Delta over a radio's Bluetooth

A radio with Bluetooth audio, such as the AnyTone D878UVII, can run QRQ-Delta
with no cable and no interface. `tools/bluetooth_radio.py` makes a Linux
computer or a Raspberry Pi the radio's headset: audio both ways, and PTT.

**Not tried on a real radio yet.** It has been tested against a software radio,
including two QRQ-Delta hosts that exchanged 20 kB through it. What a real
radio may do differently is listed under "Not known yet".

## What it costs

Simulated, whole file transfers over two minutes, connecting included, a
microphone-path station at each end, both on Bluetooth, fixed, 440 MHz, 25 kHz
channel. Mean of seeds 0-3, net bps, and the share of the cable's on the same
seeds.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="fm-bluetooth/speed-dark.svg">
  <img src="fm-bluetooth/speed-light.svg" alt="Simulated speed against signal over noise, over a cable and over Bluetooth with each codec. The table below has the numbers.">
</picture>

| Signal over noise | Cable | mSBC | CVSD | CVSD at the sender only | CVSD, 1% packets lost | CVSD, 12 dB too loud |
|---|---|---|---|---|---|---|
| 30 dB | 10544 | 9214 (87%) | 7514 (71%) | 8270 (78%) | 4203 (40%) | 2805 (27%) |
| 20 dB | 9528 | 8143 (85%) | 7582 (80%) | 7578 (80%) | 4284 (45%) | 2805 (29%) |
| 15 dB | 7382 | 7582 (103%) | 6953 (94%) | 7556 (102%) | 4369 (59%) | 2805 (38%) |
| 10 dB | 6069 | 5776 (95%) | 4981 (82%) | 5738 (95%) | 3952 (65%) | 2805 (46%) |
| 5 dB | 1726 | 1594 (92%) | 1632 (95%) | 1619 (94%) | 1577 (91%) | 1649 (96%) |

- **mSBC** is the better of the two headset codecs (16 kHz). Radio and computer
  agree on one when they connect; the program's log says which.
- **CVSD** is the one every headset link has (8 kHz). It adds noise of its own,
  about 23 dB under the modem's signal, so a strong signal gains nothing past
  about 7.5 kbps.
- **Level matters more than the codec.** CVSD with the audio 12 dB too loud
  (-14 dBFS rms) gives 2.8 kbps however good the signal is.
- **So does a clean Bluetooth link.** With 1% of its packets lost, CVSD gives
  about 4.3 kbps. Keep the radio within a metre or two of the computer.
- **Driving in town**, fading sets the speed and single sessions differ several
  times over, so six of them only show that Bluetooth is no disaster there. The
  order within a row is chance.

  (40 km/h, mean of seeds 0-5, net bps)

  | Signal over noise | Cable | mSBC | CVSD |
  |---|---|---|---|
  | 30 dB | 4550 | 4632 | 4088 |
  | 20 dB | 2357 | 2043 | 1669 |
  | 10 dB | 419 | 581 | 762 |

The runs also have a seventh case, `usb-pwm`: the D878's programming cable
carrying the audio, which community firmware (not AnyTone's) makes possible. It
lost nothing in this simulation, which leaves out the radio's analog filters.
QRQ-Delta has no support for it.

The simulation adds 0.15 s each way for the headset link, a figure for
headsets in general and not measured on this radio. It leaves out the radio's
own Bluetooth audio processing. `scripts/fm_bluetooth_study.py` runs it, with
the codecs in `scripts/bluetooth_audio.py`; the runs are in
[fm-bluetooth/level.csv](fm-bluetooth/level.csv).

## What you need

- A radio that works with a Bluetooth headset. On the D878UVII the menu has a
  Bluetooth item; a D878UV without the Bluetooth board has none.
- A computer with Linux and Bluetooth. On a Raspberry Pi the built-in Bluetooth
  sends headset audio to its own pins until it is told otherwise
  ([how](https://github.com/arkq/bluez-alsa/wiki/Using-BlueALSA-with-HFP-and-HSP-Devices)),
  so a USB Bluetooth dongle is simpler.
- QRQ-Delta itself can run on the same computer, or on another one (Windows
  too) on your network.

Windows alone cannot be the headset with this program, and neither can a phone.

## Setting up

1. Install what the program uses:

   ```
   sudo apt install bluez python3-numpy python3-dbus python3-gi libsbc1
   ```

2. Let the radio see a headset. In `/etc/bluetooth/main.conf`, under
   `[General]`, put `Class = 0x240404`, then `sudo systemctl restart bluetooth`.
3. On a desktop system, PipeWire is already a headset and has to stop. Make
   `~/.config/wireplumber/wireplumber.conf.d/50-qrq-delta.conf` with

   ```
   monitor.bluez.properties = { bluez5.hfphsp-backend = "none" }
   ```

   then `systemctl --user restart wireplumber`. Delete the file to undo it.
   Raspberry Pi OS Lite has no PipeWire.
4. Get `bluetooth_radio.py` from [tools](../tools/bluetooth_radio.py) and start
   it. Leave it running:

   ```
   /usr/bin/python3 bluetooth_radio.py -v
   ```

5. Pair. On the computer, in another terminal, `bluetoothctl`, then
   `agent NoInputNoOutput`, `default-agent`, `pairable on`, `discoverable on`.
   On the radio: Bluetooth on, then seek, and choose the computer. Back in
   `bluetoothctl`, `trust` and the radio's address.
6. The log should say "the radio accepted this computer as its headset",
   and "audio link up" with the codec. If the radio does not connect by
   itself, start the program with `--device` and the radio's address.

## PTT

Headset buttons key these radios, but not every button on every firmware.
Connect a dummy load or choose the lowest power and a free frequency, and try
the methods in this order, watching the transmit light:

```
/usr/bin/python3 bluetooth_radio.py -v --ptt-test --ptt redial
```

It transmits a tone for 2 seconds and stops. Be ready to switch the radio off.

| `--ptt` | What it sends |
|---|---|
| `redial` (default) | the headset's double tap to key, single tap to release |
| `answer` | the answer button, then the hang-up button |
| `vox` | nothing: the radio's own VOX keys on the audio |
| `button` | the same single press both ways. Try it last: if the radio misses the first press, the second one keys it |

The PTT is released when QRQ-Delta disconnects or stops, and after 30 seconds
in any case. If Bluetooth itself drops while transmitting, the program cannot
reach the radio: set the radio's own transmit time-out (TOT) to 30 seconds.

## QRQ-Delta's side

Start it with the Bluetooth profile, and the chosen `--ptt` on the other program:

```
./qrq-delta --config profiles/bluetooth.conf
```

Or in the settings: Radio interface **TCI**, server `localhost:50001`, sample
rate 48000, TX audio path **Mic**, PTT on delay 750 ms.

If QRQ-Delta runs on another computer, start the Bluetooth program with
`--listen 0.0.0.0` and give QRQ-Delta that computer's address as the server.
Anyone on your network can then key the radio, so do this at home only.

## Levels

- **Receive**: turn down the radio's Bluetooth speaker gain until the program
  stops warning that the audio is loud.
- **Transmit**: the program already keeps the audio low enough for the codec.
  Set the radio's Bluetooth microphone gain with a `PING` to the other station
  until the answer says `level OK`. `--tx-level-db` changes the level sent.
- Radio: analog FM, 25 kHz, squelch open, noise reduction and compander off.

## Not known yet

- Which codec the D878's Bluetooth board uses.
- Which `--ptt` method it takes.
- Its real delay, and whether its audio path adds noise reduction or automatic
  gain. The program asks the radio to turn its noise reduction off.

`-v` logs every command both ways; that log answers the first three.
