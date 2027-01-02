# qrq-delta-hf-web browser tests

`web.test.js` drives qrq-delta-hf-web's page (`native/web/index.html`) in Chromium
through [Playwright](https://playwright.dev). It holds the page to
`docs/ui-guidelines.md`:
- QRQ-Delta's name and logo, in either profile
- the settings in four parts, with visible help
- the tabs and the waterfall menu from the keyboard
- names and announcements for screen readers
- reflow at 320 px and at 200% text
- no unsaved settings lost without a question
- the login page's wrong-password handling
- the monitor's label and colour for data sent again, and its choice to follow other stations' sessions
- the constellation plot's dimmed and amber dots

`files.test.js` drives the FM build's first start (language, callsign, radio,
test) and its Files tab (`docs/files.md`), in English and in Greek. It needs
an FM build; `SHOTS=dir` saves a picture of each screen there. `web.test.js`
is written for an HF build: on an FM one, six of its tests fail.

Each run starts its own qrq-delta-hf-web, with a temporary config, free ports and
audio from a named pipe. The tests write the audio at real time: silence, or
full-scale noise when one needs CLIP. They need a POSIX system for `mkfifo`.
They are not run in CI yet.

## Running

Build qrq-delta-hf-web first (`tools/build_native.sh`, or any build with
`QRQDELTA_BUILD_HOST=ON`). Then, from this folder:

    npm ci                        # Playwright, as package-lock.json pins it
    npx playwright install chromium
    npm test

`QRQDELTA_WEB=/path/to/qrq-delta-hf-web` tests another build than
`native/build/qrq-delta-hf-web`. Where Playwright and its Chromium are already
installed globally, as in Claude Code's cloud sessions, skip the first two
steps and run `node --test web.test.js` directly.

A failure prints the step and what the page showed instead. A test that
times out waiting for `nav` couldn't log in: qrq-delta-hf-web refuses logins for a
second after a wrong password, which the first test checks and then waits out.

## Why Playwright, and why plain Node

Playwright is Microsoft's browser-automation library (Apache 2.0, actively
maintained). It is used only here, for development; nothing ships with it.
The tests use Node's own runner (`node:test`), so Playwright is the only
dependency.
