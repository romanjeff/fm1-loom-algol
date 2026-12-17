# Rebuilding this fork's releases

`BUILDING.md` is LOOM-8's own guide. This page has what is different here. Linux x86-64 only (WSL works).

## You need

1. Python 3.11 or newer with the exact font packages `BUILDING.md` names (`tools/font_env.py` checks them).
2. **JieLi's toolchain**, for the update loader: `base/tools/get_toolchain.sh` puts it in `~/.jieli/toolchain`. It is a
   closed compiler that JieLi lets you download. It is not in this repository.
3. **JieLi's AC79 SDK**, tag `AC79NN_SDK_V1.2.1_2023-12-13`, in `~/fw-AC79_AIoT_SDK` (`BUILDING.md` has the command).
   A package takes three files from it.
4. **The open compiler**, pi32v2-llvm 23.1.6-2, for the firmware itself: see `builds/LLVM_TRIAL.md`.

`base/` is already here. There is no submodule to fetch.

## Build

```
sh builds/rebuild_release.sh algol          # or beatnick, deephauser
sh builds/rebuild_release.sh algol 1.0      # a release with a version number
```

It builds twice, in a separate folder: first with JieLi's compiler, for the update loader, then with LLVM for the firmware.
The second build compares its loader with the first one's and writes no package if they differ. The package ends in
`-llvm.fwsc`; its resources end in `-res.bin`.

**"The JieLi build ended with an error" is expected.** With that compiler the firmware is too big for its slot. Only its
update loader is needed, and the script stops if that is missing.

Release 1.0, built from the tag `algol-1.0`, must give these sha256 values:

| File | sha256 |
| --- | --- |
| `algol-1.0-llvm.fwsc` | `110176d76d1a9bad88ec04a3f697c5b3445e197b13e5d01b6fb50515901ba77e` |
| `beatnick-1.0-llvm.fwsc` | `2964f7fcdad022b8165099ad7ba4e4bc3ebcb3036b7793ff1662870595783734` |
| `deephauser-1.0-llvm.fwsc` | `8797a92c0212efcb232b61be426fd585841e815286081c56214e7ba04a6bdb78` |
| the three `-1.0-llvm-res.bin` (all the same) | `32ee867a5e1a1afe824e901d354f3230ff311258b6a4e710118da925ffd98d3a` |

A build with a version number has no Debug page. One without a version number has it.

The song and fugue machines are off unless `LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1` are set. The script sets them.

## The sound banks

`tools/make_pages.py` makes them: `factory.bin` (Algol, JH-custom build) and `photo-factory-bank.bin` (NM-custom build).
With the wrong bank some sounds are silent. The installer picks the right one. To make the two files alone:

```
python3 - <<'END'
import sys; sys.path.insert(0, "tools")
import loom_samples
for name in ("factory.bin", "photo-factory-bank.bin"):
    open(name, "wb").write(loom_samples.factory_image(name))
END
```

The 1.0 banks' sha256 values start with `162fb8c1` (`factory.bin`, which the installer calls `fiber-factory-bank.bin`) and
`6e5fae43` (`photo-factory-bank.bin`).

## Tests

After `./build.sh` and `./build.sh --host`:

```
sh tests/host/dsp_hash.sh save                # the sound reference; without it `selftest` fails
CON_SKIP_AGREE=1 sh tests/run_tests.sh        # about an hour
```

Some tests compare with data that is not published (recordings of Calc III, an older private build). They say `skip` or
`SKIPPED`; `CON_SKIP_AGREE=1` accepts that. This default run also skips the song and fugue scenarios, because those
machines are off in it.
