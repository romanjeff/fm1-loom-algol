# Credits

This is an unofficial fork of **[LOOM-8](https://github.com/charlesvestal/fm1-loom) by Charles Vestal**. The people
below made the work it stands on. None of them made or endorsed this fork. Licence details: `LICENSING.md`,
`base/LICENSING.md`, `base/CREDITS.md`, `base/bsp/NOTICE`.

**This fork's own changes were built with agentic AI assistance.** Where a table says "Jeff Roman", the ideas and
direction are Jeff Roman's, and the work was written with AI agents, mainly Anthropic's Claude in Claude Code.

## The firmware

| What | Who | Licence |
| --- | --- | --- |
| LOOM-8: the design, the engines, the sequencer, the pages, the manual | Charles Vestal | GPL-3.0-only as a whole, most files MPL-2.0 |
| LOOM-8's random player (`51c5d61`, `f148eb6`) and the follow modes "harmony" and "chord deg" (`272f977`) | Jan Forst | as LOOM-8 |
| Later LOOM-8 changes carried over by hand | Charles Vestal; playing steps and chords in from a MIDI keyboard (`a0ac0b4`, `d345179`) David Ryan; `6d792ff` Nick Gregorich; `12d8b97` and `969c5c0` curist | as LOOM-8 |
| [fm1-base](https://github.com/charlesvestal/fm1-base) (`base/`) | Charles Vestal, with much of Leo Kuroshita's code | MPL-2.0 |
| Later fm1-base changes carried over by hand | Charles Vestal; Henri David; the second flash chip (`e75b072`) Laurens (@profikid); `0068dfe` Simon Tokumine; `8e361a5` mwedmark | MPL-2.0 |
| [felucca-bsp](https://github.com/hugelton/felucca-bsp) (`base/bsp/`), from [Felucca](https://github.com/hugelton/Felucca) | Leo Kuroshita (@kurogedelic), Hügelton Instruments; the divide-by-zero fix follows one proposed by Steve Pinkham (spinkham) | MPL-2.0 |
| The second core, MIDI clock, packed boot, resource region designs, from [Melodee](https://github.com/keremimo/melodee) | Kerem Kilic (keremimo), Ellic Studio | MPL-2.0 by agreement |
| USB MIDI host (in the source, off in these builds) | Adrien Tibi and Kerem Kilic | MPL-2.0 |
| Bluetooth stack, radio drivers and cache RAM, from [Optimist](https://github.com/w0ts/optimist) | Henri David | MPL-2.0 (offered as GPL-3.0 or MPL-2.0) |
| SBC encoder | Android Open Source Project, Broadcom | Apache-2.0 |
| micro-ecc | Kenneth MacKay | BSD-2-Clause |
| Radio start-up tables and calibration | JieLi (Zhuhai Jieli Technology) AC79 SDK; tables as M-VAVE's version 015 runs them | Apache-2.0 |
| Parts of the web installer, from [fm-static](https://github.com/seajaysec/fm-static) | Chris Farrell (@seajaysec) | MPL-2.0 with permission |
| [m-bootloader](https://github.com/jvitkauskas/m-bootloader) 1.2 (`base/web/m-bootloader/`) | Julius Vitkauskas | MIT |
| Song machine, fugue machine, Euclid, Stars and Nebula generators | Jeff Roman | GPL-3.0-only |
| Fiber Art and PhotoSynthesis models and pictures | Jeff Roman | MPL-2.0 |

Each firmware package also holds three files from JieLi's AC79 SDK (`uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin`,
Apache-2.0). They are not in this repository. The update loader is built from source here, with JieLi's closed compiler.

## Sound engines

| What | Who | Licence |
| --- | --- | --- |
| cane and voile: [Braids](https://github.com/pichenettes/eurorack), Mutable Instruments | Emilie Gillet | MIT |
| acid: [Open303](https://github.com/RobinSchmidt/Open303) | Robin Schmidt | MIT |
| acid: the Devilfish ranges, from [jc303](https://github.com/midilab/jc303) | midilab | GPL-3.0 |
| acid: the RAT drive, from [dm-Rat](https://github.com/davemollen/dm-Rat) | Dave Mollen | GPL-3.0 |
| acid and 909 speed-ups, from Optimist | Henri David | GPL-3.0-only |
| 909 models and the plate reverb, from [9W9](https://github.com/athousanddetails/schwung-9W9) | athousanddetails | GPL-3.0; the reverb MPL-2.0 with permission |
| x drums, after [MACHINEDRUM](https://github.com/Omodaka9375/machinedrum) | Branislav Đalić (Omodaka9375) | MIT |
| sophie, from [Sophie](https://github.com/mestela/schwung-sophie); clang, [digisophie](https://github.com/soejrd/digisophie) | Matt Estela and the digisophie contributors | MIT |
| PlayStation reverb modes (PSXVerb), with the register sets psx-spx documents; knit's unison (NuSaw) | Charles Vestal | MIT |

## Samples

### 909 kit

| Sound | Source | Licence |
| --- | --- | --- |
| Kick, snare, clap (`909_kick.wav`, `909_snare.wav`, `909_clap.wav`) | Renders of 9W9 by **athousanddetails** | MPL-2.0 with permission, given on condition of this credit |
| Closed hat in the bank (`909_hat.wav`) | [ER-99](https://github.com/matthewcieplak/er-99) by **Matthew Cieplak**, through 9W9; trimmed | GPL-3.0 |
| Hat, ride, crash (`909/hh.wav`, `ride.wav`, `crash.wav`) | ER-99 by **Matthew Cieplak**, through 9W9; files unchanged, packed for the FM-1 at build time | GPL-3.0 |

### Fiber Art pack (JH-custom build; the same bank file goes with Algol)

Short slices, made mono, faded and re-encoded. All are [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) on
freesound.org. CC0 asks for no credit; we give it
anyway. The light sewing machine was decoded from a copy on Pixabay; katfolker's original on freesound.org is CC0.

| Sound | Recording | By |
| --- | --- | --- |
| Sewing machine, heavy | [Sewing Machine.wav](https://freesound.org/people/LiezelDippenaar/sounds/707530/) | LiezelDippenaar |
| Sewing machine, light | [Sewing Machine](https://freesound.org/people/katfolker/sounds/426882/) | katfolker |
| Scissors a | [Clothes - fabric - cut down - scissors - metal.wav](https://freesound.org/people/ValentinPetiteau/sounds/627627/) | ValentinPetiteau |
| Scissors b | [Scissors](https://freesound.org/people/randbsoundbites/sounds/792416/) | Made by R&B Sound Bites (randbsoundbites) |
| Punch a | [Heavy leather hole punch on vegetable tan leather](https://freesound.org/people/el_boss/sounds/628631/) | el_boss |
| Punch b | [20131210_hole_puncher2_library.wav](https://freesound.org/people/Soundscape_Leuphana/sounds/210382/) | Soundscape_Leuphana (Alexander Beis) |
| Knitting a | [Knitting with Metal Needles](https://freesound.org/people/HanulSkyGirl/sounds/505487/) | HanulSkyGirl |
| Knitting b | [17Tejiendo.wav.wav](https://freesound.org/people/juliadang/sounds/468198/) | juliadang |

### PhotoSynthesis pack (NM-custom build)

**The rewind crank needs its credit wherever the sound bank is offered:**

> "Ansco Co. Binghamton N.Y. Vintage Camera - produced in 1903" by **alexdarek**
> (<https://freesound.org/s/721024/>), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
> Changes: one half-turn (0.19 s) cut out, made mono, faded, resampled to 22,050 Hz and encoded as IMA ADPCM.

The rest are CC0 1.0 on freesound.org, except the zip, which is made by a script.

| Sound | Recording | By |
| --- | --- | --- |
| SLR shutter, open and close | [Old SLR film camera - firing shutter and varios speeds - 1000, 500, 60, 15, 8, 1 sec](https://freesound.org/people/khenshom/sounds/516489/) | khenshom |
| Leaf shutter; lever ratchet | [analog camera wind and shutter click #2](https://freesound.org/people/jgrzinich/sounds/170139/) | jgrzinich |
| Flash pop | [off camera flash charging](https://freesound.org/people/satanicupsman/sounds/148267/) | satanicupsman |
| Lever stop | [Film Camera Click Shutter](https://freesound.org/people/drewtait/sounds/676375/) | drewtait |
| Film-leader zip | `tools/synth_zip.py`, no recording | Jeff Roman |

The zip was shaped after [analog camera shutter rewind.wav](https://freesound.org/s/649339/) by isaacburkevideo (CC BY
4.0). None of that recording is in the sound bank or the source.

Exact cuts: `app/samples/fiber/SOURCES.md` and `app/samples/photo/SOURCES.md`.

### In the source, in none of these builds' banks

- The breaks The Classic, Heat, Choke and Ecstasy: free loops by **u/FCTRYBEATS**, with written permission.
- Piano, upright, strings, brass, flute, orchestra hit: Versilian Studios Chamber Orchestra 2 Community Edition (CC0 1.0).

## Data and methods

- **The Stars constellations.** The figures are from [Stellarium](https://github.com/Stellarium/stellarium)'s "modern" sky
  culture, by Stellarium's team. Star positions and brightness are from the
  [HYG database](https://codeberg.org/astronexus/hyg) v4.1 by astronexus, which uses the Hipparcos catalogue.
  Both are [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Changes: figures split into star pairs, large
  ones thinned to 16 stars, one star replaced, then turned into direction tables. Those tables are here under GPL-3.0.
- Stars, Nebula and the Euclid writer are ported from Jeff Roman's own sequencer, Calc III: Jeff Roman's ideas and design, also written with AI assistance.
- Published methods the code names, used without anyone's code: Bjorklund's algorithm (Euclidean rhythms), George
  Marsaglia's xorshift random numbers, Jon Dattorro's plate reverb, Karplus-Strong strings, Vadim Zavalishin's filter form,
  Robert Bristow-Johnson's equaliser formulas, and the IMA's ADPCM coding.

## Fonts and ideas

- Barlow by The Barlow Project Authors, and Terminus by Dimitar Toshkov Zhekov (both SIL OFL 1.1).
- Ideas, no code: teenage engineering's OP-XY (way of working), Groove OS by Peter Gombos (firmware in a browser), Melodee
  (building rarely used code for size), Jangada by zednaked (second-core measurements).
