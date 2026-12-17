// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// releases.json (the list of versions that drives the page) and the checks on the files it names. The bank is part of
// the release: nothing in the page lets the user choose one.

import { productOf, logicalImage, checkUfw, ufwEntries, sha256hex } from "./lib/fm1pkg.js";
import { hasLoader, resPayload } from "./lib/fm1ota.js";
import { appHead, SLOT } from "./apphead.js";
import { parseHeader, crc32, isFactory, BANK_HDR } from "./lib/loom_samples.js";

// our builds, by the first two digits of their identity. sounds: whether the build's bank must hold the camera sounds
// ("ps ..." entries). A bank swapped in releases.json passes its size and SHA-256 there, so its contents are checked too:
// the NM build takes the other bank without a word and its camera sounds go silent.
export const BUILDS = {
  "83": { id: "algol", label: "Algol", camera: false },
  "84": { id: "nm", label: "NM-custom build", camera: true },
  "86": { id: "jh", label: "JH-custom build", camera: false },
};
const IDENTITY = /^FM-1_(83|84|86)\d{6}$/;         // a release build's: the prefix and XXYYZZ (a test build's: 00)
const APP_END = 0x94000;

export const buildOf = (identity) => { const m = /^FM-1_(83|84|86)/.exec(identity || ""); return m ? BUILDS[m[1]] : null; };

const isFile = (f) => !!f && typeof f.url === "string" && /^firmware\/[A-Za-z0-9._-]+$/.test(f.url) &&
  Number.isInteger(f.size) && f.size > 0 && /^[0-9a-f]{64}$/.test(f.sha256 || "");

// what is wrong with an entry that says it is ready ([]: nothing)
export function problems(r) {
  const bad = [];
  if (r.status !== "ready") return [`status is "${r.status}"`];
  if (!IDENTITY.test(r.identity || "") || /^FM-1_\d\d000000$/.test(r.identity)) bad.push("identity");
  else if (buildOf(r.identity).id !== r.id) bad.push("identity is another build's");
  if (typeof r.version !== "string" || !r.version) bad.push("version");
  if (!Number.isInteger(r.projectFormat)) bad.push("projectFormat");
  for (const k of ["package", "resources", "bank"]) if (!isFile(r[k])) bad.push(k);
  if (!/^https:\/\/\S+$/.test(r.source || "")) bad.push("source");
  return bad;
}
export const isReady = (r) => !!r && problems(r).length === 0;

// the list read and checked -> { releases, byId, find(identity) }; throws on one that can't be used at all
export function readList(json) {
  if (!json || json.schema !== 1 || !Array.isArray(json.releases)) throw new Error("releases.json: not a list this page can read");
  const ids = json.releases.map((r) => r.id), want = Object.values(BUILDS).map((b) => b.id);
  if (ids.length !== want.length || want.some((id) => !ids.includes(id))) throw new Error("releases.json: it must list each build once");
  for (const r of json.releases) {
    const b = Object.values(BUILDS).find((x) => x.id === r.id);
    if (r.label !== b.label) throw new Error(`releases.json: ${r.id} must be labelled "${b.label}"`);
  }
  if (!ids.includes(json.default)) throw new Error("releases.json: the default is not in the list");
  const all = [...json.releases, ...(json.previous || [])];
  return {
    default: json.default, releases: json.releases, all,
    byId: (id) => json.releases.find((r) => r.id === id) || null,
    find: (identity) => all.find((r) => r.identity && r.identity === identity) || null,
  };
}

function fail(detail) { const e = new Error(detail); e.code = "badfiles"; e.detail = detail; return e; }

async function fetchFile(f, what, get) {
  let raw;
  try { raw = await get(f.url); } catch (e) { const x = new Error(`${what}: ${e.message}`); x.code = "loadfail"; throw x; }
  if (raw.length !== f.size) throw fail(`${what}: ${raw.length} bytes, not ${f.size}`);
  if (await sha256hex(raw) !== f.sha256) throw fail(`${what}: its SHA-256 differs`);
  return raw;
}

// a bank's own checks: whole, undamaged, our factory sounds alone, and the right build's
export function checkBank(raw, release) {
  const h = raw.length > BANK_HDR ? parseHeader(raw.subarray(0, BANK_HDR)) : null;
  if (!h || !h.count || raw.length !== BANK_HDR + h.dataLen || crc32(raw.subarray(BANK_HDR)) !== h.crc) throw fail("sounds: damaged");
  if (!h.entries.every(isFactory)) throw fail("sounds: not a factory set");
  if (h.entries.some((e) => e.name.startsWith("ps ")) !== buildOf(release.identity).camera) throw fail("sounds: another build's");
}

// get(url) -> bytes. The three files of a release, each checked before anything is sent -> { image, res, bank }
export async function loadFiles(release, get) {
  const bad = problems(release);
  if (bad.length) throw fail(`releases.json: ${bad.join(", ")}`);
  const pkg = await fetchFile(release.package, "firmware", get);
  const res = await fetchFile(release.resources, "resources", get);
  const bank = await fetchFile(release.bank, "sounds", get);
  let image;
  try {
    if (productOf(pkg) !== release.identity) throw new Error(`it is ${productOf(pkg)}, not ${release.identity}`);
    image = logicalImage(pkg);
    checkUfw(image);
    const flash = ufwEntries(image)[0];
    if (!flash || flash.len > APP_END) throw new Error("its program area is too long");
    if (appHead(image).length > SLOT) throw new Error("its program is longer than the slot");
    if (!hasLoader(image)) throw new Error("no update loader in it");
  } catch (e) { throw fail(`firmware: ${e.message}`); }
  try { resPayload(res); } catch (_) { throw fail("resources: damaged"); }
  checkBank(bank, release);
  return { image, res, bank };
}
