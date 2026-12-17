// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// The real pages in a headless Chrome, with a pretend FM-1 in place of WebMIDI; pictures at phone and desktop width.
//   node tests/browser.mjs OUT_DIR [path to chrome]          (a few minutes; no device, nothing leaves this computer)
// The site is served in the subfolder /fm1-loom-algol/, as on GitHub Pages; anything asked outside it is a 404 and a failure.
// First the site's own releases.json and files, then releases made up here (tests/sim.mjs) for the rest.
import fs from "fs";
import os from "os";
import path from "path";
import http from "http";
import { spawn } from "child_process";
import { createHash } from "crypto";
import { fileURLToPath } from "url";
import { makePackage, makeResources, makeBank, makeBackup } from "./sim.mjs";

const OUT = path.resolve(process.argv[2] || "shots"), CHROME = process.argv[3] || "C:/Program Files/Google/Chrome/Application/chrome.exe";
const SITE = fileURLToPath(new URL("..", import.meta.url)), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(OUT, { recursive: true });

// ---- made-up releases
const ID = { algol: "FM-1_83010000", nm: "FM-1_84010000", jh: "FM-1_86010000" }, DRUMS = ["kick", "snare", "hat", "clap"], made = new Map();
const put = (name, b) => { made.set(`/firmware/${name}`, b); return { url: `firmware/${name}`, size: b.length, sha256: createHash("sha256").update(b).digest("hex") }; };
const real = JSON.parse(fs.readFileSync(path.join(SITE, "releases.json"), "utf8")), ready = structuredClone(real);
for (const r of ready.releases) Object.assign(r, { status: "ready", version: "1.0", identity: ID[r.id], projectFormat: 24, source: "https://example.org/source",
  package: put(`${r.id}.fwsc`, makePackage(ID[r.id])), resources: put(`${r.id}-res.bin`, makeResources(r.id.charCodeAt(0))), bank: put(`${r.id}-bank.bin`, makeBank([...DRUMS, r.id === "nm" ? "ps leaf" : "fa snip a"])) });
ready.previous = [{ ...structuredClone(ready.releases[0]), version: "2.0", identity: "FM-1_83020000", projectFormat: 25 }];
let list = real;
const none = { url: null, size: null, sha256: null }, later = structuredClone(real);          // (a list with nothing in it yet)
for (const r of later.releases) Object.assign(r, { status: "placeholder", version: null, identity: null, projectFormat: null, source: null, words: null, package: none, resources: none, bank: none });
const SUB = "/fm1-loom-algol";
const walk = (d) => fs.readdirSync(path.join(SITE, d), { withFileTypes: true }).flatMap((e) => e.isDirectory() ? walk(`${d}${e.name}/`) : [`${d}${e.name}`]);
const FILES = new Set(walk(""));                                  // (exact names: GitHub tells upper from lower case, Windows doesn't)

const TYPES = { ".html": "text/html", ".js": "text/javascript", ".mjs": "text/javascript", ".css": "text/css", ".json": "application/json", ".woff2": "font/woff2", ".txt": "text/plain" };
const asked = [], outside = [];
const server = http.createServer((q, a) => {
  const whole = decodeURIComponent(q.url.split("?")[0]), p = whole.slice(SUB.length);
  asked.push(`${q.method} ${whole}`);
  if (!whole.startsWith(`${SUB}/`)) { outside.push(whole); a.writeHead(404); return a.end(); }
  if (p === "/releases.json") { a.writeHead(200, { "content-type": "application/json" }); return a.end(JSON.stringify(list)); }
  if (made.has(p)) { a.writeHead(200); return a.end(made.get(p)); }
  const name = (p.endsWith("/") ? `${p}index.html` : p).slice(1), f = path.join(SITE, name);
  if (!FILES.has(name)) { a.writeHead(404); return a.end(); }
  a.writeHead(200, { "content-type": TYPES[path.extname(f)] || "application/octet-stream" });
  a.end(fs.readFileSync(f));
});
await new Promise((r) => server.listen(0, "127.0.0.1", r));
const BASE = `http://127.0.0.1:${server.address().port}${SUB}`;

// ---- Chrome, its own copy with an empty profile
const profile = fs.mkdtempSync(path.join(os.tmpdir(), "fm1-site-"));
const chrome = spawn(CHROME, ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${profile}`, "--no-first-run", "--disable-gpu", "--disable-background-networking", "about:blank"], { stdio: "ignore" });
let port = null;
for (let i = 0; i < 100 && !port; i++) { await sleep(100); try { port = fs.readFileSync(path.join(profile, "DevToolsActivePort"), "utf8").split("\n")[0]; } catch (_) { /* not yet */ } }
const tab = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find((t) => t.type === "page");
const ws = new WebSocket(tab.webSocketDebuggerUrl);
await new Promise((r) => { ws.onopen = r; });
let seq = 0; const waits = new Map(), errors = [];
ws.onmessage = (m) => {
  const d = JSON.parse(m.data);
  if (d.id) { const w = waits.get(d.id); waits.delete(d.id); d.error ? w.no(new Error(d.error.message)) : w.yes(d.result); }
  else if (d.method === "Runtime.exceptionThrown") errors.push(d.params.exceptionDetails.exception?.description || d.params.exceptionDetails.text);
  else if (d.method === "Log.entryAdded" && d.params.entry.level === "error") errors.push(`${d.params.entry.text} ${d.params.entry.url || ""}`);
};
const cdp = (method, params = {}) => new Promise((yes, no) => { const id = ++seq; waits.set(id, { yes, no }); ws.send(JSON.stringify({ id, method, params })); });
const run = async (expression) => { const r = await cdp("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true }); if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description || "page error"); return r.result.value; };
for (const d of ["Page", "Runtime", "Log", "DOM"]) await cdp(`${d}.enable`);

let fails = 0;
const check = (ok, msg) => { if (!ok) fails++; console.log(`${ok ? "ok  " : "FAIL"} ${msg}`); };
const size = (w, h) => cdp("Emulation.setDeviceMetricsOverride", { width: w, height: h, deviceScaleFactor: 1, mobile: w < 600 });
const dark = (on) => cdp("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: on ? "dark" : "light" }] });
async function shot(name) {
  for (const [w, h, tag] of [[390, 844, "phone"], [1280, 900, "desktop"]]) {
    await size(w, h); await sleep(150);
    const wide = await run("document.documentElement.scrollWidth - document.documentElement.clientWidth");
    check(wide <= 0, `${name}, ${tag}: nothing runs off the side`);
    const full = await run("document.documentElement.scrollHeight");
    const p = await cdp("Page.captureScreenshot", { format: "png", captureBeyondViewport: true, clip: { x: 0, y: 0, width: w, height: full, scale: 1 } });
    fs.writeFileSync(path.join(OUT, `${name}-${tag}.png`), Buffer.from(p.data, "base64"));
  }
}
// the pretend FM-1, made when the page asks for MIDI
let injected = null;
async function open(page, { identity = null, port = "FM-1", stay = false, ua = null, sectors = 6, next = ID.algol } = {}) {
  if (injected) await cdp("Page.removeScriptToEvaluateOnNewDocument", { identifier: injected });
  const want = Object.fromEntries((list === real ? real : ready).releases.map((r) => [r.identity, r.resources.url]));
  injected = (await cdp("Page.addScriptToEvaluateOnNewDocument", { source: `navigator.requestMIDIAccess = async () => {
    const { FakeMidi, Unit } = await import("${SUB}/tests/sim.mjs"), { crc32 } = await import("${SUB}/js/lib/fm1ota.js");
    const wants = {};
    for (const [id, url] of Object.entries(${JSON.stringify(want)})) wants[id] = { res: crc32(new Uint8Array(await (await fetch("${SUB}/" + url)).arrayBuffer()).subarray(32)) };
    window.midi = new FakeMidi();
    if (${JSON.stringify(identity)}) { window.unit = new Unit(window.midi, ${JSON.stringify(identity)}, { wants, port: ${JSON.stringify(port)} }); window.unit.programSectors = ${sectors}; window.unit.newIdentity = ${JSON.stringify(next)}; }
    return window.midi;
  };` })).identifier;
  await cdp("Emulation.setUserAgentOverride", { userAgent: ua || (await run("navigator.userAgent")).replace("HeadlessChrome", "Chrome") });
  if (!stay) await run("localStorage.clear()").catch(() => {});
  await cdp("Page.navigate", { url: `${BASE}/${page}` });
  for (let i = 0; i < 50; i++) { await sleep(100); if (await run("document.readyState === 'complete' && (!document.getElementById('version') || document.getElementById('version').options.length === 3)")) break; }
  await run("document.fonts.ready.then(() => 1)");
}
const text = (id) => run(`document.getElementById("${id}").hidden ? "" : document.getElementById("${id}").textContent`);
const off = (id) => run(`document.getElementById("${id}").disabled`);
const click = (id) => run(`document.getElementById("${id}").click()`);
async function until(js, ms = 60000) { for (const end = Date.now() + ms; Date.now() < end; await sleep(100)) if (await run(js)) return true; return false; }
const find = async () => { await click("find"); await until("!document.getElementById('find').disabled", 20000); };
const choose = async (file) => { const { root } = await cdp("DOM.getDocument"), { nodeId } = await cdp("DOM.querySelector", { nodeId: root.nodeId, selector: "#backupfile" }); await cdp("DOM.setFileInputFiles", { nodeId, files: [file] }); await sleep(600); };
const good = path.join(profile, "fm1-backup.bin"), bad = path.join(profile, "after-install.bin");
fs.writeFileSync(good, makeBackup());
{ const b = makeBackup(); b.fill(0x11, 0x93000, 0x94000); fs.writeFileSync(bad, b); }

try {
  console.log("-- as the site ships: its own list and files");
  await dark(false);
  await open("", { identity: "FM-1_015" });                      // (the address as people get it: the folder, no file name)
  check(await run("[...document.getElementById('version').options].map((o) => o.textContent).join('|')") === "Algol|NM-custom build|JH-custom build" && await run("document.getElementById('version').value") === "algol", "the dropdown: Algol chosen, the other two labels as asked");
  check(await off("go") && await off("repair") && (await text("preview")) === "" && (await text("why")).includes("First find your FM-1"), "Install and Repair are off until an FM-1 is found, no word of a preview");
  check((await text("facts")).includes("Version 1.0, project format 24") && await run("document.querySelector('#facts a').href") === "https://github.com/romanjeff/fm1-loom-algol/tree/algol-1.0", "version 1.0, its source linked at the tag");
  check((await text("tried")).includes("hasn't run on a real FM-1 yet"), "the page says what was only tried in simulation");
  await shot("01-first-view");
  await dark(true); await shot("02-first-view-dark"); await dark(false);
  await find(); await choose(good); await click("t-mine");
  check((await text("now")).includes("FM-1_015") && (await text("after")).includes("Algol 1.0 FM-1_83010000") && !(await off("go")), "a 015 with its backup, confirmed: Algol 1.0 can be installed");
  await shot("03-stock-015");

  for (const [id, label, identity] of [["algol", "Algol", ID.algol], ["nm", "NM-custom build", ID.nm], ["jh", "JH-custom build", ID.jh]]) {
    await open("", { identity: "FM-1_8300", sectors: 144, next: identity }); await find();
    await run(`(() => { const v = document.getElementById("version"); v.value = "${id}"; v.dispatchEvent(new Event("change")); })()`);
    check((await text("now")).includes("Algol, a test build FM-1_8300") && (await text("after")).includes(`${label} 1.0 ${identity}`) && await off("go"), `a test build of Algol (FM-1_8300): ${label} 1.0 is offered, off until the projects are ticked`);
    await click("t-projects");
    check(await off("go") && (await text("settings")).includes("factory settings may still be on this FM-1"), "  the projects ticked: still off, M-VAVE's factory settings may be on it");
    if (id !== "algol") { check((await text("build")).includes(`This FM-1 runs Algol. You chose ${label}.`), "  another build than the one on it: said"); await click("t-build"); check(await off("go"), "  that ticked: still off"); if (id === "nm") await shot("21-another-build"); }
    else check((await text("build")) === "", "  its own build: no word of another");
    await click("t-settings");
    check(!(await off("go")) && (await text("go")) === `Install ${label}`, "  all ticked: on");
    if (id === "algol") await shot("17-test-build-to-1.0");
    await click("go");
    if (id === "algol") { await until("document.getElementById('status').textContent.startsWith('Writing. ')", 30000); await shot("18-test-build-writing"); }
    check(await until("document.getElementById('status').textContent.startsWith('Done.')", 180000) && await run("unit.identity") === identity && await run("unit.sectors.size") === 144, `  the real ${label} 1.0 files: ${await text("status")}`);
    if (id === "algol") await shot("19-test-build-done");
  }
  for (const [identity, id] of [["FM-1_8600", "jh"], ["FM-1_84010000", "nm"], ["FM-1_8300", "algol"], ["FM-1_015", "algol"]]) {
    await open("", { identity }); await find();
    check(await run("document.getElementById('version').value") === id, `${identity} found: ${id} is chosen by itself`);
  }
  await open("", { identity: "FM-1_86010000" });
  await run(`(() => { const v = document.getElementById("version"); v.value = "algol"; v.dispatchEvent(new Event("change")); })()`); await find();
  check(await run("document.getElementById('version').value") === "algol" && (await text("build")).includes("This FM-1 runs JH-custom build. You chose Algol.") && (await text("settings")) === "", "Algol chosen by hand before: kept, the other build said; a 1.0 isn't asked about the factory settings");
  await open("", { identity: "FM-1_8300", sectors: 144 }); await find(); await click("t-projects"); await click("t-settings"); await run("unit.cutAt = ['write', 60]"); await click("go");
  check(await until("!document.getElementById('alertbox').hidden", 180000) && (await text("alert")).startsWith("The connection to the FM-1 was lost."), "the cable pulled at sector 60 of the real Algol 1.0: said");
  await run("unit.plug()"); await find(); await click("b-ours"); check(await off("go"), "  plugged in again, 'One of these builds': off until the factory settings are ticked"); await click("t-settings");
  check((await text("now")).includes("Waiting in update mode") && (await text("go")) === "Finish update" && !(await off("go")), "  ticked: Finish update is on"); await shot("20-finish-update-1.0");
  await click("go"); check(await until("document.getElementById('status').textContent.startsWith('Done.')", 240000) && await run("unit.identity") === ID.algol && await run("unit.sectors.size") === 144, "  finished: Algol 1.0, whole");

  console.log("-- a list with nothing in it yet");
  list = later;
  await open("index.html", { identity: "FM-1_015" }); await find(); await choose(good); await click("t-mine");
  check(await off("go") && (await text("preview")).includes("preview"), "a 015 with a good backup: Install stays off, the page says why");

  console.log("-- with made-up releases");
  list = ready;
  await open("index.html", { identity: "FM-1_015" }); await find();
  check(await off("go"), "015 with no backup: off");
  await choose(bad); check(await off("go") && (await text("backupsaid")).includes("factory settings are missing"), "a wrong backup: off, with the reason");
  await shot("04-wrong-backup");
  await choose(good); check(await off("go"), "a good backup, not confirmed: off");
  await click("t-mine"); check(!(await off("go")), "confirmed: on");
  await shot("05-ready-to-install");
  await click("go");
  await until("document.getElementById('status').textContent.startsWith('Writing. ')", 30000); await shot("06-writing");
  check(await until("document.getElementById('status').textContent.startsWith('Done.')"), "installed, from 015 to Algol, in the page");
  check(await run("unit.identity") === ID.algol && !(await off("repair")), "the pretend FM-1 runs it; Repair sounds is on");
  await shot("07-done");
  await click("repair"); check(await until("document.getElementById('status').textContent.startsWith('Done. The sounds')"), "Repair sounds: done");
  await until("!document.getElementById('repair').disabled"); await run("unit.playing = true"); await click("repair");
  check(await until("!document.getElementById('alertbox').hidden") && (await text("alert")).endsWith("then Repair sounds again.") && !(await text("alert")).includes("Finish update"), "Repair sounds while it plays: says to stop it and press Repair sounds again"); await shot("22-repair-while-playing");

  for (const [id, name, what] of [["FM-1_016", "08-firmware-016", "016"], ["FM-1_10360000", "09-unknown-firmware", "unknown firmware"]]) {
    await open("index.html", { identity: id }); await find();
    check(await off("go") && (await text("refused")).length > 40 && await run("unit.updates.length") === 0, `${what}: explained, Install off, 0 update messages`);
    await shot(name);
  }
  await open("index.html", { identity: "FM-1_83020000" }); await find(); await click("t-projects");
  check(await off("go") && (await text("older")).includes("older"), "a newer Algol on the FM-1: warned, off until ticked");
  await shot("10-older-project-format");
  await click("t-older"); check(!(await off("go")), "  ticked: on");

  await open("index.html", { identity: "FM-1_8300" }); await find(); await click("t-projects"); await click("t-settings"); await run("unit.cutAt = ['write', 3]"); await click("go");
  check(await until("!document.getElementById('alertbox').hidden"), "the cable pulled while writing: said"); await shot("11-cut-while-writing");
  await run("unit.plug()"); await find();
  check((await text("go")) === "Finish update" && await off("go") && (await text("bk-started")).includes("Algol 1.0"), "plugged in again: Finish update, off until it's said what the FM-1 ran"); await shot("12-finish-update");
  await click("b-no"); check(await off("go") && (await text("bk-016")).includes("Stop here"), "  016 or not sure: stays off"); await shot("12b-finish-update-016");
  await click("b-stock"); check(await off("go"), "  015: off until its backup is chosen");
  await choose(bad); check(await off("go"), "  a wrong backup: off"); await choose(good); await click("t-mine"); check(!(await off("go")), "  the right one, confirmed: on"); await shot("12c-finish-update-015");
  await click("b-ours"); await click("t-settings"); check(!(await off("go")) && (await text("bk-file")) === "", "  one of these builds, the note ticked: on, no file asked");
  await click("go"); check(await until("document.getElementById('status').textContent.startsWith('Done.')"), "  finished");

  // reviewed fault: the version that was started isn't offered any more
  const first = ready.releases[0], newer = { ...structuredClone(first), version: "3.0", identity: "FM-1_83030000", package: put("algol3.fwsc", makePackage("FM-1_83030000")) };
  await open("index.html", { identity: "FM-1_8300" }); await find(); await click("t-projects"); await click("t-settings"); await run("unit.cutAt = ['write', 3]"); await click("go");
  await until("!document.getElementById('alertbox').hidden");
  list = { ...ready, releases: [newer, ...ready.releases.slice(1)], previous: [...ready.previous, first] };
  await open("index.html", { identity: "FM-1_8300", stay: true }); await find();
  await run("unit.loader = true; unit.newIdentity = 'FM-1_83030000'; unit.unplug(); unit.plug()"); await find(); await click("b-ours"); await click("t-settings");
  check((await text("bk-started")).includes("Algol 3.0 has replaced it") && !(await off("go")), "the version that was started has been replaced: said, and the new one can finish it"); await shot("12d-finish-update-replaced");
  list = ready;

  await open("index.html", { identity: "FM-1_015" }); await find();
  await run("unit.loader = true; unit.kind = 'felucca'; unit.unplug(); unit.plug()"); await find(); await click("b-ours"); await click("t-settings"); await click("go");
  check(await until("!document.getElementById('alertbox').hidden") && (await text("alert")).includes("another firmware") && await run("unit.erased") === 0, "another firmware's loader: found out, explained, nothing erased"); await shot("12e-other-loader");

  await open("index.html", { ua: "Mozilla/5.0 (iPhone; CPU iPhone OS 19_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/19.0 Mobile/15E148 Safari/604.1" });
  check((await text("browser")).includes("iPhones") && await off("find"), "an iPhone: told to use a computer"); await shot("13-iphone");
  for (const [p, n] of [["recovery.html", "14-recovery"], ["credits.html", "15-credits"], ["backup/algol/index.html", "16-backup-page"]]) { await open(p); await shot(n); }
  await cdp("Page.setBypassCSP", { enabled: true });          // (the page's own rules would keep the pretend FM-1 out)
  await open("backup/algol/index.html", { identity: "FM-1_84010000" }); await click("backup");
  check(await until("/runs other firmware/.test(document.getElementById('alert').textContent + document.getElementById('status').textContent)", 15000), "Algol's backup page with another build: says so");
  check(outside.length === 0, `served in ${SUB}/, nothing was asked outside it${outside.length ? `: ${outside.join(", ")}` : ""}`);
  check(asked.every((a) => a.startsWith("GET ")), "the pages only ever fetched: nothing was sent to the server");
  check(errors.length === 0, `no errors in the browser${errors.length ? `: ${errors.join(" | ")}` : ""}`);
} finally {
  await cdp("Browser.close").catch(() => {});
  await sleep(1000); chrome.kill(); server.close();
  for (let i = 0; i < 20; i++) { try { fs.rmSync(profile, { recursive: true, force: true }); break; } catch (_) { await sleep(500); } }   // (Chrome lets go of it late)
}
console.log(fails ? `${fails} FAILED` : "all browser checks passed");
process.exit(fails ? 1 : 0);
