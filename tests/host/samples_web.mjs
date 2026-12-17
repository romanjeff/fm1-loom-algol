// SPDX-License-Identifier: MPL-2.0
// app/web/samples/loom_samples.js against tools/loom_samples.py (and sampleio.py). Since Fiber Art Task 3b the page
// adds no user samples: it reads the bank's header and writes LOOM-8's sounds (factory.bin) as they are.
//   1. the constants: NFENT (28), NENT, HDR_CAP, HDR_USED, NPART as sampleio.py / loom_samples.py have them
//   2. factoryOnly: an old bank (user samples, then the factory set) -> the image sampleio.factory_only makes
//   3. factoryInstalled: the same answers as loom_samples.factory_installed
//   4. the upload's frames of the factory set: as loom_samples.py sends them
//   node tests/host/samples_web.mjs [PYTHON]
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import * as L from "../../app/web/samples/loom_samples.js";

const PY = process.argv[2] || process.env.PYTHON || "python3";
const dir = mkdtempSync(join(tmpdir(), "loom-samples-"));
let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const py = (code) => execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools"); sys.path.insert(0, "tests/host")\n${code}`],
  { encoding: "utf8", maxBuffer: 1 << 28, stdio: ["ignore", "pipe", "pipe"] });
const pyHex = (code) => Buffer.from(py(code).trim(), "hex");

// 1. the constants
{
  const c = JSON.parse(py(`import json, sampleio as sio, loom_samples as ls
print(json.dumps(dict(NFENT=sio.NFENT, NENT=sio.NENT, HDR_CAP=sio.HDR_CAP, NPART=ls.NPART, E_FACTORY=sio.E_FACTORY,
                      BANK_SIZE=sio.BANK_SIZE, HDR_USED=sio.ENT0 + sio.NENT * sio.ENT)))`));
  check(`the constants agree with sampleio.py / loom_samples.py (NFENT ${L.NFENT}, NENT ${L.NENT}, HDR_CAP ${L.HDR_CAP}, ` +
        `HDR_USED ${L.HDR_USED}, NPART ${L.NPART})`,
        c.NFENT === L.NFENT && L.NFENT === 28 && c.NENT === L.NENT && c.HDR_CAP === L.HDR_CAP && c.NPART === L.NPART &&
        c.E_FACTORY === L.E_FACTORY && c.BANK_SIZE === L.BANK_SIZE && c.HDR_USED === L.HDR_USED && L.HDR_USED === 1184);
  check("no user-sample code left (userBank, build, makeRoom, readWav, BANK_N)",
        !("userBank" in L) && !("build" in L) && !("makeRoom" in L) && !("readWav" in L) && !("BANK_N" in L));
}
// 2. factoryOnly, 3. factoryInstalled, 4. frames
{
  const f = join(dir, "legacy.bin"), g = join(dir, "factory.bin");
  py(`import make_banks, sampleio as sio, loom_samples as ls, gen_samples
open("${f}", "wb").write(sio.user_bank(make_banks.two_users() + gen_samples.bank_set()))
open("${g}", "wb").write(ls.factory_image())`);
  const legacy = new Uint8Array(readFileSync(f)), fimg = new Uint8Array(readFileSync(g));
  const pyOnly = pyHex(`import sampleio as sio; print(sio.factory_only(open("${f}", "rb").read()).hex())`);
  const jsOnly = L.factoryOnly(legacy);
  check(`t_web_factory_only: an old bank (2 user + ${fimg[6]}): the page's factory-only image is sampleio's, byte for byte`,
        Buffer.compare(pyOnly, Buffer.from(jsOnly)) === 0 && jsOnly[6] === fimg[6] && legacy[6] === fimg[6] + 2);
  const answers = (img) => [L.factoryInstalled(img.subarray(0, 64), fimg),
    py(`import loom_samples as ls; print(ls.factory_installed(bytes.fromhex("${Buffer.from(img.subarray(0, 64)).toString("hex")}"), open("${g}", "rb").read()))`).trim() === "True"];
  const other = new Uint8Array(fimg);
  other[12] ^= 1;                                   // (the data's CRC: a set of other bytes)
  const cases = [["the set itself", fimg, true], ["an old bank holding the set and user samples", legacy, false],
    ["its factory entries alone (the data still holds the user samples)", jsOnly, false], ["a set of other bytes", other, false]];
  for (const [what, img, want] of cases) {
    const [js, p] = answers(img);
    check(`t_web_installed: ${what}: ${want ? "installed" : "not"} on both sides`, js === want && p === want);
  }
  const fr = [...L.frames(fimg)].map(([c, a]) => [c, a]);
  const pyFr = JSON.parse(py(`import json, loom_samples as ls
print(json.dumps([[c, a] for c, a, _, _ in ls.frames(open("${g}", "rb").read())]))`));
  check(`the upload's frames of the factory set: as loom_samples.py sends them (${fr.length})`,
        JSON.stringify(fr) === JSON.stringify(pyFr));
}
// findLink: the FM-1's ports as each system names them (a fake FM-1 answers PING; other gear never probed)
{
  const fm1 = (names, opts = {}) => {
    const probed = [];
    const ins = [], outs = [];
    for (const [inName, outName, isFm1] of names) {
      const input = { name: inName, state: "connected", onmidimessage: null, open: async () => { if (opts.busy) throw new Error("busy"); } };
      const output = { name: outName, state: "connected", open: async () => {},
        send: (d) => { probed.push(outName); if (isFm1 && d[4] === 25) setTimeout(() => input.onmidimessage({ data: [0xF0, 0x7D, 0x46, 0x4C, 25, 0, 0xF7] }), 1); } };
      ins.push(input); outs.push(output);
    }
    return { midi: { inputs: new Map(ins.map((p, i) => [i, p])), outputs: new Map(outs.map((p, i) => [i, p])) }, probed };
  };
  const cases = [
    ["macOS: an earlier firmware's name", [["IAC Driver Bus 1", "IAC Driver Bus 1"], ["X0X FM-1", "X0X FM-1", 1]], true],
    ["Windows: the ends named apart", [["LOOM-8 FM-1", "MIDIOUT2 (LOOM-8 FM-1)", 1], ["loopMIDI", "loopMIDI"]], true],
    ["Windows: numbered", [["LOOM-8 FM-1 0", "LOOM-8 FM-1 1", 1], ["Digital Piano", "Digital Piano"]], true],
    ["Windows: USB-MIDI", [["USB-MIDI", "USB-MIDI", 1]], true],
    ["other gear only", [["Digital Piano", "Digital Piano"]], false],
  ];
  for (const [what, names, found] of cases) {
    const { midi, probed } = fm1(names);
    const l = await L.findLink(midi, 50);
    check(`findLink: ${what}`, !!l === found && !probed.some((n) => /IAC|Piano|loopMIDI/.test(n)));
    if (l) l.close();
  }
  const { midi } = fm1([["LOOM-8 FM-1", "LOOM-8 FM-1", 1]], { busy: true });
  check("findLink: a port another app holds is passed over", (await L.findLink(midi, 50)) === null);
}
console.log(bad ? "SAMPLES WEB FAILED" : "samples web: as loom_samples.py");
process.exit(bad ? 1 : 0);
