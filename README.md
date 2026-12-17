# Algol and friends: an unofficial fork of LOOM-8 for the M-VAVE FM-1

**This is an unofficial fork of [LOOM-8](https://github.com/charlesvestal/fm1-loom) by Charles Vestal.** LOOM-8, its
design, its engines and most of the code here are Charles Vestal's work. Charles Vestal did not make these builds and
does not support them.

**Built with agentic AI assistance.** Jeff Roman directed this fork: the ideas, the choices and the testing on real
FM-1s. The changes to LOOM-8 (code, tests, documents and the installer page) were written with AI agents, mainly
Anthropic's Claude in Claude Code.

**Found a bug? Report it [here](https://github.com/romanjeff/fm1-loom-algol/issues), not to Charles Vestal's project**,
even if it looks like a LOOM-8 bug: it may come from a change made in this fork.

If you want the original, with its own installer, browser emulator and manual, go to
[charlesvestal/fm1-loom](https://github.com/charlesvestal/fm1-loom).

## What differs from LOOM-8

This is release 1.0 (tag `algol-1.0`). It starts from LOOM-8 v0.12.1 (commit `105c70e`). Some later LOOM-8 changes,
mostly fixes, were carried over by hand; most newer LOOM-8 features are not here. Changed or added by Jeff Roman, 2026:

- **Song machine**: whole songs in six styles (hip-hop, new wave, goth, house, trance, techno), with groove, bass and
  chord players.
- **Fugue machine**: a four-voice fugue written by the FM-1 from a seed.
- **Generators**: Euclid, Stars (27 constellations) and Nebula, as players on a track.
- **Sound packs** for the drum kit: Fiber Art (sewing machine, scissors, punch, knitting) and PhotoSynthesis (shutter,
  flash, film advance, rewind).
- **Left out**: the sample and slice engines with your own samples, the phaser, Weave, the large-type setting, Bluetooth
  MIDI and the USB MIDI host. Bluetooth audio stays.
- **Faster clock**: 396 MHz in place of 360, only on an FM-1 with the flash chip it was tried on (ID `856014`). Any other
  FM-1 stays at 360 MHz, where the fullest songs can drop out.
- **Built with the open pi32v2 LLVM compiler**, except the small update loader (JieLi's own compiler).

| In the installer | Build file | Identity | What it has |
| --- | --- | --- | --- |
| **Algol** (the default) | `builds/algol.toml` | `FM-1_83` | Song, fugue; no sound pack |
| **NM-custom build** | `builds/beatnick.toml` | `FM-1_84` | Song, fugue, the PhotoSynthesis pack |
| **JH-custom build** | `builds/deephauser.toml` | `FM-1_86` | Song, fugue, the Fiber Art pack |

All three have the same seven synth engines: knit, rayon, jacquard, bellows, cane, voile and acid.

## Before you install

- **Make a full backup with M-Flasher first.** The first install writes over the factory settings of an FM-1 that runs
  M-VAVE's version 015. No download brings them back: only your own backup does. See `builds/INSTALL_0x94000.md`.
- **Do not install on an FM-1 that runs M-VAVE's version 016.** The update is refused, and the FM-1 can stay in update
  mode.
- The installer needs Chrome or Edge on a computer: <https://romanjeff.github.io/fm1-loom-algol/>.
- You install at your own risk. The source passed its tests on a computer, but when this was written no FM-1 had run
  the 1.0 files yet.

## Build it, read it

- The manual: [docs/MANUAL.md](docs/MANUAL.md). It is LOOM-8's, with this fork's parts added.
- How to rebuild a release: [BUILDING-RELEASES.md](BUILDING-RELEASES.md). `SOURCE_INFO.txt` says what this tree is.
- `base/` is [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
  [felucca-bsp](https://github.com/hugelton/felucca-bsp) by Leo Kuroshita, with changes: `builds/BASE_CHANGES.md`.

## Licence and credits

Each firmware as a whole is **GPL-3.0-only** (`COPYING`). Most files are MPL-2.0 (`LICENSE`); nearly every file says its own
licence. `LICENSING.md` has the details and `CREDITS.md` names everyone whose work is in here, sample by sample.

Not affiliated with or endorsed by Charles Vestal, M-VAVE, JieLi or teenage engineering.
