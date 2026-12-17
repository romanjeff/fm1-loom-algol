# What this fork changed in base/

`base/` is fm1-base `c8e0599` (Charles Vestal) with felucca-bsp `18eadad` (Leo Kuroshita) in `base/bsp/`, both MPL-2.0,
changed here by Jeff Roman from 2026-11-02 on. The complete, exact difference is `builds/base-changes.patch`: the public
files plus that patch give this folder, checked when this tree was made.

Many of the changes are Charles Vestal's and Leo Kuroshita's own later fixes, taken over by hand. The notes in the code name
the upstream commit. In short:

- **Build (`tools/build.py`)**: several builds from one tree (`--manifest`), the open LLVM compiler with its checks,
  size settings per file, Bluetooth audio without Bluetooth MIDI (`ble_midi = false`).
- **Flash safety (`device/fm1_flash_ok.h`, `device/fm1_flash_regions.h`, `bsp/chip/fm1_flash*.h`, `bsp/loader/`)**: a
  second flash chip accepted (Laurens' change); the bigger app area that ends at 0x94000; the update loader never writes the stock
  firmware's Bluetooth data and voices.
- **Clock (`device/main_fm1.c`, `device/radio.c`)**: 396 MHz only on the tested flash chip, and back to the stock clock
  before update mode.
- **Backup (`device/backup.c`, `tools/fm1_backup.py`)**: a restore that has no room changes nothing.
- **Bluetooth audio (`bt/br/`, `device/bt_own*.c`)**: fixes, and less work while silent.
- **USB (`bsp/chip/usb.c`)**: upstream fixes.
- **Tests** for the above (`tests/`, `bsp/tests/`).
