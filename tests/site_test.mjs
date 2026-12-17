// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// The installer against a simulated FM-1:   node tests/site_test.mjs     (a few seconds; no device, no network)
import fs from "fs";
import { createHash } from "crypto";
import { virtualClock, makePackage, makeResources, makeBank, makeBackup, FakeMidi, Unit } from "./sim.mjs";
import { readList, isReady, problems, loadFiles } from "../js/releases.js";
import { classify, decide, compareFormat, browserVerdict } from "../js/gate.js";
import { checkBackup, cipher, crc16 } from "../js/backupfile.js";
import { appHead, oversized } from "../js/apphead.js";
import { Installer } from "../js/installer.js";
import { logicalImage } from "../js/lib/fm1pkg.js";
import { Updater, crc32 } from "../js/lib/fm1ota.js";

virtualClock();
let fails = 0, count = 0;
const check = (ok, msg) => { count++; if (!ok) fails++; console.log(`${ok ? "ok  " : "FAIL"} ${msg}`); };
const code = async (p) => { try { await p; return null; } catch (e) { return e.code || `uncoded: ${e.stack}`; } };
const sha = (b) => createHash("sha256").update(b).digest("hex");

// ---- three made-up releases, an older Algol and the files they name
const DRUMS = ["kick", "snare", "hat", "clap"], PLAIN = makeBank([...DRUMS, "fa snip a"]), CAMERA = makeBank([...DRUMS, "ps leaf", "ps crank"]);
const ID = { algol: "FM-1_83010000", nm: "FM-1_84010000", jh: "FM-1_86010000", old: "FM-1_83000900", next: "FM-1_83020000" };
ID.late = "FM-1_84000900";                                  // (an NM release that is only in "previous")
const server = new Map(), RES = {};
const put = (name, b) => { server.set(`firmware/${name}`, b); return { url: `firmware/${name}`, size: b.length, sha256: sha(b) }; };
const entry = (id, label, key, format, bank) => {
  RES[ID[key]] = makeResources(key.charCodeAt(0));
  return { id, label, status: "ready", version: key, identity: ID[key], projectFormat: format, package: put(`${key}.fwsc`, makePackage(ID[key])),
           resources: put(`${key}-res.bin`, RES[ID[key]]), bank: put(`${key}-bank.bin`, bank), source: "https://example.org/source" };
};
const json = { schema: 1, default: "algol",
  releases: [entry("algol", "Algol", "algol", 24, PLAIN), entry("nm", "NM-custom build", "nm", 24, CAMERA), entry("jh", "JH-custom build", "jh", 24, PLAIN)],
  previous: [entry("algol", "Algol", "old", 23, PLAIN), entry("algol", "Algol", "next", 25, PLAIN), entry("nm", "NM-custom build", "late", 24, CAMERA)] };
const list = readList(json), get = async (u) => { if (!server.has(u)) throw new Error("HTTP 404"); return server.get(u); };
const wants = Object.fromEntries(Object.entries(RES).map(([id, f]) => [id, { res: crc32(f.subarray(32)) }]));
const bankOf = { algol: PLAIN, nm: CAMERA, jh: PLAIN };

const OKAY = { backup: { ok: true, known: true }, backupMine: true, projects: true, settings: true, build: true, before: "ours" };
function setup(identity, opt = {}) {
  const midi = new FakeMidi(), unit = new Unit(midi, identity, { wants, ...opt }), mem = new Map();
  unit.programSectors = 6;
  const store = { getItem: (k) => mem.get(k) ?? null, setItem: (k, v) => mem.set(k, v), removeItem: (k) => mem.delete(k) };
  const open = () => { const steps = []; const ins = new Installer(midi, list, { store, classic: !!opt.classic, onStep: (s) => { if (steps.at(-1) !== s) steps.push(s); } }); ins.steps = steps; return ins; };
  return { midi, unit, store, open };
}
async function go(ins, sim, id, said = OKAY) {
  const release = list.byId(id), files = await loadFiles(release, get);
  sim.newIdentity = release.identity;
  return ins.run({ unit: await ins.identify(), release, files, said });
}
const same = (a, b) => !!a && a.length === b.length && a.every((x, i) => x === b[i]);
const programOf = (id) => { const img = logicalImage(server.get(`firmware/${id}.fwsc`)); return [...Array(6).keys()].map((k) => crc32(img.subarray(0x4400 + k * 4096, 0x5400 + k * 4096))); };
const complete = (u, id) => !u.loader && u.identity === ID[id] && programOf(id).every((c, k) => u.sectors.get(k) === c) && u.res === wants[ID[id]].res && same(u.bankImg, bankOf[id]);

console.log("\n-- the list the site ships");
{
  const real = readList(JSON.parse(fs.readFileSync(new URL("../releases.json", import.meta.url), "utf8")));
  check(real.default === "algol" && real.releases.map((r) => r.label).join("|") === "Algol|NM-custom build|JH-custom build", "Algol first and the default, the other two labels exactly as asked");
  check(real.releases.every(isReady) && real.releases.every((r) => r.source.endsWith(`/tree/algol-${r.version}`)), "every entry is ready, its source the tag of its own version");
  // an entry not filled in yet, as a later release's may be
  const blank = { url: null, size: null, sha256: null };
  const notYet = real.releases.map((r) => ({ ...r, status: "placeholder", version: null, identity: null, projectFormat: null, package: blank, resources: blank, bank: blank, source: null, words: null }));
  for (const r of notYet) {
    check(decide({ unit: classify("FM-1_015"), release: r, list: real, said: OKAY }).need.includes("placeholder"), `${r.label}: a placeholder, Install stays off`);
    check(await code(loadFiles(r, get)) === "badfiles", `${r.label}: its files can't be loaded either`);
  }
  const s = setup("FM-1_015"), ins = s.open(), r = notYet[0];
  if (r) check(await code(ins.run({ unit: await ins.identify(), release: r, files: {}, said: OKAY })) === "gate" && !s.unit.updates.length, "run() on a placeholder: refused, nothing sent");
}
console.log("\n-- a list that is wrong");
{
  const half = structuredClone(json.releases[0]); half.bank.sha256 = "TODO";
  check(problems(half).join() === "bank", "ready, with one field missing: not installable");
  const other = structuredClone(json.releases[0]); other.identity = ID.nm;
  check(!isReady(other), "another build's identity: not installable");
  const label = structuredClone(json); label.releases[1].label = "Something";
  check(await code((async () => readList(label))()) !== null, "a label changed: the list is refused");
  const long = structuredClone(json.releases[0]); long.package = put("long.fwsc", makePackage(ID.algol, 6, 0x90001));
  check(await code(loadFiles(long, get)) === "badfiles", "a program one byte longer than the slot: refused");
  const swap = structuredClone(json.releases[1]); swap.bank = json.releases[0].bank;
  check(await code(loadFiles(swap, get)) === "badfiles", "swapped bank: the plain one in the NM build (size and SHA-256 right): refused");
  const swap2 = structuredClone(json.releases[0]); swap2.bank = json.releases[1].bank;
  check(await code(loadFiles(swap2, get)) === "badfiles", "swapped bank: the camera one in Algol: refused");
  const swap3 = structuredClone(json.releases[0]); swap3.package = json.releases[2].package;
  check(await code(loadFiles(swap3, get)) === "badfiles", "another build's package: refused");
}
console.log("\n-- damaged files");
for (const k of ["package", "resources", "bank"]) {
  const r = json.releases[0], f = r[k], good = server.get(f.url), bad = good.slice(); bad[bad.length - 50] ^= 1;
  server.set(f.url, bad);
  check(await code(loadFiles(r, get)) === "badfiles", `${k}: one byte changed: refused by its SHA-256`);
  const r2 = structuredClone(r); r2[k].sha256 = sha(bad);
  check(await code(loadFiles(r2, get)) === "badfiles", `${k}: the same, its SHA-256 updated too: refused by its own checksum`);
  server.set(f.url, good.subarray(0, 900));
  check(await code(loadFiles(r, get)) === "badfiles", `${k}: cut short: refused`);
  server.delete(f.url);
  check(await code(loadFiles(r, get)) === "loadfail", `${k}: missing: said`);
  server.set(f.url, good);
}
console.log("\n-- the M-Flasher backup");
{
  const t = (b) => { const r = checkBackup(b); return r.ok ? "ok" : r.why; }, B = () => makeBackup(), edit = (f) => { const b = B(); f(b); return b; };
  // fixed values from another program: fm1-base's tools/fm1pkg_make.py (Python), not this page's code, which the made-up
  // backups share. A slip in cipher() or crc16() would otherwise cancel out
  const hex = (b) => Buffer.from(b).toString("hex"), some = Uint8Array.from({ length: 9000 }, (_, i) => (i * 31 + (i >> 8) * 7 + 65) & 255);
  check(hex(cipher(new Uint8Array(96))) === "0f3f7efcd9b264c8b162c48810012346ad5a950b162c79d3a66dfbf6ecf9d3a6072f5ebc59b264c8b162c488102061c2a56bf7cf9e1d1b170f1e1d3a74c9b3661f1f3e7cd9b264c8b162c4883143a74e9c385183274ebd7ad58b376edc991307", "the flash cipher: 96 bytes as the packaging tool gives them");
  check(sha(cipher(some)) === "195fdb4ac49a6406cc771bbe478d95a77ac2283f33404930a1f83cae31b41348" && crc16(some) === 0xD8A7 && crc16(Buffer.from("123456789")) === 0x31C3, "  9,000 bytes too, and CRC-16 (the standard's check value 31C3)");
  check(sha(makeBackup()) === "3a99866209a43685eaadbf2a8cc3609fab8527bd2d6405cb286659a0807c7f7d", "  and the made-up backup itself hasn't moved");
  check(t(B()) === "ok", "a whole backup with stock 015 in it: accepted");
  check(t(B().subarray(1)) === "size" && t(new Uint8Array(0)) === "size", "one byte short, or empty: refused");
  check(t(new Uint8Array(1 << 20).fill(255)) === "notfm1" && t(new Uint8Array(1 << 20)) === "notfm1", "1 MiB of nothing: refused");
  check(t(makeBackup("FM-1_016")) === "v016", "stock 016 inside: refused");
  check(t(makeBackup("FM-1_014")) === "other", "another firmware inside: refused");
  // every felucca-bsp firmware holds its loader's USB name, ota-FM-1_015
  check(t(makeBackup("FM-1_8600", "ota-FM-1_015")) === "other", "one of our older builds inside, the factory settings whole: refused, not taken for 015");
  check(t(makeBackup("FM-1_83010000", "ota-FM-1_015", true)) === "other", "a 1.0 inside, longer than 015's area: another firmware, not 'damaged'");
  check(t(makeBackup("ota-FM-1_015")) === "other" && t(makeBackup("SMK-37_001", "ota-FM-1_015")) === "other", "  only the loader's name in it: refused");
  check(t(makeBackup("FM-1_015", "ota-FM-1_015")) === "ok", "  015's own name beside the loader's: accepted");
  check(t(edit((b) => b.fill(0xFF, 0x93000, 0x94000))) === "settings", "factory settings blank: refused");
  check(t(edit((b) => { b[0x93003] = 0x54; })) === "settings", "their mark wrong by one bit: refused");
  check(t(edit((b) => { b[0x4800] ^= 4; })) === "damaged", "one bit changed in its firmware: refused");
  check(t(edit((b) => b.fill(0xFF, 0xEA000, 0xEB000))) === "voices", "stock sounds blank: refused");
}
console.log("\n-- who may go on");
for (const [text, kind] of [["FM-1_015", "stock"], ["FM-1_016", "v016"], ["FM-1_014", "unknown"], ["FM-1_8300", "ours"], ["FM-1_84010000", "ours"], ["FM-1_8600", "ours"],
  ["FM-1_830", "partial"], ["FM-1_8500", "unknown"], ["FM-1_83001", "unknown"], ["FM-1_10360000", "unknown"], ["FM-1_8000014", "unknown"], ["ota-FM-1_900", "loader"], ["ota-FM-1_016", "otherloader"],
  ["ota-FM-1_015", "otherloader"], ["SMK-37_016", "unknown"]]) check(classify(text).kind === kind, `${text}: ${kind}`);

console.log("\n-- units that must get zero update messages");
for (const text of ["FM-1_016", "FM-1_014", "FM-1_10360000", "FM-1_8000014", "ota-FM-1_016"]) {
  const s = setup(text), ins = s.open(), unit = await ins.identify(), release = list.byId("algol"), files = await loadFiles(release, get);
  const d = decide({ unit, release, list, said: OKAY });
  const c = await code(ins.run({ unit, release, files, said: OKAY }));
  const c2 = await code(ins.repair({ unit, files }));
  check(d.action === null && c === "gate" && c2 === "gate" && s.unit.updates.length === 0 && s.unit.sent.length > 0, `${text}: stopped, ${s.unit.updates.length} update messages (${s.unit.sent.length} identity questions)`);
  // even a program error that skips the decision: upstream's own install() on the page's MIDI access
  const c3 = await code(new Updater(ins.access).install(files.image, "FM-1_83010000"));
  check(c3 !== null && s.unit.updates.length === 0 && (/^ota|_8000014/.test(text) || ins.access.blocked.length > 0), `${text}: the decision skipped on purpose: still 0 (${ins.access.blocked.length} stopped by the guard)`);
}
{
  const s = setup("FM-1_015"), ins = s.open(), unit = await ins.identify();
  s.unit.unplug(); const other = new Unit(s.midi, "FM-1_016");
  const release = list.byId("algol");
  check(await code(ins.run({ unit, release, files: await loadFiles(release, get), said: OKAY })) === "changed" && !other.updates.length, "a 015 swapped for a 016 after Connect: stopped, 0 update messages");
}
{
  const s = setup("FM-1_015"), two = new Unit(s.midi, "FM-1_016"), ins = s.open();
  check(await code(ins.identify()) === "several" && !s.unit.updates.length && !two.updates.length, "two FM-1s plugged in: stopped");
  check(await code(setup("FM-1_015", { port: "Some Keyboard" }).open().identify()) === "notfound", "a port with no usual name isn't asked");
}
console.log("\n-- stock 015: no valid backup, no install");
for (const [what, said] of [["no file", {}], ["a wrong file", { backup: { ok: false, why: "settings" }, backupMine: true }], ["not ticked as this unit's", { backup: { ok: true } }]]) {
  const s = setup("FM-1_015");
  check(await code(go(s.open(), s.unit, "algol", { ...said, projects: true })) === "gate" && !s.unit.updates.length, `${what}: refused, 0 update messages`);
}
console.log("\n-- installs, each with its own bank");
for (const from of ["FM-1_015", "FM-1_8300", "FM-1_8400", "FM-1_8600", ID.old]) for (const id of ["algol", "nm", "jh"]) {
  const s = setup(from), ins = s.open(), c = await code(go(ins, s.unit, id));
  check(c === null && complete(s.unit, id) && ins.journal === null && !ins.access.armed, `${from} -> ${id}: firmware, resources and bank right${c ? ` (${c})` : ""}`);
}
{
  const s = setup("FM-1_015", { fast: false, classic: true }), c = await code(go(s.open(), s.unit, "algol"));
  check(c === null && complete(s.unit, "algol"), "the classic install (Linux, a274e2c): complete");
  check(s.unit.sent.every((d) => d.length < 4096), "  and no message over ALSA's 4096 bytes");
}
console.log("\n-- an older project format");
{
  const now = classify(ID.next), r = list.byId("algol");
  check(compareFormat(now, r, list) === "older" && decide({ unit: now, release: r, list, said: { projects: true } }).need.join() === "downgrade", "going back from format 25 to 24: warned, and stopped until ticked");
  check(decide({ unit: now, release: r, list, said: { projects: true, downgrade: true } }).need.length === 0, "  ticked: goes on");
  check(compareFormat(classify(ID.old), r, list) === "newer", "from format 23 to 24: no warning");
  check(compareFormat(classify("FM-1_8300"), r, list) === "unknown", "a test build: its format can't be known, and the page says so");
  check(decide({ unit: now, release: r, list, said: { downgrade: true } }).need.join() === "projects", "the projects' backup is asked every time");
}
console.log("\n-- the factory settings, and another build than the one on it");
{
  const need = (text, id, said) => decide({ unit: classify(text), release: list.byId(id), list, said }).need.join();
  for (const text of ["FM-1_8600", "FM-1_86000500"]) check(need(text, "jh", { projects: true }) === "settings" && need(text, "jh", { projects: true, settings: true }) === "", `${text}, not in the list: M-VAVE's settings may still be on it, stopped until ticked`);
  check(need(ID.jh, "jh", { projects: true }) === "" && need(ID.old, "algol", { projects: true }) === "", "  a release in the list wrote there already: not asked");
  check(need(ID.jh, "algol", { projects: true }) === "build" && need(ID.jh, "algol", { projects: true, build: true }) === "", "another build than the one on it: stopped until ticked");
  const s = setup("FM-1_8600");
  check(await code(go(s.open(), s.unit, "jh", { projects: true })) === "gate" && !s.unit.updates.length, "  run() without the tick: refused, 0 update messages");
  const l = classify("ota-FM-1_900"), n2 = (said) => decide({ unit: l, release: list.byId("jh"), list, said }).need.join();
  check(n2({ before: "ours" }) === "settings" && n2({ before: "ours", settings: true }) === "", "Finish update after one of these builds: the same tick");
}
console.log("\n-- a cut at each stage, then plugged in again and finished in a new page");
for (const [from, at] of [["FM-1_015", ["check", 2]], ["FM-1_015", ["switch", 1]], ["FM-1_015", ["write", 1]], ["FM-1_015", ["write", 4]], ["FM-1_015", ["write", 7]], ["FM-1_015", ["resources", 2]],
  ["FM-1_015", ["bank", 1]], ["FM-1_015", ["bank", 4]], ["FM-1_8400", ["write", 3]], ["FM-1_8400", ["bank", 2]], [ID.nm, ["write", 3]]]) {
  for (const classic of [false, true]) {
    const s = setup(from, { classic, fast: !classic }), ins = s.open();
    s.unit.cutAt = at;
    const c = await code(go(ins, s.unit, "nm")), kept = s.unit.sectors.size;
    s.unit.unplug(); s.unit.plug();
    const again = s.open(), unit = await again.identify(), release = list.byId("nm");
    const d = decide({ unit, release, list, said: OKAY, journal: again.journal });
    const want = at[0] === "check" ? "install" : ["switch", "write"].includes(at[0]) ? "finish" : "sounds";
    const c2 = await code(go(again, s.unit, "nm"));
    check(c && c !== "gate" && !c.startsWith("uncoded") && d.action === want && c2 === null && complete(s.unit, "nm") && again.journal === null,
      `${from}, cut at ${at.join(" ")}${classic ? ", classic" : ""}: "${c}", ${kept} sectors in, then ${d.action}: complete${c2 ? ` NOT: ${c2}` : ""}`);
  }
}
{
  const s = setup("FM-1_015"), ins = s.open(); s.unit.cutAt = ["write", 3];
  await code(go(ins, s.unit, "nm")); s.unit.unplug(); s.unit.plug();
  const again = s.open(), unit = await again.identify();
  const c = await code(go(again, s.unit, "algol"));
  check(c === null && complete(s.unit, "algol") && again.journal === null, "cut while installing one build, finished with another on purpose: that one is whole");
}
console.log("\n-- Finish update: who may, and what is asked");
{
  const loader = classify("ota-FM-1_900"), algol = list.byId("algol"), need = (said, journal = null, release = algol) => decide({ unit: loader, release, list, said, journal }).need.join();
  const mine = { identity: ID.algol, from: "FM-1_015", stage: "firmware" };
  check(need({}) === "before" && need({}, mine) === "before", "what it ran is asked, also when this browser remembers an update (that may have been another FM-1)");
  check(need({ before: "no" }) === "beforeno" && need({ before: "no" }, mine) === "beforeno", "016, another firmware or not sure: stopped");
  check(need({ before: "stock" }, mine) === "backup" && need({ before: "stock", backup: { ok: false, why: "settings" }, backupMine: true }) === "backup" && need({ before: "stock", backup: { ok: true } }) === "backupmine",
    "015: the backup file itself is checked, a tick isn't enough");
  check(need({ before: "stock", backup: { ok: true }, backupMine: true }) === "" && need({ before: "ours", settings: true }) === "", "  a checked backup, or one of these builds: goes on");
  check(need({ before: "ours", settings: true }, { ...mine, from: ID.next }) === "downgrade" && need({ before: "ours", settings: true, downgrade: true }, { ...mine, from: ID.next }) === "", "it ran a newer format, as far as this browser remembers: warned first");
  for (const id of ["algol", "nm", "jh"]) check(need({ before: "ours", settings: true }, { ...mine, identity: ID.old }, list.byId(id)) === "", `the version that was started has been replaced: ${id} can finish it`);
}
for (const classic of [false, true]) {
  // reproduced in review: started with a release that is only in "previous" by now
  const s = setup("FM-1_015", { classic, fast: !classic }), ins = s.open(); s.unit.cutAt = ["write", 4];
  const was = list.find(ID.late), files = await loadFiles(was, get);
  s.unit.newIdentity = ID.late;
  const c = await code(ins.run({ unit: await ins.identify(), release: was, files, said: OKAY }));
  s.unit.unplug(); s.unit.plug();
  const again = s.open(), c2 = ins.journal.identity === ID.late ? await code(go(again, s.unit, "nm")) : "no journal";
  check(c === "lost" && c2 === null && complete(s.unit, "nm") && again.journal === null, `cut, then the release is replaced: the new one finishes it${classic ? ", classic" : ""}${c2 ? ` NOT: ${c2}` : ""}`);
}
{
  const s = setup("FM-1_015"), ins = s.open(); s.unit.cutAt = ["check", 2];
  await code(go(ins, s.unit, "algol")); s.unit.unplug();
  const other = new Unit(s.midi, "FM-1_016", { wants }); other.loader = true; other.kind = "felucca"; other.programSectors = 6; other.unplug(); other.plug();
  const again = s.open(), c = await code(go(again, other, "algol", {}));
  check(again.journal !== null && c === "gate" && !other.updates.length, "an update remembered from one FM-1, another one waiting: asked, 0 update messages");
  check(await code(go(s.open(), other, "algol", { ...OKAY, before: "no" })) === "gate" && !other.updates.length, "a 016 waiting in update mode, said so: 0 update messages");
}
console.log("\n-- Finish update: whose loader is it");
for (const classic of [false, true]) for (const [kind, from, want, what] of [["ours", "FM-1_015", null, "our loader: finished"], ["felucca", "FM-1_015", "otherloader", "another firmware's, smaller slot, no check of its own (would cut ours short)"],
  ["feluccaBig", "FM-1_015", "otherloader", "another firmware's, our slot, no check"], ["bigger", "FM-1_015", "otherloader", "another's with a bigger slot"], ["smaller", "FM-1_015", "refused", "a checking loader with a smaller slot: it refuses by itself"],
  ["felucca", "FM-1_016", "otherloader", "016 under another firmware's loader, the question answered wrongly"], ["ours", "FM-1_016", "refused", "016 under our own loader, the question answered wrongly: it refuses"]]) {
  const s = setup(from, { classic, fast: !classic, kind }); s.unit.loader = true; s.unit.unplug(); s.unit.plug();
  const ins = s.open(), c = await code(go(ins, s.unit, "algol"));
  check(c === want && (want ? s.unit.erased === 0 && s.unit.sectors.size === 0 && s.unit.loader && ins.journal?.stage !== "sounds" : complete(s.unit, "algol")), `${what}${classic ? ", classic" : ""}: ${c || "complete"}, ${s.unit.erased} sectors erased`);
}
{
  // what the test is there for: the same loader without it
  const s = setup("FM-1_015", { kind: "felucca" }); s.unit.loader = true; s.unit.newIdentity = ID.algol; s.unit.unplug(); s.unit.plug();
  const files = await loadFiles(list.byId("algol"), get), ok = await new Updater(s.midi).resume(files.image, () => {}, ID.algol);
  check(ok === true && s.unit.sectors.size === 5, "  without the test, the pretend loader writes 5 of 6 sectors and says it's done: the fault is in the simulation too");
  const t = setup("FM-1_015"); t.unit.loader = true; t.unit.unplug(); t.unit.plug(); t.unit.ask(0x5400, 4096, () => {});
  check(await code(go(t.open(), t.unit, "algol")) === null && complete(t.unit, "algol"), "our loader still asking for a sector from before the cut: waited for, then finished");
  const g = setup("FM-1_015"); g.unit.loader = true; g.unit.unplug(); g.unit.plug();
  const send = g.unit.rx.bind(g.unit); let n = 0; g.unit.rx = (d) => { if (d.join() === "240,34,36,53,127,247" && ++n === 1) setTimeout(() => g.unit.unplug(), 3000); send(d); };
  check(await code(go(g.open(), g.unit, "algol")) === "lost" && g.unit.erased === 0, "the cable out during the test: lost, not taken for a refusal");
  const im = logicalImage(server.get("firmware/algol.fwsc")), o = oversized(im);
  check(appHead(im).length === 0x8F25B && appHead(o.image).length === 0x91000 && im.filter((b, i) => b !== o.image[i]).length <= 8, "the test package: only its program's length and that head's checksum differ");
}
console.log("\n-- Repair sounds");
{
  const s = setup(ID.nm), ins = s.open(); s.unit.bankImg = PLAIN;
  const unit = await ins.identify(), release = ins.repairRelease(unit), before = s.unit.sent.length;
  check(release.id === "nm", "the release is the one the FM-1 runs, whatever the dropdown says");
  const c = await code(ins.repair({ unit, files: await loadFiles(release, get) }));
  check(c === null && same(s.unit.bankImg, CAMERA) && s.unit.res === wants[ID.nm].res, "the wrong bank replaced by the release's own, resources written");
  check(s.unit.sectors.size === 0 && !s.unit.sent.slice(before).some((d) => d[1] === 0x22), "no firmware written");
  const t = setup("FM-1_8400"), i2 = t.open(), u2 = await i2.identify();
  check(i2.repairRelease(u2) === null && await code(i2.repair({ unit: u2, files: {} })) === "gate" && !t.unit.updates.length, "a test build: no matching release, refused, nothing sent");
  const p = setup(ID.nm, { playing: true }), i3 = p.open();
  check(await code(i3.repair({ unit: await i3.identify(), files: await loadFiles(release, get) })) === "playing", "while it plays: says to stop it");
}
console.log("\n-- browsers");
{
  const CH = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36", MAC = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/19.0 Safari/605.1.15";
  for (const [what, env, want] of [["Chrome", { ua: CH, midi: true }, "ok"], ["Edge", { ua: CH + " Edg/140.0", midi: true }, "ok"], ["Safari", { ua: MAC }, "safari"], ["iPad as a Mac", { ua: MAC, touch: 5 }, "apple"],
    ["iPhone, Safari", { ua: "Mozilla/5.0 (iPhone; CPU iPhone OS 19_0 like Mac OS X) AppleWebKit/605.1.15 Version/19.0 Mobile Safari/604.1" }, "apple"], ["iPhone, Chrome", { ua: "Mozilla/5.0 (iPhone) AppleWebKit/605.1.15 CriOS/140.0 Mobile Safari/604.1" }, "apple"],
    ["Firefox", { ua: "Mozilla/5.0 (Windows NT 10.0; rv:140.0) Gecko/20100101 Firefox/140.0", midi: true }, "firefox"], ["Chrome on Android", { ua: "Mozilla/5.0 (Linux; Android 15) AppleWebKit/537.36 Chrome/140.0 Mobile Safari/537.36", midi: true }, "android"],
    ["Chrome, not https", { ua: CH, secure: false }, "insecure"]]) { const v = browserVerdict(env); check((v.ok ? "ok" : v.why) === want, `${what}: ${want}`); }
}
console.log("\n-- the pages");
{
  const read = (f) => fs.readFileSync(new URL(`../${f}`, import.meta.url), "utf8");
  const walk = (d) => fs.readdirSync(new URL(`../${d}`, import.meta.url), { withFileTypes: true }).flatMap((e) => e.isDirectory() ? walk(`${d}${e.name}/`) : [`${d}${e.name}`]);
  const files = walk(""), text = files.filter((f) => /\.(html|js|json|css|md|mjs)$/.test(f));
  check(/connect-src 'self'/.test(read("index.html")), "the installer page may connect to its own site only (the backup can't be uploaded)");
  const broken = files.filter((f) => /\.html$/.test(f) && !f.startsWith("tools/")).flatMap((f) => [...read(f).matchAll(/(?:href|src)="([^"#:]+)(?:#[^"]*)?"/g)].map((m) => [f, m[1]]))
    .filter(([f, to]) => { const u = new URL(to, new URL(`../${f}`, import.meta.url)); return !fs.existsSync(u); });
  check(broken.length === 0, `every link to the site's own files works${broken.length ? ": " + broken.join("; ") : ""}`);
  check(files.filter((f) => /\.html$/.test(f) && !f.startsWith("tools/")).every((f) => /<meta name="robots" content="noindex">/.test(read(f))), "every page asks search engines to leave it out");
  check(!files.some((f) => /\.(html|css)$/.test(f) && !f.startsWith("tools/") && /(?:(?:href|src)="|url\(["']?)\//.test(read(f))), "no address starts at the server's root: the site works in a subfolder");
  check(/hasn't run on a real FM-1 yet/.test(read("index.html")) === /only been tried against a simulated FM-1/.test(read("recovery.html")), "both pages say the same about what was tried on a real FM-1");
  check(text.every((f) => f.startsWith("tests/") || !/C:[\\/]Users|\/Users\/|\/home\/|\/root\//.test(read(f))), "no home path in any file");
  const site = JSON.parse(read("releases.json")), named = new Set([...site.releases, ...site.previous].flatMap((r) => [r.package.url, r.resources.url, r.bank.url]));
  check(!files.some((f) => /\.(fwsc|bin)$/.test(f) && !named.has(f)), "no package, bank or backup in the site but what releases.json names");
  const rec = read("recovery.html"), stock = rec.slice(rec.indexOf('id="stock"'), rec.indexOf('id="v016"'));
  check(/Restore a backup/.test(stock) && /Don't use .{0,9}Install firmware/.test(stock) && !/Also erase/.test(read("index.html") + read("js/page.js") + rec), "back to 015: Restore a backup, never Install firmware");
  const cr = read("credits.html"), missing = ["Charles Vestal", "Jan Forst", "Leo Kuroshita", "Stellarium", "HYG", "astronexus", "by-sa/4.0", "alexdarek", "licenses/by/4.0", "athousanddetails", "Matthew Cieplak", "Terminus", "Barlow", "licenses/MIT-notices.txt",
    "David Ryan", "Nick Gregorich", "curist", "Henri David", "profikid", "Simon Tokumine", "mwedmark", "Steve Pinkham", "psx-spx", "isaacburkevideo"].filter((x) => !cr.includes(x));
  check(!missing.length, `the credits page names everyone who must be named${missing.length ? ": NOT " + missing.join(", ") : ""}`);
  const mit = read("licenses/MIT-notices.txt"), gone = ["Emilie Gillet", "Robin Schmidt", "Branislav", "Matt Estela", "digisophie contributors", "2025 Charles Vestal", "2026 Charles Vestal"].filter((x) => !mit.includes(x));
  check(!gone.length && mit.split("Permission is hereby granted").length === 5, `the MIT notices: whole${gone.length ? ": NOT " + gone.join(", ") : ""}`);
  // the words files: named by their own fingerprint (base/tools/gen_words.py), and each released build's is here
  const words = files.filter((f) => f.startsWith("words/")), out = [...site.releases, ...site.previous].filter((r) => r.status === "ready");
  check(words.length > 0 && words.every((f) => f === `words/${sha(fs.readFileSync(new URL(`../${f}`, import.meta.url))).slice(0, 10)}.json`), "the screen reader's words files: each is what its name says");
  check(out.every((r) => words.includes(r.words)), "  and every released build's is there");
}
console.log(`\n${fails ? `${fails} of ${count} FAILED` : `all ${count} checks passed`}`);
process.exit(fails ? 1 : 0);
