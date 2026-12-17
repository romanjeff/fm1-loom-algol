// SPDX-License-Identifier: MPL-2.0
// LOOM-8's steps around an install (fm1-base's web/installer.html APP): since 0.8 LOOM-8's own sounds (the kits'
// drums and the sound packs' cores) live in the FM-1's sample bank; since Fiber Art Task 3b (owner, 2026-11-04) the
// bank holds them alone, no user samples. After the install: the bank's header read from the LOOM-8 just started; unless
// it holds this build's set already (its count, data length and data CRC: factoryInstalled), factory.bin is written as
// it is (an earlier set, placeholder cores, an old bank's user samples: replaced; the FM-1 no longer plays user
// samples, so nothing it plays is lost). tools/make_pages.py inlines app/web/samples/loom_samples.js before this and
// wraps both into one expression: ({ before, after }).

const FACTORY_URL = "../samples/factory.bin";
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function fetchFactory() {
  const r = await fetch(FACTORY_URL);
  if (!r.ok) throw new Error(`Couldn't fetch LOOM-8's sounds (HTTP ${r.status}).`);
  return new Uint8Array(await r.arrayBuffer());
}

async function before(midi, ui) {
  try { return { factory: await fetchFactory() }; } catch (e) { ui.log(String(e.message)); return { factory: null }; }
}

async function after(midi, ui, state) {
  if (!state || !state.factory) return;
  let link = null;
  ui.say("Waiting for LOOM-8 to start…");
  for (let t = 0; t < 30 && !link; t++) {                   // (it restarts after the install)
    link = await findLink(midi, 800);
    if (!link) await sleep(1000);
  }
  if (!link) throw new Error("LOOM-8 is installed, but didn't answer for its sounds: add them from the samples page.");
  try {
    ui.say("Checking LOOM-8's sounds…");
    const hdr = await readHeader(link);
    if (factoryInstalled(hdr, state.factory)) { ui.say("LOOM-8 is installed, with its sounds."); return; }
    ui.say("Adding LOOM-8's sounds to the sample bank…");
    await sendBank(link, state.factory, (f) => ui.progress(f * 100));
    ui.progress(100);
    ui.say("LOOM-8 is installed, with its sounds.");
  } finally {
    link.close();
  }
}
