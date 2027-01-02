# Sending files

Spec. How QRQ-Delta sends a file from one station to another by itself, with
no other program on either side: what goes over the session, what each station
does with it, and what the screens show. FM builds only. Both stations need
QRQ-Delta with files turned on.

It is made for operators who know nothing of modems: one button, one question
at a time, and a time before anything is sent.

| Part | Where |
|---|---|
| The transfer: messages, clocks, safety | `native/app/file_transfer.*` |
| Contacts, folders, the received list, over a running station | `native/app/files.*` |
| What the screens say, for all three front ends | `native/app/files_view.*` |
| The first start's questions, and finding the interface | `native/app/radio_setup.*`, `native/core/rig/serial_ports.*` |
| The screens | `native/gui/files_page.*`, `native/gui/setup_wizard.*`, `native/web/index.html`, `native/android-app/FilesPage.qml`, `SetupWizard.qml` |

Nothing changes on the air: a file is the data of an ordinary session
([arq.md](arq.md)), as an application's would be. A station that only monitors
sees a session.

## Who has the modem

The file sender is one more client of the host interface. While an application
is connected to the command port it has the modem, and the Files page says so.
Otherwise QRQ-Delta listens, and answers calls that bring a file.

## On the session

The caller is the sender. Each side first sends four bytes, `QDF1`. A session
that says anything else, or nothing for 60 seconds, is with another program.
After that come messages: a type byte, a two-byte length, and a body of at
most 512 bytes. Numbers are big-endian.

| Type | Message | From | Body |
|---|---|---|---|
| 1 | OFFER | sender | size (4), SHA-256 (32), file name, operator's name (each a length byte and UTF-8) |
| 2 | WAIT | receiver | none: its operator is being asked |
| 3 | ACCEPT | receiver | how many bytes it has already (4) |
| 4 | REFUSE | receiver | reason (1) |
| 5 | DONE | receiver | none: the file is there, whole |
| 6 | FAIL | receiver | reason (1) |

Reasons: 1 refused, 2 nobody answered, 3 too big, 4 can't be saved, 5 damaged.

After ACCEPT the sender sends the file's bytes from the offset it was given,
and nothing else. The receiver counts them, checks the SHA-256 and says DONE.
Then the sender disconnects.

A file cut off is kept for 7 days under its hash and size. When the same file
is offered again, ACCEPT carries on from there.

| Clock | Seconds | What ends |
|---|---|---|
| `REPLY_S` | 60 | a session where nobody speaks these messages |
| `ASK_S` / `ASKED_S` | 150 / 200 | a question the operator doesn't answer, here / there |
| `STALL_S` | 240 | a transfer with no progress |
| `CLOSE_S` | 30 | a disconnect with no answer: aborted |

The largest file is 16 MiB, which is hours on FM.

## What is not trusted

A callsign is not proof of who is calling, and anyone on the frequency can
receive what is sent. So:

- A station that isn't a contact is asked about first. A contact's file is
  saved without a question, never opened.
- A file's name loses its folders, control and direction characters, leading
  dots and Windows' reserved names, and never replaces a file already there.
- Messages and lengths are checked before they are used.
- A program or script (`.exe`, `.bat`, `.apk` and the like) has no Open button.
- The web page hands a received file over only as a download.

## Photos

A photo over 250 kB is also offered as a JPEG of 1280 pixels at most, without
what the camera wrote in it, such as the place. The original can be sent
instead.

## Where things are

Received files: `Documents/QRQ-Delta` (`files/received_dir` in the settings
changes it), or the app's own storage on Android. Contacts, the list and parts
of files: a folder beside the settings file, named after it.

Other settings: `files/on`, `files/my_name`, `setup/radio`, `setup/done`,
`language`.

## The first start

FM, with no callsign saved and the setup never finished: language, callsign,
radio, test. The radio picks the TX audio path and the PTT delays. The
interface is found by its USB ids: an AIOC, a Digirig, a CM108-family sound
card (not on Android), or any USB serial port beside a USB sound card. The test
keys the radio only when its button is pressed, and the operator says whether
the radio's TX light came on, because the computer can't see it.

On Android the modem starts with the app once the setup is done, so that the
station can be called.

## Tests

`test_file_transfer` (messages, hostile input, and two real modems over pipe
audio), `test_first_setup`, `gui/test_files_page.cpp`,
`native/web/tests/files.test.js` and `native/android-app/tests/test_phone.cpp`.
Not measured on the air yet.
