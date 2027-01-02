// The Files tab and the setup wizard (docs/files.md), FM builds only: a
// qrq-delta-hf-web with no callsign yet, as on a first start. What needs another
// station is told to the page as the server would (showFiles), and the
// rest goes through the server. SHOTS=dir saves pictures.

"use strict";
const { test, before, after } = require("node:test");
const assert = require("node:assert/strict");
const { spawn, spawnSync, execFileSync } = require("node:child_process");
const fs = require("node:fs");
const net = require("node:net");
const os = require("node:os");
const path = require("node:path");
const { chromium } = require("playwright");

const ROOT = path.resolve(__dirname, "../../..");
const WEB = process.env.QRQDELTA_WEB || path.join(ROOT, "native/build/qrq-delta-hf-web");
const PASSWORD = "test-password";
const errors = [];  // of the page's own script: none, at the end
let dir, server, url, browser, page, out, fm = true;

const freePort = () => new Promise((resolve, reject) => {
  const s = net.createServer();
  s.on("error", reject);
  s.listen(0, "127.0.0.1", () => { const { port } = s.address(); s.close(() => resolve(port)); });
});

before(async () => {
  assert.ok(fs.existsSync(WEB), `no qrq-delta-hf-web at ${WEB}: build native/ first, or set QRQDELTA_WEB`);
  dir = fs.mkdtempSync(path.join(os.tmpdir(), "qrq-delta-files-test-"));
  const config = path.join(dir, "qrq-delta-hf.conf"), fifo = path.join(dir, "in.f32");
  assert.equal(spawnSync(WEB, ["--config", config, "--set-password"], { input: `${PASSWORD}\n${PASSWORD}\n` }).status, 0);
  fs.appendFileSync(config, `\n[files]\nreceived_dir=${path.join(dir, "received")}\n`);
  execFileSync("mkfifo", [fifo]);
  const silence = Buffer.alloc(16000 / 10 * 4);
  const pipe = fs.createWriteStream(fifo);
  const tick = setInterval(() => pipe.write(silence), 100);
  out = { stop: () => { clearInterval(tick); pipe.destroy(); } };
  server = spawn(WEB, ["--config", config, "--no-rig", "--web-port", "0", "--log-dir", path.join(dir, "logs"), "--command-port", String(await freePort()),
                       "--kiss-port", String(await freePort()), "--audio-io", `pipe:${fifo},${os.devNull}`], { stdio: ["ignore", "pipe", "pipe"] });
  url = await new Promise((resolve, reject) => {
    let log = "";
    const timer = setTimeout(() => reject(new Error("qrq-delta-hf-web didn't start:\n" + log)), 20000);
    const read = chunk => {
      log += chunk;
      const m = log.match(/web UI on (http:\/\/[^\s/]+\/)/);
      if (m) { clearTimeout(timer); resolve(m[1]); }
    };
    server.stdout.on("data", read);
    server.stderr.on("data", read);
  });
  browser = await chromium.launch();
  page = await browser.newPage({ viewport: { width: 940, height: 690 }, colorScheme: "light" });
  page.setDefaultTimeout(8000);
  page.on("pageerror", e => errors.push(String(e)));
  await page.goto(url);
  await page.fill("#password", PASSWORD);
  await Promise.all([page.waitForNavigation(), page.click("button")]);
  fm = (await (await page.request.get(url + "api/settings")).json()).profile === "fm";
});
after(async () => {
  await browser?.close();
  out?.stop();
  if (server && server.exitCode === null) { server.kill(); await new Promise(r => server.once("exit", r)); }
  if (dir) fs.rmSync(dir, { recursive: true, force: true });
});
async function shot(name) { if (process.env.SHOTS) await page.screenshot({ path: path.join(process.env.SHOTS, `web-${name}.png`) }); }
const only = (name, fn) => test(name, async t => fm ? fn(t) : t.skip("FM only"));
const text = s => page.locator(s).innerText();

only("a first start asks for the language, in the language picked", async () => {
  await page.waitForSelector("#setup h2");
  assert.equal(await text("#setup h2"), "Choose your language");
  assert.ok(await page.isChecked("#language-en"));
  assert.ok(!await page.isVisible("#menu-btn") && !await page.isVisible("nav"), "nothing else to press");
  await shot("wizard-1");
  await Promise.all([page.waitForNavigation(), page.click("#language-el")]);
  await page.waitForSelector("#setup h2");
  assert.equal(await text("#setup h2"), "Επιλέξτε γλώσσα");
  assert.equal(await page.getAttribute("html", "lang"), "el");
  await page.waitForSelector("#language-en");
  await Promise.all([page.waitForNavigation(), page.click("#language-en")]);
  await page.waitForSelector("#setup h2");
  await page.click("#setup-next");
});

only("then for the callsign, the radio and a test, and ends on the Files tab", async () => {
  await page.click("#setup-next");
  await page.waitForFunction(() => document.getElementById("setup-error").textContent);
  assert.equal(await text("#setup-error"), "Type your callsign.");
  await page.fill("#setup-call", "sy1ekq");
  await page.fill("#setup-name", "Zach");
  await shot("wizard-2");
  await page.click("#setup-next");
  await page.waitForSelector("#radio-d878uv");
  assert.ok(await page.isChecked("#radio-d878uv"));
  assert.ok(!await page.isVisible("#socket-mic"), "a handheld has one socket");
  await page.check("#radio-mobile");
  assert.ok(await page.isVisible("#socket-flat"));
  await page.check("#socket-flat");
  await shot("wizard-3");
  await page.click("#setup-next");
  await page.waitForSelector("#test-again");
  const saved = (await (await page.request.get(url + "api/settings")).json()).values;
  assert.equal(saved.mycall, "SY1EKQ");
  assert.equal(saved.tx_path, "flat");
  await page.waitForFunction(() => !document.querySelector("#test-sound .about").textContent.startsWith("Listening"));
  assert.match(await text("#test-sound"), /No sound/);
  await page.click("#test-again");
  await page.waitForFunction(() => /can't/.test(document.getElementById("test-light").textContent));
  assert.ok(!await page.isVisible("#light-yes"), "no PTT port: nothing was sent, so nothing to ask");
  await shot("wizard-4");
  await page.click("#setup-next");
  await page.waitForSelector("#send-file");
  assert.ok(!await page.isVisible("nav") && await page.isVisible("#menu-btn"), "the modem's tabs are behind Menu");
});

only("contacts are added, renamed and removed", async () => {
  await page.click("#add-contact");
  await page.fill("#contact-call", "no call");
  await page.click("#contact-save");
  await page.waitForFunction(() => document.getElementById("contact-error").textContent);
  await page.fill("#contact-call", "sv1xyz");
  await page.fill("#contact-name", "<b>Nikos");
  await page.click("#contact-save");
  await page.waitForSelector("#send-SV1XYZ");
  assert.match(await text("#files"), /<b>Nikos, SV1XYZ/, "a name is text, not markup");
  await page.click("#edit-SV1XYZ");
  await page.fill("#contact-name", "Nikos");
  await page.click("#contact-save");
  await page.waitForFunction(() => /^Nikos/m.test(document.getElementById("files").innerText));
  await shot("home");
});

only("a photo is offered smaller, then the station is called, and Stop stops it", async () => {
  const big = await page.evaluate(async () => {  // a photo that doesn't compress well
    const c = document.createElement("canvas");
    c.width = 2400; c.height = 1800;
    const x = c.getContext("2d"), d = x.createImageData(c.width, c.height);
    for (let i = 0; i < d.data.length; i += 4) { const p = i / 4, a = p % 2400, b = p / 2400 | 0; d.data.set([a * b % 251, (a + 3 * b) % 241, (a ^ b) % 239, 255], i); }
    x.putImageData(d, 0, 0);
    return c.toDataURL("image/jpeg", .9).split(",")[1];
  });
  const [chooser] = await Promise.all([page.waitForEvent("filechooser"), page.click("#send-SV1XYZ")]);
  await chooser.setFiles({ name: "antenna.jpg", mimeType: "image/jpeg", buffer: Buffer.from(big, "base64") });
  await page.waitForSelector("#small-photo");
  assert.ok(await page.isChecked("#small-photo"));
  assert.equal(await text("#files h2"), "Send to Nikos, SV1XYZ?");
  assert.match(await text("#files .options"), /minute/);
  await shot("confirm");
  await page.click("#confirm-send");
  await page.waitForSelector("#stop");
  assert.equal(await text("#files-title"), "Calling Nikos");
  await page.click("#stop");
  await page.waitForSelector("#close", { timeout: 30000 });
  await page.click("#close");
  await page.waitForSelector("#send-file");
});

// What the other station does, as app::files_view() says it.
const tell = view => page.evaluate(v => showFiles({ ...filesView, percent: -1, notes: [], stop: undefined, again: undefined, checks: undefined, mark: undefined, ...v }), view);

only("sending, sent, asked and received show what there is to do", async () => {
  await page.evaluate(() => { ws.onmessage = null; });  // only ours from here
  const file = { file: "antenna.jpg", about: "150 kB", path: "/x/antenna.jpg" };
  await tell({ page: "sending", title: "Sending to Nikos", percent: 59, left: "About 1 minute left", stop: "Stop sending", notes: ["Keep the radio switched on."], ...file });
  await page.evaluate(() => { window.stopButton = document.getElementById("stop"); });
  await tell({ page: "sending", title: "Sending to Nikos", percent: 60, left: "About 1 minute left", stop: "Stop sending", notes: ["Keep the radio switched on."], ...file });
  assert.equal(await text("#percent"), "60%");
  assert.ok(await page.evaluate(() => window.stopButton === document.getElementById("stop")), "the button stays the same one while the numbers go on");
  await shot("sending");
  await tell({ page: "sent", mark: "ok", title: "Nikos has the file", ...file });
  assert.ok(await page.isVisible("#done") && await page.isVisible("#another"));
  await shot("sent");
  await tell({ page: "asking", title: "SV3XYZ wants to send you a file", add: "Add SV3XYZ to my contacts", notes: ["This station isn't in your contacts."], ...file });
  assert.ok(await page.isVisible("#refuse") && await page.isVisible("#receive") && !await page.isChecked("#add-sender"));
  await shot("asking");
  await tell({ page: "received", mark: "ok", title: "File from Maria", received: [{ id: 7, name: "antenna.jpg", path: "/x/antenna.jpg", about: "From Maria, 12:52", fresh: true }], ...file });
  assert.equal(await page.getAttribute("#files a", "href"), "/api/files/received?id=7");
  await shot("received");
  await tell({ page: "failed", mark: "bad", title: "Nikos didn't answer", again: "Try again", notes: ["The file was not sent. Check that:"], checks: ["Both radios are on the same frequency."], ...file });
  assert.ok(await page.isVisible("#again") && await page.isVisible("#test-radio"));
  await shot("failed");
  await page.reload();
  await page.waitForSelector("#send-file");
});

only("a file's own requests are refused without a login, from a form, and for a file that isn't there", async () => {
  const send = (type, ctx) => ctx.post(url + "api/files/send?to=SV1XYZ&name=a", { headers: { "Content-Type": type }, data: Buffer.from("x") });
  const out = await browser.newContext();
  assert.equal((await send("application/octet-stream", out.request)).status(), 401);
  assert.equal((await out.request.get(url + "api/files/received?id=1")).status(), 401);
  await out.close();
  assert.equal((await send("text/plain", page.request)).status(), 415);
  assert.equal((await page.request.get(url + "api/files/received?id=1")).status(), 404);
});

only("Menu has the modem's tabs, from the keyboard too, and the whole page is in Greek", async () => {
  await page.focus("#menu-btn");
  await page.keyboard.press("Enter");
  assert.ok(await page.isVisible("#menu"));
  await page.keyboard.press("ArrowDown");
  await page.keyboard.press("ArrowDown");
  await page.keyboard.press("Enter");
  await page.waitForSelector("#language option[value=el]", { state: "attached" });
  assert.ok(await page.isVisible("nav"));
  await Promise.all([page.waitForNavigation(), page.selectOption("#language", "el")]);
  await page.waitForFunction(() => document.getElementById("language").value === "el");
  // every word on the page that has a translation is in it: what is left is names and technical terms the Greek file has as they are
  const left = await page.evaluate(() => {
    const english = new Set(Object.keys(TEXTS).filter(k => TEXTS[k] !== k)), found = [];
    const w = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
    while (w.nextNode()) if (w.currentNode.parentNode.localName !== "script" && english.has(w.currentNode.data.trim())) found.push(w.currentNode.data.trim());
    return found;
  });
  assert.deepEqual(left, []);
  await shot("settings-el");
  await page.click("#tab-btn-monitor");
  await shot("modem-el");
  await page.click("#tab-btn-files");
  await shot("home-el");
});

only("the Files tab reflows at 320 px and at 200% text", async () => {
  for (const [width, size] of [[320, "100%"], [640, "200%"]]) {
    await page.setViewportSize({ width, height: 700 });
    await page.evaluate(s => { document.documentElement.style.fontSize = s; }, size);
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), `no sideways scrolling at ${width} px, ${size}`);
    await shot("narrow-" + width);
  }
});

only("turned off, the tab goes and the modem's page is first", async () => {
  await page.setViewportSize({ width: 940, height: 690 });
  await page.evaluate(() => { document.documentElement.style.fontSize = ""; });
  await page.request.post(url + "api/options", { data: { files: false, language: "en" } });
  await page.reload();
  await page.waitForFunction(() => document.getElementById("call").textContent !== "-");
  assert.ok(!await page.isVisible("#tab-btn-files") && await page.isVisible("#link") && await page.isVisible("nav"));
});

only("the page had no error of its own", () => assert.deepEqual(errors, []));
