# QRQ-Delta UI guidelines

Status: **draft**. These are rules for the operator-facing text and screens of
qrq-delta-hf-gui (Qt Widgets, `native/gui/`), qrq-delta-hf-web (`native/web/`) and the
Android app (Qt Quick, `native/android-app/`). They describe how the front ends
*should* look and read. The last section lists where today's code doesn't match
yet. Those are follow-up changes, not part of adopting this document.

Sections 1, 2 and 5 are this fork's own: the original project asks for the
platform's plain widgets and no styling. The accessibility rules, the
vocabulary and the language rules come from it and still hold. On screen the
program is called QRQ-Delta, and QRQ-Delta HF in the HF build's titles
(`config::brand`, `config::NAME`). The original's name appears only as the
credit in About and in the names of HF's programs and files.

The user's guide (`docs/user-guide.md`) is the operator's reference, and its
glossary (section 13) is where terms are defined. This document sets
which word the screens use for each term, and how they say things.

## 1. Spirit

A modern instrument: calm surfaces, large type for what matters during a
contact, and one family of colours taken from the logo.

- **One look, three front ends.** The same palette, names and order on the
  desktop, the web and Android. Cards, rounded corners and the accent colour
  are fine. Gradients, shadows, animation and decoration that says nothing are
  not.
- **Words first.** An icon may stand beside a word, never in its place. The
  waterfall, the constellation and the mode ladder are the only pictures, and
  the logo in the header the only branding.
- **One screen to operate.** The main screen shows what the modem is doing.
  Settings and the monitor are one button or tab away, in the same window. An
  operator should never have to open a dialog during a contact.
- **The eye lands on the contact.** Who we are connected to is the largest text
  on the screen, then the throughput and the SNR. Everything else is smaller
  and quieter.
- **Dense, but readable.** Hams expect numbers. Show them, in a fixed place,
  with units. Don't hide them behind clicks. A picture may stand beside a
  number (the level meter, the mode ladder), never replace it.
- **Defaults that work.** A setting that most stations should leave alone says
  "(default)" next to its default value. Don't add settings to avoid a decision.
  Each setting is a question the operator has to understand.
- **Simple first, on FM.** Somebody who knows nothing of modems can send a file:
  the FM builds open on the Files page, with one button, one question at a time
  and text a third larger. The modem's own screens are one step away (Menu, or
  Settings on Android), and stay as dense as the rule above wants them.
- **Same modem, same screen.** All three front ends show the same information
  in the same order, with the same names. A front end may leave something out
  (the Android app has no packet monitor). It may not rename it or move it
  somewhere else. Layout differs where the platform requires it.

## 2. Platform conventions

Follow the host platform where it has a convention. Follow this document where
it doesn't, or where the platforms disagree and one answer serves all three.

### Everywhere

- **Sentence case** for every label, button, menu item, tab, heading and
  window title: "Test PTT", "Refresh devices", "Decode on a worker thread".
  Proper nouns, acronyms and callsigns keep their own case. macOS asks for title
  case on menus and buttons. We accept that deviation in exchange for one set of
  strings.
- **Ellipsis** (`…`, U+2026, not three dots) on a command that opens a window
  or asks for more input before it acts: "Settings…", "Sounding…". Not on
  commands that act at once ("Clear", "Abort"), not on toggles, and not on the
  header's pages and tabs ("Settings"). Also used
  for an action in progress: "Starting…", "Saving…".
- **Settings**, not Preferences or Options. That is what Windows, current macOS,
  GNOME and Android call it.
- **Light and dark.** Follow the system's choice by default. **Appearance**
  (Same as the system, Light, Dark) is first in the Main window group, and
  overrides it at once. Never hard-code a background
  colour on its own: a colour set for one mode needs its pair for the other,
  both meeting section 3's contrast rules. The waterfall, the constellation and
  the packet monitor stay dark in both, as test equipment and terminals do.

### Desktop (qrq-delta-hf-gui)

- A header with the logo, the pages **Modem**, **Monitor** and **Settings**
  (Ctrl+1, 2 and 3), and the BUSY and TX lamps, which stay in view on every
  page. Settings is a page, not a dialog: it keeps unsaved changes while the
  operator looks at another page, and closing the program asks about them.
- **File** (Settings…, Sounding… on HF, Exit or Quit) and **Help** (Open log
  folder, About) are behind the header's **Menu** button on Windows and Linux,
  and in the system's menu bar on macOS. Settings… is only in the macOS menu
  bar, where people look for it: the Menu button stands beside the Settings
  page's own button, and one command has one place in the header. Keep them
  short. Commands in a menu also have a button only if they are used during operation.
- Standard shortcuts from `QKeySequence` (Preferences, Quit), never literal key
  combinations. Every menu item and button label has a mnemonic (`&`) that is
  unique in its window.
- The exit command is **Exit** on Windows and **Quit** on macOS and Linux, as
  each platform names it.
- Dialogs and the Settings page use `QDialogButtonBox`, so the platform orders
  the buttons. Settings has Save and Cancel. It doesn't add Apply.
- Forms use `QFormLayout`. It aligns labels the platform's way and sets each
  label's buddy, which screen readers and mnemonics need.
- All styling is in `native/gui/theme.cpp`: Fusion, one palette and one style
  sheet. A widget elsewhere takes its colours from `theme::colors()`, and sets
  a style sheet of its own only for one of section 5's semantic colours. When the system asks for high contrast, the theme
  isn't applied and the system's style and colours are used.
- Restore window size and position where the user left them.
- FM: the **Files** page comes first, alone in the header until a page is
  chosen from Menu. The setup wizard takes the whole window.

### Web (qrq-delta-hf-web)

- Self-contained: no CDN, no web fonts, no external requests. The shack network
  may have no internet.
- Native HTML controls (`<button>`, `<select>`, `<input>`, `<fieldset>`,
  `<label for>`), not `<div>`s with click handlers. Use ARIA only where HTML has
  no element for the job (tabs, the waterfall speed menu). When you use it, use
  the whole pattern, including the keyboard behaviour (WAI-ARIA Authoring
  Practices).
- Works from 320 px wide (a phone held upright) to a desktop monitor without
  horizontal scrolling of the page. Tables and logs may scroll inside their own
  box.
- `prefers-color-scheme` for light and dark, unless the browser has a choice of
  its own saved (Appearance), and `prefers-reduced-motion` for
  anything that moves apart from the waterfall.
- System font stack. Colours only through the custom properties in `:root`. Size text in `rem` so the browser's text size setting
  applies.
- Ask before discarding unsaved settings (a tab change, a reload, Log out).
- FM: the **Files** tab first, the other tabs behind **Menu** until one is used.

### Android

- Material conventions as Qt Quick Controls' Material style provides them. Use
  Controls types, so that touch, focus and TalkBack keep working. Restyle one by
  replacing its `background` (`PlainButton.qml`), not with a `Rectangle` and a
  `MouseArea`. Colours come from `Colors.qml`.
- FM: **Files** and **Settings** are the tabs. The modem's screen is opened from
  Settings, **Modem screen**.
- Back behaves as Android users expect: closes a dialog or goes a step back, then leaves the app.
  While the modem runs, Back sends the app to the background, because the
  foreground service keeps the modem on the air.
- While the modem runs, the foreground-service notification is always shown.
  It says what the modem is doing in the same words as the main screen, and
  has a **Stop** action.
- Ask for a permission (microphone, USB, Bluetooth) at the moment it is needed,
  with a line saying why. If it is refused, say what no longer works and where
  to allow it.
- Draw edge to edge and inset from the system bars (`SafeArea`).
- Touch targets at least 48 dp square.
- Text follows Android's font size setting. Qt's Material style sizes its
  fonts in pixels and Qt doesn't apply the setting (Qt 6.11), so the app
  scales the window's font by `Configuration.fontScale` (`Tnc::fontScale`).
  Size other text as a share of the window's font, never in fixed pixels.
- **Share**, beside **Clear** above the log, opens Android's share sheet with
  the saved log as one text file. The files are always kept, at the default
  size, so there is no Log group in Settings. **Clear** empties the screen only.
- No tooltips. Anything a desktop tooltip says that the operator needs goes in
  a visible hint below the control.

## 3. Accessibility

The target is WCAG 2.2 level AA for the web UI, and its equivalent on desktop
and Android. Operators include people who are blind and operate by screen
reader, people with low vision or colour blindness, and people who can't use a
mouse. A modem that only sighted mouse users can run keeps them off the air.

### Colour

- **Never colour alone.** Every coloured state also has text or a shape:
  the BUSY and TX lamps carry their words, CLIP is a word, burst results are
  words, our own transmissions in the monitor are orange *and* marked `TX`,
  data sent again there is grey *and* labelled `resent`, and
  the red Audio counters also have numbers. A new indicator follows the same
  pattern.
- **Contrast**: 4.5:1 for text (3:1 for text 18 pt or 14 pt bold and larger),
  3:1 for the edges of controls, focus rings, lamps that are off, and the parts
  of a graphic that carry meaning. Check both light and dark. Dimming with
  `opacity` usually fails: use the platform's secondary text colour instead.
- The semantic colours in section 5 were chosen to be told apart with the common
  forms of colour blindness. A new one needs the same check.

### Keyboard

- Everything that can be done with a pointer can be done from the keyboard:
  the waterfall speed menu (context-menu key, Shift+F10), clearing CLIP, every
  button and setting.
- Tab order follows reading order: left to right, top to bottom.
- Focus is always visible. Don't remove the platform's focus ring. Restyle it
  only if the result still meets the 3:1 contrast rule.
- Escape closes menus and dialogs (Cancel). Enter activates the default button.

### Screen readers

- Every control has an accessible name, normally from its visible label:
  `QFormLayout` buddies on desktop, `<label for>` on the web, `Accessible.name`
  on any QML control whose label is a separate `Label`. A control without a
  visible label (an icon, the waterfall) gets one with `setAccessibleName`,
  `aria-label` or `Accessible.name`.
- The waterfall and the constellation are pictures. Give each an accessible
  name and description that say what they show. Everything an operator acts on
  from them (receive level, CLIP, mode) is also available as text.
- Announce changes that matter, politely and rarely: link state, BUSY on and
  off, TX on and off, the modem stopping, errors. Use `aria-live="polite"` on
  the web, `QAccessibleAnnouncementEvent` (Qt 6.8) on desktop and
  `Accessible.announce()` on Android. Don't announce every burst or every
  counter tick. A screen-reader user should be able to follow a contact
  without being interrupted every second.
- Let the operator choose how much is announced. Screen readers have no
  switch for one app's announcements, so the app needs its own: **Screen
  reader announcements**, with Off; Session and errors (the default); and
  Session, errors, BUSY and TX. BUSY and TX change every turn, so they are
  off by default.
- Put a lamp's state in its accessible name ("TX: on", "BUSY: off"), so a
  screen-reader user can check it at any time, whatever is announced.
- Tables have header cells (`<th>`, `QTableWidget` headers) so each cell is read
  with its column name.

### Size and layout

- Respect the system text size. Layouts reflow at 200% text size (web: 400%
  zoom at 1280 px wide) without clipping or overlapping text.
- Don't make anything blink or flash. The waterfall moves because it is a
  waterfall. It runs at the speed the operator chose, and 1 fps is offered.
- No time limits. A dialog or message stays until the operator dismisses it.

### Help text

- Tooltips (and the web's `title`) explain. They never carry anything the
  operator needs to operate: touch screens can't hover, keyboards often can't
  reach them, and screen readers announce them inconsistently. If a setting
  can't be understood from its label, its value and a visible hint, put the
  explanation in a visible hint and in the user's guide.
- The same setting's help says the same thing in every front end.

## 4. Vocabulary

Use one word for each thing, the same in every front end, window, log line and
release, and the same as the user's guide. Before adding a term, look here and
in the guide's glossary. A term that isn't in either needs an entry in the
glossary in the same change.

Renaming a term costs operators who learned the old one and makes old
screenshots, forum posts and videos wrong. Rename only to fix a real
conflict, change every front end and the guide together, and mention it in the
release notes.

### Things on the air

| Use | Meaning | Not |
|---|---|---|
| **burst** | One transmission by one station, key-down to key-up. | frame, packet, transmission (as a count) |
| **turn** | One station's burst in a session. | over |
| **codeword** | A block of data with its own error correction and checksum, the unit acknowledged and resent. | block, frame, FEC block |
| **mode** | One of the submodes, named as `w48-16qam-r3/4`. "Submode" only where it must be told apart from connected or broadcast operation. | gear, speed level, profile |
| **mode name** | Written exactly as the code names it, lower case, in monospace where the platform allows. Never capitalised, even at the start of a sentence: rephrase. | `W48-16QAM`, "16-QAM wide" |
| **`x8`** after a mode | The burst's codeword count. | |
| **session** | A connected-mode contact, connect to disconnect. | connection (that is the TCP link to an application), link, QSO, call |
| **call**, **connect**, **disconnect** | Starting a session, it being made, ending it normally. | dial, link up, hang up |
| **abort** | Ending a session at once, with no disconnect handshake. | cancel, kill, drop |
| **broadcast** | A transmission to anyone listening, without acknowledgment. | UI, unproto, datagram |
| **broadcast group**, **broadcast mode** | As in `docs/broadcast.md`. | channel, topic |
| **nod** | The short tone reply on the slowest modes. | blip, short ACK |
| **acknowledgment** (ACK in tight space) | A receiver's report of which codewords arrived. | ack (lower case) in prose, receipt |
| **resend** | A codeword sent again. | retransmit, retry, repeat |
| **sounding** | Every mode of the chosen bands sent one after another, for another station to record and analyze (`docs/sounding.md`). | test transmission, sweep, probe |
| **ID** | Automatic identification: an **ID frame** (QRQ-Delta) or a **CW ID** (Morse). | beacon, ident |
| **front** | The tone sequence ahead of a burst. Needs a glossary entry before more settings use it. | preamble (that's part of the front), sync |
| **gear shifter** | What chooses the mode for each burst. | rate adaptation, the model, the AI |
| **channel estimator** | What works out how the path changed each carrier of a burst. Its choices are **Off**, **Lite** and **Full**. | equalizer, neural mode, the AI |

### The station and its parts

| Use | Meaning | Not |
|---|---|---|
| **QRQ-Delta** | The program, on screen, in that spelling. **QRQ-Delta HF** in the HF build's titles. | Iris-plus (its name until January 2027), QRQ Delta, QRQDelta, QRQ |
| `qrq-delta-hf-gui`, `qrq-delta-hf-web`, `qrq-delta-hf-host` | The programs, only where the executable matters (in monospace). Otherwise **the GUI**, **the web UI**, **the Android app**. | |
| **modem** | The running QRQ-Delta engine: "Start the modem", "The modem stopped". | station (for the program), TNC (except in the Android app's name), engine, service |
| **station** | A radio station: "this station", "the other station". | node, peer (on screen) |
| **callsign** | One word. | call sign, call, MYCALL |
| **radio** | The transceiver. | rig (except in "rig control"), transceiver, TRX |
| **rig control** | Controlling the radio from the computer: CAT, or the Hamlib settings. | CAT control, radio control |
| **CAT**, **PTT**, **VOX**, **TCI**, **CM108** | As in the glossary. Spell out once in the guide, not on screen. | |
| **keying** | How the transmitter is switched on: the **PTT** settings group and its **Keyed by** setting. | |
| **None** (keying) | QRQ-Delta doesn't key the radio. Either the radio keys itself on the audio (VOX), or the application keys it from the PTT ON and PTT OFF it sees on the command port. Label it so that both readings fit: "None (VOX or the application)". Never "VOX" alone. | VOX (as the option), no PTT, off |
| **sound card** | The audio interface. Its **input** is from the radio and its **output** to the radio. Say so where it could be misread: "Input (from the radio)". | audio device, soundcard |
| **transmit level** | The level QRQ-Delta sends at, in dB below full scale. | output volume, TX gain, drive |
| **receive level** | The audio level QRQ-Delta hears, in dBFS. | input volume, RX gain |
| **application** | A program that uses QRQ-Delta over VARA or KISS (Winlink Express, Pat, Ragtime). | client, host, app (that is ours) |
| **connection** | An application's TCP connection to QRQ-Delta. | session, link |
| **command port**, **data port**, **KISS port**, **listen address** | As in the glossary. | |

### Files (FM)

| Use | Meaning | Not |
|---|---|---|
| **Files** | The page that sends and receives files. | transfers, file manager |
| **Send file…**, **Receive**, **Refuse** | What is done with a file. | upload, download (but the web page downloads a received file to the browser's computer), reject |
| **contact** | A saved station, on the Files page only. Elsewhere a contact is a session, as hams say it. | favourite, friend, address book |
| **cable** | In the setup wizard: the interface between the radio and the computer. In Greek: interface. | dongle, adapter |
| **received files** | Files from other stations. | inbox, downloads |

### On the screen

| Use | Meaning | Not |
|---|---|---|
| **waterfall** | The spectrum display. | spectrum, spectrogram |
| **mode ladder** | The row of bars that shows every mode of the session from slowest to fastest, with the one in use lit. | speedometer, speed bars, gauge |
| **level meter** | The receive level bar. | VU meter, S-meter |
| **CLIP** | The receive audio reached full scale. Always this word, in capitals. | OVL, OVER, clipping (as the indicator) |
| **constellation** | The plot of received symbols. | scatter plot, IQ plot |
| **BUSY** | QRQ-Delta hears a signal on the frequency. Amber lamp. | DCD, CHANNEL BUSY, carrier |
| **TX** | QRQ-Delta is transmitting. Red lamp. It lights whenever QRQ-Delta sends audio, whoever keys the radio, so it is right with keying set to None too. | PTT (as the lamp), ON AIR, keyed |
| **burst log** | The table of bursts: Time, From, Mode, SNR (dB), Result. | activity, history, bursts |
| **log** | The program's own message log. | activity, console, debug output |
| **monitor** | The decoded dump of every burst heard and sent. It is the **Monitor** page (or tab), and its on/off control is **Monitor packets**. **Follow other stations' sessions**, beside Payloads in the monitor, also searches for bursts sent without a front. | packets, packet log, sniffer |
| **Audio counters** | Overflows, dropped, backlog, late, underruns, decode dropped. | audio trouble, audio errors |
| **dial** | The radio's frequency, from rig control or TCI. | frequency, VFO, QRG |
| **status bar** | The line with the callsign, ports and audio devices. | |

### Values

- **Link states**: Listening, Not listening, Connecting to W1AW, Connected to
  W1AW, Disconnecting from W1AW, Stopped. The bandwidth limit goes in the
  smaller line below (500 Hz, or NARROW and WIDE on FM). Use the same words in the
  GUI, the web UI, the Android status line and its notification.
- **Burst results**: OK, Incomplete data (5/8), Another session, Undecoded,
  Lost. Same words, same order, everywhere. The sender is **From** (a column,
  or "from W1AW" in the Android app's line).
- **SNR** is always the displayed (PEP) scale: peak signal power against the
  noise in 2500 Hz (see AGENTS.md section 11). A number on another scale must
  not appear next to it unlabelled.
- **Units**: SI, a space before the unit (500 Hz, 12 s, 2.4 kB, -18 dB). Bytes
  are B and kB (1000 bytes). Rates are bps, and kbps from 1000 up. The dial is in MHz with four
  decimals (14.1030 MHz). Levels are dB, or dBFS where full scale is meant.
  Use a real minus sign (−) where the platform's font has one, and tabular figures
  in columns.
- **Times** in the burst log and monitor are local, 24-hour, `HH:MM:SS`.
- A missing value is shown as a dash (`-`), never as blank, `0`, `null` or
  `undefined`.

## 5. Look

### Semantic colours

Colours that mean something. Define them once per front end (a constant in C++,
a CSS custom property, a QML singleton) and use the same values in all three.
Nothing else on the screen may use them.

| Name | Meaning | On dark | On light |
|---|---|---|---|
| busy | The BUSY lamp, levels near the top, unsaved settings, a failed codeword's symbols on the constellation | `#e6a01e` | `#e6a01e` |
| busy text | Amber as text or an outline ("Incomplete data", an unsaved setting) | `#e6a01e` | `#8f5f00` |
| tx | The TX lamp, CLIP | `#f03c3c` | `#f03c3c` |
| own | Our own transmissions in the monitor | `#f0a040` | `#9a5200` |
| resent | Session data sent again, in the monitor (always black) | `#8c8c8c` | - |
| error | Errors, Audio counters above zero | `#ff7a7a` | `#c03030` |
| good | Level in range | `#3cb44b` | `#2e7d32` |

Own, resent and error are text colours: they reach 4.5:1 on their own side. The
BUSY amber is too faint as text on a light background (2.2:1), hence busy
text. Text on an error-coloured badge is black on dark and white on light.

A lit lamp has black text on its colour in both modes. A lamp that is off
uses the platform's secondary text colour for its text and border, and meets
3:1 contrast.

### Surfaces and text

The rest of the palette, from the logo's violet. The same names are used in
`theme.hpp`, `index.html` and `Colors.qml`.

| Name | Used for | Dark | Light |
|---|---|---|---|
| bg | The window or page | `#120f26` | `#f3f1fa` |
| panel | Cards, the header, fields | `#1b1736` | `#ffffff` |
| raised | The chosen page or tab, hovered buttons | `#2a2452` | `#e9e4fa` |
| line | Edges of cards, which carry no meaning | `#332c5c` | `#d9d3ec` |
| edge | Edges of controls, lamps that are off (3:1) | `#8a82b4` | `#7a729c` |
| text | Text | `#f0edfb` | `#1d1838` |
| dim | Labels, hints (4.5:1 on all three surfaces) | `#aba4d0` | `#5f5884` |
| accent | Links, the chosen page's icon, focus rings | `#a78bfa` | `#6544d0` |
| primary | The main button, under white text | `#7150dc` | `#6544d0` |
| now | The mode in use on the mode ladder | `#fbbf24` | `#fbbf24`, edged `#8f5f00` |

One button on a screen at most is primary (Save, Start). Abort is an ordinary
button, and Stop too.

### The plots

The waterfall, the constellation and the monitor are on `#0b0b20` in both modes.

- **Waterfall, received**: night, indigo, violet, lavender, cream.
  **Our own transmissions**: wine, red, orange, cream. Both ramps rise in
  lightness all the way, so a stronger signal looks stronger without the hue,
  and the two differ in more than red against green. The stops are in
  `native/app/spectrum.cpp` and, the same, in `index.html`.
- **Constellation**: periwinkle dots, amber where the codeword failed, and white
  crosses where the points should be.

### Layout

The main screen is the same top to bottom in every front end. Leave out what a
platform doesn't have, but don't reorder:

1. Header: the logo and name, the pages or tabs, BUSY and TX.
2. Waterfall, the level meter and CLIP, and the constellation beside it where
   there is room.
3. The contact: Link with Abort (Android: Start or Stop), then Received, Sent
   and SNR, then Mode with the mode ladder.
4. Burst log, newest first.
5. Footer: the callsign, ports and audio devices, Dial, the Audio counters.

The monitor and the settings are pages of their own. Where a wide screen has the
contact beside the waterfall, reading order and tab order still follow this list.
The Android app leaves out the constellation, the throughput and the mode
ladder; its footer is the notification and the line under the link state.

Settings are grouped and ordered the same way in every front end, in four
parts from the air inward. Station: the Station group (who you are, and what
the radio is given). Radio: Audio, Rig control, PTT, Transmit. Modem: Session
and Decoding (everything that trades speed, reach and CPU). Computer: Main
window (the Android app: Modem screen), Ports, Recording, Log, Web UI password.
The desktop shows the parts as tabs down the side; a front end with room for one page may run
them together in that order. A setting that applies only to one front end goes
at the end of the group it belongs to, never in a group of its own.

Within a group, put the common settings first, and settings that depend on
another setting right after it. Hide fields that don't apply to the current
choice (a PTT port with keying set to None). Don't just disable them.

### Text

- Monospace only for mode names, logs, the monitor, hex dumps, file paths and
  command-line flags. Everything else uses the system font.
- No bold for emphasis in running text. Bold is for headings, the link state,
  the large values, buttons and lamps.
- Three sizes: the link state, the large values, and everything else. Sizes
  follow the system's text size.
- Capitals only for lamp words and acronyms. Never for emphasis.

## 6. Language

Write for an operator at the radio, not for a developer. They know ham radio.
They don't know QRQ-Delta's internals.

### Labels and buttons

- A **button** says what it does, as a verb: "Test PTT", "Refresh devices",
  "Save", "Grant access". Not "OK" unless it closes a dialog, and never "Submit"
  or "Go".
- A **label** names what follows it, as a noun phrase, without a colon on Android
  and on the web. On desktop, `QFormLayout` adds the platform's colon. Labels
  of value pairs in a grid ("Link:", "Mode:") keep the colon on every platform.
- A **checkbox** or **switch** says what is true when it is on, positively:
  "Monitor packets", "Accept connections from the network". Not "Disable …",
  and never a double negative.
- An **option** in a list is short and parallel with its neighbours. A brief
  explanation goes in parentheses after it: "VOX (the radio keys on the audio)".
- Units go in the control's suffix (`setSuffix`, a `<span>` after the input) or
  the column header "SNR (dB)", not in every cell.

### Sentences

- Short, active, present tense. One idea per sentence.
- Say what happened, then what to do: "Microphone access was denied. Allow it
  in Android's settings for this app." "The two passwords don't match."
- Name the thing in the operator's terms, not the code's: "The radio didn't
  answer on COM5" rather than "rig_open: -5 (IO error)". Put the technical
  detail in the log, and point to it if it is needed: "(see the log)".
- Contractions are fine (don't, isn't). "Please", "sorry", "oops", exclamation
  marks and humour are not.
- Don't blame the operator, and don't overstate: "Nothing plugged in" rather than
  "You must connect a device!".
- A warning says what will happen and offers a way to avoid it: "These changes
  restart the modem: the session will end and applications will be
  disconnected."
- Write numbers as digits. Write out "per", not `/`, in prose.
- Don't use internal enum names, flag names or Python/C++ identifiers on screen.
  The exception is a command-line flag the operator typed: "Audio is
  `--audio-io jack` for this run."

### Translation readiness

The screens are in English first, and in the languages of `native/languages/`
([translation.md](translation.md)). English is the default; the operator
chooses at the first start or in Settings:

- Every operator-visible string goes through `tr()` (C++) or `qsTr()` (QML).
  Code that is neither uses `app::text()`, the web page `T()`.
- After a change of texts run `tools/languages.py update` and fill in Greek.
- In Greek, keep the technical terms operators use (modem, squelch, PTT, TX,
  LED, interface, burst). Don't explain them away.
- A name or a callsign can't be declined: put it after a colon.
- Build sentences from whole templates with placeholders (`tr("Connected to
  %1")`), never by joining fragments with `+`. Use `%n` for plurals.
- Don't put text in images.

## 7. Making a change

For any change to operator-visible text or layout:

1. Look up each term in section 4 and the guide's glossary. Add what's missing.
2. Make the change in every front end that has the feature, in the same PR. If
   one can't have it, say why in the PR.
3. Update the user's guide (AGENTS.md section 14), and its screenshots if the
   change shows in one.
4. Check light and dark mode (`QRQDELTA_GUI_THEME=light` or `dark` forces one on
   the desktop), keyboard-only operation, and a screen reader
   (Orca or NVDA on desktop, VoiceOver or NVDA with a browser, TalkBack on
   Android) for anything you added that a screen reader would reach.
5. Check 200% text size on the page or screen you touched.
6. In the PR, list any term you added or renamed.

`native/gui/test_gui.cpp` finds widgets by object name. Labels can change
without breaking it, but keep the object names.

## 8. Where the code differs today

Known differences from the rules above, as found when this draft was written.
Each is a candidate follow-up change. None is fixed by this document.

Language and translation:

- Log lines, and the reasons the core gives for a failure, are in English only.
- Mixed casing in a few labels and options. Check each one against section 6
  as you touch it.
