// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// The installer page: shows what gate.js decides and what installer.js does. No rule lives here: a button that is
// enabled by mistake runs into the same decide() in installer.js.

import { readList, loadFiles, isReady, buildOf } from "./releases.js";
import { decide, compareFormat, olderThanStarted, maybeSettings, otherBuild, browserVerdict } from "./gate.js";
import { checkBackup } from "./backupfile.js";
import { Installer } from "./installer.js";

const $ = (id) => document.getElementById(id);
const show = (id, on) => { $(id).hidden = !on; };
const TICKS = ["t-mine", "t-projects", "t-older", "t-settings", "t-build"], BEFORE = ["ours", "stock", "no"];   // (BEFORE: what a waiting FM-1 ran, b-...)

// ---------------------------------------------------------------- the words
const BROWSER = {
  apple: "iPhones and iPads can't do this: their browsers can't talk to the FM-1. Open this page on a Windows or Mac computer, in Chrome or Edge.",
  safari: "Safari can't talk to the FM-1. Open this page in Chrome or Edge on this computer.",
  firefox: "Firefox hasn't been tried with this page. Open it in Chrome or Edge on this computer.",
  android: "This hasn't been tried on phones or tablets. Open this page on a Windows or Mac computer, in Chrome or Edge.",
  insecure: "The browser only allows this on a secure address. Open the page by its https:// link.",
  nomidi: "This browser can't talk to the FM-1. Open this page in Chrome or Edge on a Windows or Mac computer.",
};
const ASKED = "Nothing was sent to your FM-1, apart from asking what it is.";
const REFUSED = {                                  // [what, why, what to do (a link)]
  v016: ["This FM-1 runs M-VAVE's firmware 016. These builds can't be installed over it.",
    `016 fills memory that they leave alone, and an attempt would leave the FM-1 stuck in update mode. So the page stops here. ${ASKED} It works as before.`, "recovery.html#v016"],
  unknown: ["This page doesn't know the firmware on this FM-1, so it stops here.",
    `It only goes on from M-VAVE's 015 or from one of these builds. ${ASKED} If you have a full backup of it with 015, put that back first.`, "recovery.html#stock"],
  otherloader: ["This FM-1 is waiting in the update mode of another firmware.", `Finish that update with the program that started it. ${ASKED}`, "recovery.html"],
  partial: ["The FM-1 only gave part of its name.", "Unplug it, plug it in again and press Find my FM-1.", null],
};
const BACKUP = {
  size: "That isn't a full backup: it has to be exactly 1,048,576 bytes. In M-Flasher, choose “Back up the whole flash”, then pick the .bin file here.",
  notfm1: "That file doesn't hold an FM-1's firmware. Pick the .bin file M-Flasher made from this FM-1.",
  damaged: "That backup is damaged: its firmware doesn't match its own checksum. Make it again.",
  v016: "That backup holds firmware 016, not 015. It can't bring 015 back.",
  other: "That backup doesn't hold M-VAVE's 015. You need the one made while the FM-1 still ran 015.",
  settings: "The factory settings are missing from that backup: something has written over them already. Look for an older backup of this FM-1. Without one, stop here.",
  voices: "M-VAVE's sounds are missing from that backup. Look for an older backup of this FM-1. Without one, stop here.",
};
const STEP = {
  test: "Checking that this FM-1 can take the update. Nothing is written yet. This takes up to a minute.",
  check: "The FM-1 is checking the new version. Nothing is written yet.", switch: "The FM-1 is restarting into update mode.",
  write: "Writing. Don't unplug it.", restart: "Written. The FM-1 is restarting.", resources: "Writing the cymbals and fonts.",
  bank: "Writing the sounds.", verify: "Checking that everything arrived.",
};
const AGAIN = " Plug it in again and press Find my FM-1. The page then shows how to go on.";
const PARTLY = " Press Find my FM-1, then Finish update.";
const OTHERLOADER = "This FM-1 is in the update mode of another firmware, which can't take these builds whole. Nothing was written. Finish that update with the program that started it, or restore a full backup with M-Flasher: see “What to do if something goes wrong” at the top.";
const ERROR = {
  denied: "The browser didn't let this page use MIDI. Allow it in the site settings, next to the address, and try again.",
  notfound: "No FM-1 found. Is it switched on? Does the cable carry data, not only power? Close other apps and tabs that use MIDI, then try again.",
  several: "More than one FM-1 is connected. Leave only the one you want to update plugged in.",
  changed: "This isn't the FM-1 that was found before. Press Find my FM-1 again. Nothing was sent.",
  gate: "That can't be done yet. Nothing was sent.",
  busy: "Something is already running.",
  loadfail: "The files for this version didn't load. Check the internet connection and try again. Nothing was sent to the FM-1.",
  badfiles: "The files for this version aren't right, so nothing was sent to the FM-1. Reload the page. If it happens again, tell the person who sent you the link.",
  lost: `The connection to the FM-1 was lost.${AGAIN}`,
  stopped: `The FM-1 stopped answering.${AGAIN}`,
  refused: "The FM-1 stopped the update by itself. If it ever ran firmware 016, these builds can't go on it: it needs M-Flasher and a full backup. Otherwise, unplug it, plug it in again and press Find my FM-1.",
  noloader: `The FM-1 didn't come back in update mode.${AGAIN}`,
  noreturn: "The FM-1 didn't come back. Switch it off and on, then press Find my FM-1.",
  otherloader: OTHERLOADER, foreign: OTHERLOADER,
  mismatch: "It was written, but the FM-1 now gives another name than expected. Press Find my FM-1 to see which.",
  playing: `The firmware is in place, but not all the sounds are: the FM-1 is playing. Stop it.${PARTLY}`,
  resources: `The firmware is in place, but the cymbals and fonts weren't written.${PARTLY}`,
  bank: `The firmware is in place, but not all the sounds are.${PARTLY}`,
};
// the same ends of Repair sounds: no update is under way, so there is none to finish
const REPAIR = " Press Find my FM-1, then Repair sounds again.";
const REPAIR_ERROR = {
  playing: `Not all the sounds were written: the FM-1 is playing. Stop it.${REPAIR}`,
  resources: `The cymbals and fonts weren't written.${REPAIR}`, bank: `Not all the sounds were written.${REPAIR}`,
  lost: `The connection to the FM-1 was lost. Plug it in again.${REPAIR}`,
};
const NEED = {
  placeholder: "Off: this version isn't released yet.", connect: "First find your FM-1 (step 2).",
  backup: "First choose this FM-1's full backup (step 3).", backupmine: "First confirm whose backup it is (step 3).",
  projects: "First save your projects, or tick that there is nothing to keep (step 3).",
  settings: "First read and tick the note about M-VAVE's factory settings (step 3).", build: "First read and tick the note about the other build, or choose the one on this FM-1 (step 3).",
  downgrade: "First read and tick the warning about older projects (step 3).", before: "First say what this FM-1 ran before (step 3).",
  beforeno: "Off: these builds can't be put on that FM-1 from this page (step 3).",
};

// ---------------------------------------------------------------- the state
let list = null, ins = null, unit = null, backup = null, running = false, looking = false, chosen = false;     // (chosen: by the user)
const verdict = browserVerdict({ ua: navigator.userAgent, touch: navigator.maxTouchPoints, midi: !!navigator.requestMIDIAccess, secure: window.isSecureContext });
const release = () => (list ? list.byId($("version").value) : null);
const said = () => ({ backup, backupMine: $("t-mine").checked, projects: $("t-projects").checked, downgrade: $("t-older").checked, settings: $("t-settings").checked, build: $("t-build").checked, before: BEFORE.find((b) => $(`b-${b}`).checked) || null });

function log(t) { $("log").append(`${t}\n`); $("log").scrollTop = $("log").scrollHeight; show("logbox", true); }
const logError = (e) => log(`${(e && e.code) || "error"}: ${(e && (e.detail || e.message)) || e}`);
const star = (id, on) => $(id).classList.toggle("done", !!on);
function name(el, text, code) {
  el.textContent = `${text} `;
  if (code) { const s = document.createElement("samp"); s.textContent = code; el.append(s); }
}
function para(text, strong) {
  const p = document.createElement("p"), x = strong ? p.appendChild(document.createElement("b")) : p;
  x.textContent = text;
  return p;
}
function link(text, href) { const a = document.createElement("a"); a.href = href; a.textContent = text; return a; }

function nowName() {
  if (unit.kind === "stock") return "M-VAVE's firmware 015";
  if (unit.kind === "v016") return "M-VAVE's firmware 016";
  if (unit.kind === "loader") return "Waiting in update mode";
  if (unit.kind !== "ours") return "Other firmware";
  const r = list.find(unit.text);
  return r ? `${r.label} ${r.version}` : `${unit.build.label}, ${unit.test ? "a test build" : "a version not in this list"}`;
}

// what this browser remembers of an update it started: a hint only, it can't know which FM-1 that was
function startedText(journal, r) {
  const was = list.find(journal.identity), b = buildOf(journal.identity);
  if (!b) return "";
  const what = was ? `${was.label} ${was.version}` : b.label, offered = list.byId(b.id);
  return `The last update started in this browser was to ${what}. ` + (r && r.id !== b.id ? `You have chosen ${r.label} now. If this is the same FM-1 and you want ${b.label}, choose it in step 1.` :
    offered && isReady(offered) && offered.identity !== journal.identity ? `${offered.label} ${offered.version} has replaced it and can finish the update.` : "It may have been another FM-1.");
}

// ---------------------------------------------------------------- the page from the state
function render() {
  const r = release(), ready = isReady(r), journal = ins && ins.journal;
  if (r) {
    $("about").textContent = r.about;
    if (ready) $("facts").replaceChildren(`Version ${r.version}, project format ${r.projectFormat}. `, link("Source code", r.source));
    else $("facts").textContent = "Not released yet. Its source code will be linked here.";
  }
  show("preview", !!list && !list.releases.some(isReady));
  $("version").disabled = !list || running;

  const can = !!unit && ["stock", "ours", "loader"].includes(unit.kind), is = (kind) => can && unit.kind === kind;
  show("names", !!unit);
  if (unit) {
    name($("now"), nowName(), unit.text);
    if (!can) name($("after"), "No change");
    else name($("after"), ready ? `${r.label} ${r.version}` : `${r.label} (not released yet)`, ready ? r.identity : "");
  }
  show("refused", !!unit && !can);
  if (unit && !can) {
    const [what, why, href] = REFUSED[unit.kind];
    $("refused").replaceChildren(para(what, true), para(why), ...(href ? [link("What you can do", href)] : []));
  }

  show("bk-none", !can);
  $("bk-none").textContent = unit && !can ? "Nothing to do here: this FM-1 can't be updated from this page (step 2)." : "What to back up depends on what your FM-1 runs. Connect it first.";
  const before = is("loader") ? said().before : null, format = is("ours") ? compareFormat(unit, r, list) : null;
  show("bk-loader", is("loader")); show("bk-started", is("loader") && !!journal);
  if (is("loader") && journal) $("bk-started").textContent = startedText(journal, r);
  show("bk-016", before === "no"); show("bk-late", before === "stock");
  show("bk-stock", is("stock")); show("bk-file", is("stock") || before === "stock"); show("bk-ours", is("ours"));
  show("older", format === "older" || (before === "ours" && !!r && olderThanStarted(journal, r, list))); show("unsure", format === "unknown");
  const other = is("ours") && otherBuild(unit, r);
  show("settings", (is("ours") && maybeSettings(unit, list)) || before === "ours"); show("build", other);
  if (other) $("buildsaid").textContent = `This FM-1 runs ${unit.build.label}. You chose ${r.label}.`;
  if (is("ours")) $("bk-link").href = `backup/${unit.build.id}/index.html`;
  show("mine", !!backup && backup.ok);

  const d = list ? decide({ unit, release: r, list, said: said(), journal }) : { action: null, need: ["connect"] };
  const finishing = d.action === "finish" || d.action === "sounds";
  $("h4").textContent = finishing ? "Finish update" : "Install";
  $("go").textContent = finishing ? "Finish update" : `Install ${r ? r.label : "Algol"}`;
  $("go").disabled = running || !verdict.ok || !d.action || d.need.length > 0;
  $("why").textContent = running ? "" : NEED[d.need[0]] || (unit && !can ? "Off: this FM-1 can't be updated from this page (step 2)." : "");
  $("find").disabled = running || !verdict.ok || !list;

  const fix = ins && unit ? ins.repairRelease(unit) : null;
  $("repair").disabled = running || !verdict.ok || !isReady(fix);
  $("repairwhy").textContent = running ? "" : isReady(fix) ? `For ${fix.label} ${fix.version}, which this FM-1 runs.` : !unit ? "First find your FM-1 (step 2)." :
    unit.kind === "ours" ? "This FM-1 runs a build that isn't in this list, so the page can't tell which sounds belong to it. Install a version from the list instead." :
      "Only for an FM-1 that runs one of these builds.";

  star("s1", ready); star("s2", can);
  star("s3", can && !d.need.some((n) => ["backup", "backupmine", "projects", "settings", "build", "downgrade", "before", "beforeno"].includes(n)));
}

// ---------------------------------------------------------------- finding the FM-1
async function connect() {
  if (ins) return;
  let access;
  try { access = await navigator.requestMIDIAccess({ sysex: true }); }
  catch (_) { const e = new Error("MIDI not allowed"); e.code = "denied"; throw e; }
  ins = new Installer(access, list, { store: window.localStorage, log, onStep: (k, pct) => {
    if (k === "done") return;
    $("status").textContent = STEP[k] + (pct == null ? "" : ` ${Math.round(pct / 10) * 10}%`);
    if (pct == null) $("bar").removeAttribute("value"); else $("bar").value = pct;
  } });
  // a cable in or out: what was found may not be true any more
  access.onstatechange = () => {
    if (running || looking || !unit || ins.present()) return;
    unit = null;
    $("found").textContent = "The FM-1 was unplugged. Press Find my FM-1 when it's back.";
    render();
  };
}

function offerPorts() {
  const names = ins ? ins.otherPorts() : [];
  $("ports").replaceChildren(...names.map((n) => {
    const li = document.createElement("li"), b = document.createElement("button"), s = document.createElement("span");
    b.type = "button"; b.className = "quiet"; b.textContent = "Try"; b.setAttribute("aria-label", `Try ${n}`);
    s.textContent = n;
    b.addEventListener("click", () => { ins.pick(n); find(); });
    li.append(b, s);
    return li;
  }));
  show("others", names.length > 0);
}

async function find() {
  if (running || looking) return;
  looking = true; unit = null; backup = null;
  for (const id of [...TICKS, ...BEFORE.map((b) => `b-${b}`)]) $(id).checked = false;              // (another FM-1, perhaps: all asked again)
  $("backupfile").value = ""; $("backupsaid").textContent = ""; $("status").textContent = "";
  show("alertbox", false); show("others", false); star("s4", false);
  $("found").textContent = "Looking for it…";
  render();
  $("find").disabled = true;
  try {
    await connect();
    unit = await ins.identify();
    $("found").textContent = "";
    log(`found ${unit.text}`);
    // an update this browser started, perhaps on it: its build chosen again (the version offered now: it may be a newer one)
    const j = ins.journal, b = j && buildOf(j.identity);
    if (b && (unit.kind === "loader" || (unit.text === j.identity && list.byId(b.id).identity === j.identity))) $("version").value = b.id;
    else if (unit.kind === "ours" && !chosen) $("version").value = unit.build.id;           // (its own build, not the page's default)
  } catch (e) {
    $("found").textContent = ERROR[e.code] || "Something unexpected happened. Reload the page and try again.";
    logError(e);
    if (e.code === "notfound") offerPorts();
  }
  looking = false;
  render();
}

// ---------------------------------------------------------------- install, finish, repair
async function fetchBytes(url) {
  const a = await fetch(url, { cache: "no-store" });
  if (!a.ok) throw new Error(`HTTP ${a.status}`);
  return new Uint8Array(await a.arrayBuffer());
}
async function work(r, done, f, errors = ERROR) {
  running = true;
  show("alertbox", false); show("bar", true); $("bar").removeAttribute("value"); star("s4", false);
  $("status").textContent = "Loading and checking the files.";
  render();
  let lock = null, ok = false;
  try { lock = await navigator.wakeLock.request("screen"); } catch (_) { /* not everywhere */ }
  try { await f(await loadFiles(r, fetchBytes)); ok = true; } catch (e) {
    $("alert").textContent = errors[e && e.code] || "Something unexpected happened. Press Find my FM-1 to see where things stand.";
    $("status").textContent = "";
    show("alertbox", true);
    logError(e);
  }
  if (lock) lock.release().catch(() => {});
  running = false; unit = null;
  show("bar", false);
  if (ok) {
    $("status").textContent = done;
    star("s4", true);
    try { unit = await ins.identify(); } catch (_) { /* unplugged already */ }
  } else $("found").textContent = "Press Find my FM-1 to see where things stand.";
  render();
}

// ---------------------------------------------------------------- the controls
window.addEventListener("beforeunload", (e) => { if (running) { e.preventDefault(); e.returnValue = ""; } });
$("find").addEventListener("click", find);
$("version").addEventListener("change", () => { chosen = true; $("t-older").checked = $("t-build").checked = false; render(); });
for (const id of [...TICKS, ...BEFORE.map((b) => `b-${b}`)]) $(id).addEventListener("change", render);
$("backupfile").addEventListener("change", async (e) => {
  backup = null;
  $("t-mine").checked = false;
  const f = e.target.files[0];
  if (f) {
    $("backupsaid").textContent = "Checking it…";
    try { backup = f.size === 0x100000 ? checkBackup(new Uint8Array(await f.arrayBuffer())) : { ok: false, why: "size" }; }
    catch (_) { backup = { ok: false, why: "notfm1" }; }
    $("backupsaid").textContent = `${f.name}: ` + (!backup.ok ? BACKUP[backup.why] : "a whole backup, with M-VAVE's 015 and its factory settings in it." +
      (backup.known ? "" : " It's a copy of 015 this page hasn't met before. That can be fine, but be sure the FM-1 ran M-VAVE's own firmware when you made it."));
  } else $("backupsaid").textContent = "";
  render();
});
$("go").addEventListener("click", () => {
  const r = release(), u = unit, s = said();
  if (r && u && !running) work(r, `Done. Your FM-1 now runs ${r.label} ${r.version}, with its sounds. You can unplug it.`, (files) => ins.run({ unit: u, release: r, files, said: s }));
});
$("repair").addEventListener("click", () => {
  const u = unit, r = ins && ins.repairRelease(u);
  if (r && !running) work(r, "Done. The sounds are written again.", (files) => ins.repair({ unit: u, files }), { ...ERROR, ...REPAIR_ERROR });
});

if (!verdict.ok) { $("browser").textContent = BROWSER[verdict.why]; show("browser", true); }
try {
  const a = await fetch("releases.json", { cache: "no-store" });
  if (!a.ok) throw new Error(`HTTP ${a.status}`);
  list = readList(await a.json());
  $("version").replaceChildren(...list.releases.map((r) => { const o = document.createElement("option"); o.value = r.id; o.textContent = r.label; return o; }));
  $("version").value = list.default;
} catch (e) { $("about").textContent = "The list of versions didn't load. Reload the page."; log(String(e.message)); }
render();
