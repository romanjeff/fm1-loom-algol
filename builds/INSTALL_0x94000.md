# Before the first install: back up the whole FM-1

These builds use the flash from 0x4000 to 0x94000. Its last 4 KB, at 0x93000, is where M-VAVE's version 015 keeps that
unit's **factory settings**. The first install writes over them. Version 015 does not work properly without them, and no
download has them.

1. Put the FM-1 in download mode and read the **whole** flash with M-Flasher (**Back up**).
2. Check the file: exactly 1,048,576 bytes, and the bytes at 0x93000 start `55 AA AA 55`. If not, do not install.
3. Keep two copies. Never share the file: it belongs to that one unit.

To go back to M-VAVE's firmware, restore that file with M-Flasher.

- **An FM-1 on version 016: do not install.** Its code reaches past 0x94000 and the update loader refuses. The FM-1 can
  then stay in update mode until you restore a backup with M-Flasher.
- An install does not write your projects, the stock Bluetooth data (0xE9000) or the stock voices (0xEA000 to 0xFBFFF).
- An older version of these builds may not open projects saved by a newer one. Back up your projects before going back.
