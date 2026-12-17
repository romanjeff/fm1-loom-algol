/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's Bluetooth settings in the project (proj.rsv[2]), apart from bt.c so tests/host/projstream_test.c checks the
 * rule without the UI. */
#ifndef BT_BITS_H
#define BT_BITS_H
#include <stdint.h>

#define BT_AUDIO_ON 64u                              /* proj.rsv[2]: Bluetooth audio on (the last device at power-on) */
#define BT_MIDI_OFF 128u                             /* proj.rsv[2]: Bluetooth MIDI off (no advertising, no links) */

/* rsv[2] after a Bluetooth setting: audio on or off; Bluetooth MIDI as the player set it (midi) where the build has it
 * (midi_built: FM1B_BLE_MIDI). A build without it leaves BT_MIDI_OFF as the project has it, so a project from a build
 * with Bluetooth MIDI goes back there as it came */
static inline uint8_t bt_rsv2(uint8_t r, int audio, int midi, int midi_built)
{
    r = (uint8_t)(audio ? r | BT_AUDIO_ON : r & ~BT_AUDIO_ON);
    if (midi_built)
        r = (uint8_t)(midi ? r & ~BT_MIDI_OFF : r | BT_MIDI_OFF);
    return r;
}
#endif
