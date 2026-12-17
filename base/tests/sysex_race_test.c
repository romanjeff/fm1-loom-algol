/* SPDX-License-Identifier: MPL-2.0 */
/* The main loop's SysEx hand-out (device/main_fm1.c fm1_main, upstream fm1-base 8e361a5; LOOM-8 up U8, the round's Review
 * Focus 4: a sample-bank upload during playback). The main loop looks at the waiting frame, offers it to the screen
 * reader, the log, the companion, the remote, Bluetooth audio (bta_frame) and the app (app_sysex), and calls the updater
 * (ota_service) when none took it. Before 8e361a5 it called the updater whenever none took a frame, also when none was
 * waiting at the look: a frame the USB interrupt queued between the look and that call went to the updater, which drops
 * any frame not its own, so the app never saw it (1 to 4 of a 136-frame bank dump lost on the FM-1).
 *
 * The code under test is fm1_main's own block, cut from main_fm1.c by the run line (sysex_pass.inc: from the "a screen
 * reader's SysEx" block to the updater's call), compiled here against a model of the frame queue (usb.c's ota_frame_get /
 * ota_frame_done). The model's USB interrupt queues the next frame at one of three points of a pass: before the look, right
 * after a look that found none (the race), or after the updater's call. 136 frames, Bluetooth audio's and the app's
 * interleaved (a bank upload with the headset's commands), over several schedules: every one must reach its taker, none the
 * updater. LOOM-8 (up U9 fix, U8 review M1): and schedules with one frame no taker takes (an update frame's place, 'U'):
 * it must reach the updater, once, with the rest at their takers (a block that never calls the updater fails). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FM1B_WIFI 0
#define FM1B_BT_AUDIO 1
#define FM1B_BLE_OWN 0
#define FM1B_BLE_CENTRAL 0
#define APP_SYSEX 1

enum { NFR = 136, AT_START = 0, AT_AFTER_EMPTY_LOOK = 1, AT_PASS_END = 2 };
static uint8_t fr[NFR][4];            /* the frames: [0] 'B' Bluetooth audio's, 'A' the app's, 'U' none's (the updater's);
                                       * [1..2] the index */
static int next_in, queued = -1;      /* the next frame to arrive; the one in the queue (-1 none: a queue of one, enough) */
static int sched_at[NFR];             /* where in a pass frame k arrives */
static int to_bta, to_app, to_ota, lost, order_bad, last_seen = -1;   /* (lost: a taker's frame at the updater) */
static uint32_t fm1_ms;
static struct { int stage; } fm1b_dbg;

static void arrive(int point)         /* the USB interrupt: the next frame, if it is due at this point and the queue is free */
{
    if (queued < 0 && next_in < NFR && sched_at[next_in] == point)
        queued = next_in++;
}
static int ota_frame_get(const uint8_t **p, uint32_t *n)
{
    if (queued < 0) {
        arrive(AT_AFTER_EMPTY_LOOK);  /* (the race: in after a look that found none) */
        return 0;
    }
    *p = fr[queued];
    *n = 3;
    return 1;
}
static void seen(int k)
{
    order_bad += k != last_seen + 1;
    last_seen = k;
}
static void ota_frame_done(void) { queued = -1; }
static int ann_frame(const uint8_t *p, uint32_t n, uint32_t ms) { (void)p; (void)n; (void)ms; return 0; }
static int log_frame(const uint8_t *p, uint32_t n) { (void)p; (void)n; return 0; }
static int remote_frame(const uint8_t *p, uint32_t n) { (void)p; (void)n; return 0; }
#define CL_REQUEST(p, n) 0
#define DS_REQUEST(p, n) 0
static int bta_frame(const uint8_t *p, uint32_t n)
{
    (void)n;
    if (p[0] != 'B')
        return 0;
    to_bta++;
    seen(p[1] | p[2] << 7);
    return 1;
}
static int app_sysex(const uint8_t *p, uint32_t n)
{
    (void)n;
    if (p[0] != 'A')
        return 0;
    to_app++;
    seen(p[1] | p[2] << 7);
    return 1;
}
static int ota_service(void)          /* the updater: takes the waiting frame; not an update frame: dropped (usb.c / ota.c) */
{
    if (queued >= 0) {
        to_ota++;
        if (fr[queued][0] == 'U')
            seen(fr[queued][1] | fr[queued][2] << 7);
        else
            lost++;
        queued = -1;
    }
    return 0;
}
static void usb_cmd(int c) { (void)c; }

static void pass(void)
{
    int took;
    int waiting;                      /* (8e361a5's: a frame was waiting at the look; unused before the port) */
    (void)waiting;
    arrive(AT_START);
#include "sysex_pass.inc"
    arrive(AT_PASS_END);
}

static int run(const char *name, unsigned seed, int race_every, int unclaimed)   /* unclaimed: that frame 'U' (-1 none) */
{
    int k, passes = 0, ok;
    const int want_ota = unclaimed >= 0;
    unsigned r = seed;
    for (k = 0; k < NFR; k++) {
        fr[k][0] = (uint8_t)(k == unclaimed ? 'U' : k % 3 == 1 ? 'B' : 'A');   /* (interleaved: one of the headset's to
                                                     * two of the bank's) */
        fr[k][1] = (uint8_t)(k & 0x7F);
        fr[k][2] = (uint8_t)(k >> 7);
        r = r * 1664525u + 1013904223u;
        sched_at[k] = race_every && (r >> 16) % (unsigned)race_every == 0 ? AT_AFTER_EMPTY_LOOK
                      : (r >> 8 & 1) ? AT_START : AT_PASS_END;
    }
    next_in = 0;
    queued = -1;
    to_bta = to_app = to_ota = lost = order_bad = 0;
    last_seen = -1;
    while ((next_in < NFR || queued >= 0) && passes < 100000) {
        pass();
        passes++;
        fm1_ms++;
    }
    ok = to_bta + to_app == NFR - want_ota && to_ota == want_ota && !lost && !order_bad && last_seen == NFR - 1;
    printf("  %-44s %3d to Bluetooth audio, %3d to the app, %d to the updater (%d lost), %s\n", name, to_bta, to_app,
           to_ota, lost, ok ? "ok" : "FAIL");
    return ok;
}

int main(void)
{
    int ok = 1;
    ok &= run("no frame in mid-pass (control)", 1u, 0, -1);
    ok &= run("one in 8 after an empty look", 2u, 8, -1);
    ok &= run("one in 3 after an empty look", 3u, 3, -1);
    ok &= run("every one after an empty look", 4u, 1, -1);
    /* up U9 fix (U8 review M1): frame 67 is none's: the updater gets it, and only it */
    ok &= run("unclaimed 67, no frame in mid-pass", 5u, 0, 67);
    ok &= run("unclaimed 67, one in 3 after an empty look", 6u, 3, 67);
    ok &= run("unclaimed 67, every one after an empty look", 7u, 1, 67);
    printf("%s\n", ok ? "sysex race ok: 136 frames, all delivered (the unclaimed one to the updater)" : "SYSEX RACE FAILED");
    return ok ? 0 : 1;
}
