// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// An update from start to end, on upstream's update protocol (lib/fm1ota.js by Charles Vestal and others, unmodified):
// firmware, then resources, then the release's own bank, then a check that all three are there. What this file adds is
// the refusals (gate.js), one FM-1 at a time, and a journal so that an update cut short can be finished later.

import { Updater, parseFrame, unpack7 } from "./lib/fm1ota.js";
import { oversized } from "./apphead.js";
import { livePorts } from "./lib/fm1ports.js";
import * as bank from "./lib/loom_samples.js";
import { classify, decide, guard, OUR_LOADER, WHO } from "./gate.js";

export function fail(code, detail = "") { const e = new Error(detail || code); e.code = code; e.detail = detail; return e; }
const KEY = "fm1-algol-journal-v1";

const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];
const QUIET = 5500, SILENCE = 7000;       // ms: a loader repeats a question that got no answer after 5 s (ota.c ota_try_ms)

// upstream's updater, which writes to any update loader it finds: ours only to one named as our packages' is and, when an
// FM-1 was found waiting (test = true: nobody knows who put that loader there), only to one that passes refusesOversized()
class OurUpdater extends Updater {
  async write(ota, image, step) {
    if (ota.id.text !== OUR_LOADER) { ota.link.close(); throw fail("otherloader", ota.id.text); }
    if (this.test) {
      step("test");
      let ok = false;
      try { ok = await this.refusesOversized(ota.link, image); } finally { if (!ok) ota.link.close(); }
      if (!ok) throw fail("otherloader", `${ota.id.text} takes a program bigger than our slot: not our loader`);
    }
    return this.last = await super.write(ota, image, step);
  }

  // The name says nothing, so the loader is tested by what it does. Ours refuses a package whose program is longer than its
  // slot, before it erases anything (ldr_core.c ldr_head, -14); felucca-bsp's has no such check, writes as far as its own
  // slot goes and says it's done. So: our package's first 1 KiB and the 32 bytes that head its program, changed to say
  // 4 KiB more than our slot holds. Ours then goes silent. Any other asks for more, and gets no answer: a loader reads and
  // checks the whole package (or its table) before it erases, so nothing is written either way, and it gives up by itself.
  // A loader that passes has a slot no bigger than ours and refuses a package too big for it, so ours can't be cut short.
  async refusesOversized(link, image) {
    const { image: big, at } = oversized(image);
    const asks = (p) => { const f = parseFrame(p); return f && f.cmd === 0x30 && f.body.length === 8 ? f.body : null; };
    // a session from before the cable came out may still be asking: wait until it has given up
    for (let end = Date.now() + 30000, last = Date.now(); Date.now() - last < QUIET;) {
      if (link.lost) throw fail("lost");
      if (Date.now() > end) throw fail("stopped", "the loader never went quiet");
      if (await link.read(500)) last = Date.now();
    }
    let more = false, heard = false;
    const tap = {
      get lost() { return link.lost; }, send: (d) => link.send(d),
      async read(ms) {
        const p = await link.read(ms), b = p && asks(p);
        if (!b) return p;
        const addr = (b[1] | (b[2] << 8) | (b[3] << 16) | (b[4] << 24)) >>> 0, len = b[5] | (b[6] << 8);
        if (addr === at && len === 32) heard = true;
        else if (addr + len > 1024) { more = true; throw fail("more"); }
        return p;
      },
    };
    link.drain();
    if (!link.send(UPGRADE)) throw fail("lost");
    let s;
    try { s = await this.serve(tap, big, 0xF0000000, SILENCE); } catch (e) { if (more) return false; throw e; }
    if (s.lost) throw fail("lost");
    if (!heard) return false;                                    // (it stopped before it saw the length: that proves nothing)
    // silent because it refused, not because the cable or the computer went away: it still says who it is
    for (let t = 0; t < 2; t++) {
      if (!link.send(WHO)) throw fail("lost");
      for (let p; (p = await link.read(1000));) {
        if (asks(p)) return false;
        const u = unpack7(p.slice(1, -1));
        if (u[1] === 0x59 && u[2] === 0x11) { link.drain(); return true; }
      }
    }
    throw fail(link.lost ? "lost" : "stopped");
  }
}

export class Installer {
  // access: a MIDIAccess; list: readList()'s; store: localStorage or the like; onStep(name, percent or null); log(text)
  constructor(access, list, { store, onStep = () => {}, log = () => {}, classic } = {}) {
    Object.assign(this, { list, store, onStep, log, classic });
    this.access = guard(access);
    this.picked = new Set();
    this.busy = false;
  }

  updater() {
    const up = new OurUpdater(this.access, this.log);
    if (this.classic !== undefined) up.classic = this.classic;
    this.picked.forEach((n) => up.allow(n));
    return up;
  }

  // ---- the journal: the update under way, until it is seen to finish
  get journal() {
    try { const j = JSON.parse(this.store.getItem(KEY)); return j && typeof j.identity === "string" ? j : null; } catch (_) { return null; }
  }
  set journal(j) { try { if (j) this.store.setItem(KEY, JSON.stringify(j)); else this.store.removeItem(KEY); } catch (_) { /* private window */ } }

  // ---- the one FM-1 connected -> classify()'s unit; asks its identity and nothing else
  async identify() {
    const up = this.updater(), seen = [];
    const all = (id) => { seen.push(id.text); return false; };
    await up.find(all);
    if (!seen.length && (await up.answering()).length) { up.answered.forEach((n) => this.picked.add(n)); await up.find(all); }
    if (!seen.length) throw fail("notfound");
    // two FM-1s with one port name: upstream's pairing asks the first one twice and never hears the second
    const twice = (ports) => { const n = livePorts(ports).map((p) => p.name || "").filter((x) => up.askable(x)); return new Set(n).size < n.length; };
    if (seen.length > 1 || (twice(this.access.inputs) && twice(this.access.outputs))) throw fail("several", seen.join(", "));
    this.ports = new Set(livePorts(this.access.inputs).map((p) => p.id));
    return classify(seen[0]);
  }
  // no MIDI port that was there at the last identify() has gone since
  present() { const now = new Set(livePorts(this.access.inputs).map((p) => p.id)); return [...(this.ports || [])].every((id) => now.has(id)); }
  // ports the page doesn't ask by itself (a computer may show an FM-1 under another name), and one of them allowed by the user
  otherPorts() { const up = this.updater(); return up.ports().filter((n) => !up.askable(n)); }
  pick(name) { this.picked.add(name); }

  // the same FM-1 as was shown, still the only one
  async still(unit) {
    const now = await this.identify();
    if (now.text !== unit.text) throw fail("changed", now.text);
  }

  async session(work) {
    if (this.busy) throw fail("busy");
    this.busy = true;
    try { return await work(); } finally { this.access.disarm(); this.busy = false; }
  }

  // ---- what the main button does: whatever decide() says, or an error of code "gate"
  run({ unit, release, files, said }) {
    return this.session(async () => {
      const d = decide({ unit, release, list: this.list, said, journal: this.journal });
      if (!d.action || d.need.length || !files) throw fail("gate", d.need.join(", "));
      await this.still(unit);
      if (d.action === "install") await this.install(unit, release, files);
      else if (d.action === "finish") await this.finish(release, files);
      await this.sounds(release, files, false);
      this.journal = null;
      this.onStep("done", 100);
    });
  }

  // step 1 (the running firmware checks the package and starts the loader) and step 2 (the loader writes it)
  async install(unit, release, files) {
    const up = this.updater();
    const dev = await up.find((id) => id.text === unit.text);
    if (!dev) throw fail("notfound");
    this.journal = { identity: release.identity, from: unit.text, stage: "firmware" };
    this.access.arm();
    try { await up.stages(dev, files.image, release.identity, this.progress(files.image)); } finally { up.unwatch(); }
  }

  // the FM-1 waits in update mode: the loader is tested, then only step 2. Any of our packages may finish it, whichever was
  // started: the loader writes the whole program, and skips only what is the same already
  async finish(release, files) {
    const up = this.updater(), j = this.journal;
    up.test = true;
    this.access.arm();
    const step = this.progress(files.image);
    const done = await up.resume(files.image, (k, ...a) => {
      if (k === "mode") this.journal = { identity: release.identity, from: j ? j.from : OUR_LOADER, stage: "firmware" };
      step(k, ...a);
    }, release.identity);
    if (!done) throw fail(up.last && !up.last.lost ? "refused" : "lost");
  }

  // upstream's steps as ours: "check" (nothing written yet), "switch", "write" with its share, "restart"
  progress(image) {
    return (k, a, b, pct) => {
      if (k === "start" || k === "verify") this.onStep("check", null);
      else if (k === "test") this.onStep("test", null);
      else if (k === "loader") this.onStep("switch", null);
      else if (k === "write") this.onStep("write", Math.min(99, pct == null ? Math.round((b * 50) / image.length) : pct));
      else if (k === "reboot") this.onStep("restart", null);
      if (k !== "verify" && k !== "write") this.log(`${k} ${a ?? ""}`);
    };
  }

  // resources and the bank, both the release's own, then the check. force: the bank is written even if it looks right
  async sounds(release, files, force) {
    const product = release.identity, up = this.updater();
    this.access.arm();
    const j = this.journal;
    if (j) this.journal = { ...j, stage: "sounds" };
    this.onStep("resources", 0);
    const code = await up.installRes(files.res, product, (p) => this.onStep("resources", Math.round(p)));
    if (code) throw fail(code === 10 ? "playing" : "resources", String(code));
    const dev = await up.waitFor((id) => id.text === product, 40000);
    if (!dev) throw fail("noreturn");
    dev.link.close();
    const link = new bank.Link(dev.link.input, dev.link.output);
    try {
      this.onStep("bank", 0);
      await link.retry(25, [], 1500, 10);
      if (force || !bank.factoryInstalled(await bank.readHeader(link), files.bank))
        await bank.sendBank(link, files.bank, (f) => this.onStep("bank", Math.round(f * 100)));
      this.onStep("verify", null);
      if (!bank.factoryInstalled(await bank.readHeader(link), files.bank)) throw new Error("what was written did not check");
    } catch (e) {
      throw dev.link.lost ? fail("lost") : fail("bank", e.message);
    } finally { link.close(); }
  }

  // Repair sounds: no firmware is written. The release is the one the FM-1 runs, never the one in the dropdown
  repairRelease(unit) { return unit && unit.kind === "ours" ? this.list.find(unit.text) : null; }
  repair({ unit, files }) {
    return this.session(async () => {
      const release = this.repairRelease(unit);
      if (!release || !files) throw fail("gate", "no release for this build");
      await this.still(unit);
      await this.sounds(release, files, true);
      const j = this.journal;
      if (j && j.identity === release.identity) this.journal = null;
      this.onStep("done", 100);
    });
  }
}
