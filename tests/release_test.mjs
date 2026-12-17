// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// The files the site really ships, installed on a simulated FM-1:   node tests/release_test.mjs [OLDER.fwsc]
// OLDER: a package of one of these builds that the FM-1 is said to run. Its program is put on the simulated flash first, so
// only the sectors that differ are written, as on a real one. Without it the FM-1 starts as a test build with a blank program.
import fs from "fs";
import { virtualClock, FakeMidi, Unit } from "./sim.mjs";
import { readList, loadFiles, isReady } from "../js/releases.js";
import { classify, compareFormat } from "../js/gate.js";
import { Installer } from "../js/installer.js";
import { appHead } from "../js/apphead.js";
import { productOf, logicalImage, ufwEntries } from "../js/lib/fm1pkg.js";
import { crc32, resPayload } from "../js/lib/fm1ota.js";
import { parseHeader, BANK_HDR } from "../js/lib/loom_samples.js";

virtualClock();
let fails = 0, count = 0;
const check = (ok, msg) => { count++; if (!ok) fails++; console.log(`${ok ? "ok  " : "FAIL"} ${msg}`); };
const code = async (p) => { try { await p; return null; } catch (e) { return e.code || `uncoded: ${e.stack}`; } };
const at = (f) => new URL(`../${f}`, import.meta.url), get = async (f) => new Uint8Array(fs.readFileSync(at(f)));
const SECTORS = 144, SAID = { projects: true, settings: true, build: true, before: "ours" };                   // 0x4000 to 0x94000
const program = (image) => { const o = ufwEntries(image)[0].off + 0x4000; return [...Array(SECTORS).keys()].map((k) => crc32(image.subarray(o + k * 4096, o + k * 4096 + 4096))); };
const same = (a, b) => !!a && a.length === b.length && a.every((x, i) => x === b[i]);

const list = readList(JSON.parse(fs.readFileSync(at("releases.json"), "utf8"))), files = {}, wants = {};
console.log("-- the files");
for (const r of list.releases) {
  check(isReady(r), `${r.label} ${r.version}: its entry is complete`);
  const bad = await code((async () => { files[r.id] = await loadFiles(r, get); })());
  check(bad === null, `  sizes, SHA-256, identity, checksums and the bank's kind: right${bad ? ` (${bad})` : ""}`);
  if (bad) continue;
  wants[r.identity] = { res: resPayload(files[r.id].res).crc };
  const h = parseHeader(files[r.id].bank.subarray(0, BANK_HDR));
  console.log(`     ${r.identity}, program 0x${appHead(files[r.id].image).length.toString(16)}, ${h.entries.length} sounds: ${h.entries.map((e) => e.name).join(", ")}`);
}

const older = process.argv[2] ? new Uint8Array(fs.readFileSync(process.argv[2])) : null;
const from = older ? productOf(older) : "FM-1_8300", start = older ? program(logicalImage(older)) : [];
function setup(opt = {}) {
  const midi = new FakeMidi(), unit = new Unit(midi, from, { wants, ...opt }), mem = new Map();
  unit.programSectors = SECTORS;
  start.forEach((c, k) => unit.sectors.set(k, c));
  const store = { getItem: (k) => mem.get(k) ?? null, setItem: (k, v) => mem.set(k, v), removeItem: (k) => mem.delete(k) };
  return { unit, open: () => new Installer(midi, list, { store, classic: !!opt.classic }) };
}
const run = async (ins, unit, r) => { unit.newIdentity = r.identity; return ins.run({ unit: await ins.identify(), release: r, files: files[r.id], said: SAID }); };
const whole = (u, r) => !u.loader && u.identity === r.identity && same([...Array(SECTORS).keys()].map((k) => u.sectors.get(k)), program(files[r.id].image)) &&
  u.res === wants[r.identity].res && same(u.bankImg, files[r.id].bank);

console.log(`\n-- from ${from}${older ? " (the package given)" : ""}`);
check(classify(from).kind === "ours", `${from} is one of these builds: no M-Flasher backup is asked`);
for (const r of list.releases) for (const classic of [false, true]) {
  const how = classic ? "classic (Linux)" : "fast (Windows, Mac)", differ = program(files[r.id].image).filter((c, k) => c !== start[k]).length;
  const s = setup({ classic, fast: !classic }), ins = s.open(), c = await code(run(ins, s.unit, r));
  check(c === null && whole(s.unit, r) && ins.journal === null, `${from} -> ${r.label} ${r.version}, ${how}: program, resources and sounds are the release's, ${s.unit.erased} sectors written${c ? ` (${c})` : ""}`);
  if (!classic) check(s.unit.erased === differ, `  only the ${differ} of ${SECTORS} that differ`);
  for (const n of [2, Math.floor(differ / 2), differ]) {
    const t = setup({ classic, fast: !classic }), a = t.open(); t.unit.cutAt = ["write", n];
    const c1 = await code(run(a, t.unit, r)), name = t.unit.loader;
    t.unit.unplug(); t.unit.plug();
    const b = t.open(), u = await b.identify(), c2 = await code(run(b, t.unit, r));
    check(c1 === "lost" && name && u.kind === "loader" && c2 === null && whole(t.unit, r) && b.journal === null, `  cable out at sector ${n}, then Finish update: whole${c2 ? ` NOT: ${c2}` : ""}`);
  }
}
{
  const r = list.byId("algol"), s = setup();
  await code(run(s.open(), s.unit, r)); s.unit.erased = 0;
  const c = await code(run(s.open(), s.unit, r));
  check(c === null && s.unit.erased === 0 && whole(s.unit, r), `${r.label} ${r.version} over itself: nothing left to write, done`);
  check(compareFormat(classify(r.identity), r, list) === "same", "  no warning about older projects");
}
console.log(`\n${fails ? `${fails} of ${count} FAILED` : `all ${count} checks passed`}`);
process.exit(fails ? 1 : 0);
