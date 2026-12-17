// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// Who may be updated, and when. Pure functions: the page shows what decide() says, and the installer asks decide() again
// before it sends anything, so a button enabled by mistake still does nothing.

import { buildOf, isReady } from "./releases.js";
import { isSr, SR_HELLO } from "./lib/fm1ports.js";

// the update loader our packages bring. EVERY firmware built on felucca-bsp uses this name, and some of those loaders would
// write our package cut short: the name lets the page ask further, and installer.js tests the loader before it writes
export const OUR_LOADER = "ota-FM-1_900";

// an identity -> what it is. Only "stock", "ours" and "loader" can go on; the list is short on purpose
export function classify(text) {
  if (text === "FM-1_015") return { kind: "stock", text };
  if (text === "FM-1_016") return { kind: "v016", text };
  if (/^FM-1_(83|84|86)(00|\d{6})$/.test(text)) return { kind: "ours", text, build: buildOf(text), test: text.length === 9 };
  if (/^FM-1_(83|84|86)\d$/.test(text)) return { kind: "partial", text };     // three digits: the whole identity didn't arrive
  if (text === OUR_LOADER) return { kind: "loader", text };
  if (/^ota-/i.test(text)) return { kind: "otherloader", text };
  return { kind: "unknown", text };
}

// the project format the unit's firmware writes: a number, or null (a build not in the list: no way to tell)
export const formatOf = (unit, list) => { const r = unit.kind === "ours" ? list.find(unit.text) : null; return r && Number.isInteger(r.projectFormat) ? r.projectFormat : null; };

// the chosen release's projects against the unit's: "older" (a downgrade), "same", "newer", "unknown", or null (no projects of ours)
export function compareFormat(unit, release, list) {
  if (unit.kind !== "ours") return null;
  const now = formatOf(unit, list);
  if (now === null || !Number.isInteger(release.projectFormat)) return "unknown";
  return release.projectFormat < now ? "older" : release.projectFormat > now ? "newer" : "same";
}

// M-VAVE's factory settings may still be on it: builds from before 1.0 ended below 0x93000, where they are, and these
// builds write that sector. Only a release in the list is known to have written it already
export const maybeSettings = (unit, list) => unit.kind === "ours" && !list.find(unit.text);
// the unit runs one of our builds, and another one was chosen
export const otherBuild = (unit, release) => unit.kind === "ours" && !!release && release.id !== unit.build.id;

function needBackup(said, need) {
  if (!said.backup || !said.backup.ok) need.push("backup");
  else if (!said.backupMine) need.push("backupmine");
}
// an FM-1 in update mode can't say what it ran: the remembered update can, if it is the same FM-1 (then: a warning to tick)
export const olderThanStarted = (journal, release, list) => !!journal && compareFormat(classify(journal.from || ""), release, list) === "older";

// what can happen now -> { action: "install" | "finish" | "sounds" | null, need: [codes] }. "finish": the unit waits in update
// mode; "sounds": the firmware is written and its resources and bank are not (known). need: what stops it, [] when it can go.
//   said: { backup: checkBackup's answer, backupMine, projects, settings, build, downgrade, before }: what the user chose and
//     ticked (settings: the factory settings may be written over; build: another build than the one on it)
//     before: what an FM-1 found in update mode ran until then: "ours", "stock" (015), "no" (016, another one, not sure)
//   journal: { identity, from, stage } the update this browser started and didn't see finish, or null. It belongs to the
//     browser, NOT to the FM-1 that is plugged in (no id tells two units apart), so it never answers a question for the user
export function decide({ unit, release, list, said = {}, journal = null }) {
  const need = [];
  if (!release || !isReady(release)) need.push("placeholder");
  if (!unit) return { action: null, need: [...need, "connect"] };
  if (unit.kind === "loader") {
    if (said.before === "stock") needBackup(said, need);
    else if (said.before !== "ours") need.push(said.before === "no" ? "beforeno" : "before");
    else {
      if (!said.settings) need.push("settings");                 // (which of our builds it ran can't be known here)
      if (release && olderThanStarted(journal, release, list) && !said.downgrade) need.push("downgrade");
    }
    return { action: "finish", need };
  }
  if (unit.kind === "ours") {
    if (journal && journal.identity === unit.text && release && release.identity === unit.text) return { action: "sounds", need };
    if (otherBuild(unit, release) && !said.build) need.push("build");
    if (maybeSettings(unit, list) && !said.settings) need.push("settings");
    if (!said.projects) need.push("projects");
    if (release && compareFormat(unit, release, list) === "older" && !said.downgrade) need.push("downgrade");
    return { action: "install", need };
  }
  if (unit.kind === "stock") {
    needBackup(said, need);
    return { action: "install", need };
  }
  return { action: null, need: [...need, unit.kind] };
}

// ---- the last line: nothing but questions leaves the page until an update is under way
export const WHO = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
const HS = WHO.join();
const HS_FULL = [0xF0, 0x00, 0x32, 0x45, 0x08, 0x00, 0x00, 0x40, 0x00, 0x7E, 0x01, 0xF7].join();
export const isQuestion = (d) => { const a = [...d]; return a.join() === HS || a.join() === HS_FULL || (isSr(a) && a[4] === SR_HELLO && a.length === 7); };

// a MIDIAccess whose outputs pass only identity questions until arm(); blocked: what was stopped
export function guard(access) {
  const wrapped = new WeakMap();
  const g = {
    blocked: [], armed: false,
    arm() { g.armed = true; }, disarm() { g.armed = false; },
    get inputs() { return access.inputs; },
    get outputs() { return new Map([...access.outputs].map(([k, o]) => [k, wrap(o)])); },
  };
  function wrap(o) {
    if (!wrapped.has(o)) wrapped.set(o, {
      get id() { return o.id; }, get name() { return o.name; }, get state() { return o.state; },
      open: () => o.open(),
      send(d) {
        if (!g.armed && !isQuestion(d)) { g.blocked.push([...d]); throw new Error("not a question, and no update is under way"); }
        return o.send(d);
      },
    });
    return wrapped.get(o);
  }
  return g;
}

// ---- the browser: { ok, why }: "apple" (iPhone, iPad), "safari", "firefox", "android", "insecure", "nomidi"
// Only Chrome, Edge and their relatives on a computer are let through: nothing else has been tried with an FM-1.
export function browserVerdict({ ua = "", touch = 0, midi = false, secure = true } = {}) {
  const no = (why) => ({ ok: false, why });
  if (/iPhone|iPad|iPod/.test(ua) || (/Macintosh/.test(ua) && touch > 1)) return no("apple");
  if (/Android/.test(ua)) return no("android");
  if (/Firefox\//.test(ua)) return no("firefox");
  if (/Safari\//.test(ua) && !/Chrome\/|Chromium\//.test(ua)) return no("safari");
  if (!secure) return no("insecure");
  if (!midi) return no("nomidi");
  return { ok: true, linux: /Linux|CrOS/.test(ua) };
}
