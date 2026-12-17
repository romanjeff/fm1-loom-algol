#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# LOOM-8's tests: the units' own (the synth, the Braids engines, the drumline, the FX, the sequencer: tests/host/*_test.sh; the DSP's
# fingerprints when a reference was saved: tests/host/dsp_hash.sh save), the user sample bank's tool, the update path
# against LOOM-8's package (./build.sh first), the whole app in fm1-base's simulator (tests/scenarios/*.xy: UI,
# patterns, persistence, backup and restore; screenshots and audio in app/build/scenarios/, the layout audit), and
# the browser build. Silent: the audio is written to WAV files, never played. fm1-base's own tests (the platform,
# storage, backup and restore, the installer): base/tests/run_tests.sh.
#   tests/run_tests.sh
set -u
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"   # the package's SDK files, as ./build.sh
B=app/build
LN="${LOOM_NAME:-loom}"                            # the build under test (tools/build_matrix.py sets both): its file names
MF="${LOOM_MANIFEST:+--manifest $LOOM_MANIFEST}"  # ... and its manifest; unset: the default loom build
OUT=$B/tests
FAIL=0
mkdir -p "$OUT" $B/scenarios build/gen
run() {
    name="$1"; shift
    if "$@" > "$OUT/$name.log" 2>&1; then
        echo "  ok   $name"
    else
        echo "  FAIL $name (see $OUT/$name.log)"
        tail -15 "$OUT/$name.log" | sed 's/^/       /'
        FAIL=1
    fi
}
# cpu_clock = 396's IR proof (tests/host/cpu396_ir_check.py; see "cpu_clock = 396 only over the Puya" below): its
# self-test (typed and opaque-pointer fixtures, the clang 23 extract), then this build's own IR when it has one (the
# matrix builds before its tests): the full check at cpu_clock = 396, or, in a build without it, no raise at all (the
# strong guard against a raise under some other #if: B4d fix 1). Whichever toolchain built it (up U12c: JieLi's typed
# IR or the open clang 23's)
cpu396_ir_steps() {
    run cpu396-ir-selftest "$PY" -I tests/host/cpu396_ir_check.py --self-test
    if [ -f $B/unity.ll ]; then
        if grep -Eq '^[[:space:]]*cpu_clock[[:space:]]*=[[:space:]]*396' "${LOOM_MANIFEST:-app/fm1.toml}"; then
            run cpu396-ir "$PY" -I tests/host/cpu396_ir_check.py $B/unity.ll
        else
            run cpu396-ir "$PY" -I tests/host/cpu396_ir_check.py --no-raise $B/unity.ll
        fi
    elif [ -n "$MF" ]; then
        run cpu396-ir sh -c "echo 'no $B/unity.ll: the manifest build is not there'; false"
    else
        echo "  skip cpu396-ir (no device build here: $B/unity.ll)"
    fi
}
# LOOM_TESTS=ir (up U12c): the device IR's steps alone, for tools/build_matrix.py --toolchain llvm's LLVM column (each
# build's LLVM work copy, after its build; run with --no-tests too): cpu396_ir_steps, nothing else
if [ "${LOOM_TESTS:-all}" = ir ]; then
    cpu396_ir_steps
    [ $FAIL -eq 0 ] && echo "IR tests passed" || echo "IR TESTS FAILED"
    exit $FAIL
fi
# the factory samples as WAVs, and the banks the scenarios load (tests/host/make_banks.py): LOOM-8's sounds as the
# installer writes them, their SysEx frames (upload.xy plays them through samples.c), an old bank holding two user
# samples beside them (samples.xy, upload.xy: its user entries ignored since Fiber Art Task 3b), an upload listing a
# user entry and one with a factory-marked entry of an unknown name (both refused), every pack's set (the default
# simulator takes it), BeatNick's photo-factory-bank.bin (taken where photo is built: ps P3b); the bank tool's own
# tests (layout over the windows, bounds, the factory set's tool, the site's banks)
"$PY" tools/gen_samples.py build/gen/samples.h build/gen/wav >/dev/null
# the break pack (the four breaks, out of the image since 0.7, no install route since 0.12): the DSP tests' bank (tests/host/breaks.h)
"$PY" tests/host/make_banks.py breaks build/gen/breaks_fset.bin
run sample-bank sh -c "'$PY' tests/host/make_banks.py factory build/gen/factory_bank.bin && \
    '$PY' tests/host/make_banks.py factorysyx build/gen/factory_bank.syx && \
    '$PY' tests/host/make_banks.py legacy build/gen/legacy_bank.bin && \
    '$PY' tests/host/make_banks.py userentry build/gen/userentry.syx && \
    '$PY' tests/host/make_banks.py strangename build/gen/strangename.syx && \
    '$PY' tests/host/make_banks.py allpacks build/gen/allpacks.syx && \
    '$PY' tests/host/make_banks.py photobank build/gen/photo_bank.syx"
run bank-tool "$PY" tests/host/bank_test.py
# a pack's recorded cores from downloads (tools/prep_pack.py: the cut, the licences, the provenance, the 60 KB cap)
run prep-pack "$PY" -I tests/host/prep_pack_test.py
# a bank image of exactly the bank's size (136 KB), and one byte more (tests/scenarios/bank_edge.xy, bank-too-big)
run bank-edge-img "$PY" tests/host/bank_edge_img.py build/gen/bank_edge.bin build/gen/bank_edge_plus1.bin
# the build tooling's guards (manifest keys, matrix isolation, perf summary verdicts)
run manifest "$PY" -I tests/host/manifest_test.py
# the pinned font toolchain (tools/font_env.py: Pillow, FreeType, raqm, HarfBuzz; the fonts' and res.bin's bytes depend on it)
run font-env "$PY" -I tests/host/font_env_test.py
# the image's faces Huffman-coded (sm B2b, upstream 47c571e): every glyph of every face drawn by gfx_loom.c from both
# codings, the same pixels (tests/host/font_huff_test.c)
run font-huff sh tests/host/font_huff_test.sh
# the build-time modules (tools/mods.py: LOOM_MODS, LOOM_SONG_LIVE; the manifests' choices, S11)
run mods "$PY" -I tests/host/mods_test.py
run build-matrix "$PY" -I tests/host/build_matrix_test.py
# the package declares no VM / BTIF a wipe would erase over V15's protected sectors (sm B1 fix 1: M-Flasher's
# "Also erase settings and Bluetooth pairings", m-bootloader's WIPE USER DATA)
run fwsc-regions "$PY" -I tests/host/fwsc_regions_test.py
# the song machine's style tables (tools/styles.py, tools/gen_styles.py, app/seq/song.c's readers: the reference's
# skeletons, the cells packed and read back, the sounds resolving in every song build, the tempo bands, acid hidden)
run styles "$PY" -I tests/host/styles_test.py
# jacquard's wavetables at 128 points a frame (up U15c, upstream 5eae139's halve): the header's format, and every frame
# played through synth.c's linear read against its 256-point original (harmonics 1..40)
run wavetables "$PY" -I tests/host/wavetables_test.py
# the resource image's writer finds our builds by their USB names (base/tools/fm1_resources.py: characterization)
run res-tool "$PY" -I tests/host/res_tool_test.py
# the break pack: no install route, its rows offered by no picker, nothing that ships pointing at them
run breaks-gone "$PY" -I tests/host/breaks_gone_test.py
run perf-summary "$PY" -I tests/host/perf_summary_test.py
# the -O2 units' COLD lists (tools/size_fns.py) against the sources: every unit registered, every name defined in its unit
run cold-check "$PY" -I tests/host/cold_check.py
# ... and its cold-math list is SHARED whatever the environment says (S2 fix 1: no XY_COLD_MATH override)
run cold-math-env "$PY" -I tests/host/cold_math_env_test.py
# ... and its COLD helper closure (up U4, tests/host/size_fns_test.py): the rules and main()s written IR on a fixture always; on this build's own
# -O2 units' IR when it has one (the matrix builds before its tests): no HOT name, nothing HOT reaches, no SHARED name
run size-fns-closure "$PY" -I tests/host/size_fns_test.py
if [ -f $B/o2/dsp_synth.ll ]; then
    run size-fns-closure-ir "$PY" -I tests/host/size_fns_test.py $B/o2
else
    echo "  skip size-fns-closure-ir (no device build here: $B/o2)"
fi
# cpu_clock = 396 only over the Puya P25Q80: both raises in main_fm1.c under FM1B_CPU396_PART_OK, and the stock clock
# back before update mode and the shim's reboot (sm B4c fix 1, fix 2; the source; the part rule itself: base-flash-ok
# below). The compiled IR's check (tests/host/cpu396_ir_check.py) is the proof; it runs on the clk trial's build
# (tools/trial_b4.sh) and on every build's own (cpu_clock = 396 in builds/deephauser.toml since sm RC1, in all four since up R1); here the self-tests of both: each fault in their fixtures refused (a missing subject too, sm B4d-2)
run cpu396-gate "$PY" -I tests/host/cpu396_gate_test.py
run cpu396-gate-selftest "$PY" -I tests/host/cpu396_gate_test.py --self-test
# ... and the IR check's self-test and this build's own IR (cpu396_ir_steps, above: LOOM_TESTS=ir runs these alone)
cpu396_ir_steps
# the four-failed-starts escalation with cpu_clock = 396 (sm B4d-1): fm1_cstart and boot_image as they are, on the
# host with stubs, both builds: faults in the deferred update mode's window must not lose it
run bootguard-window "$PY" -I tests/host/bootguard_window_test.py
# tools/trial_b4.sh's copies, dry: the tree's own cpu_clock stripped per DH copy (base stock), no overwrite of a
# published package unless B4_FORCE=1 (sm RC1 fix 1)
run trial-b4 "$PY" -I tests/host/trial_b4_test.py
# fm1-base's device fixes from upstream (Task U2, builds/BASE_CHANGES.md), on the host: the flash parts the storage
# accepts (device/fm1_flash_ok.h), plat_lock's and the radio shim's critical sections over a simulated interrupt enable
run base-flash-ok sh -c "$CC -std=c99 -Wall -Wextra -Werror -o $OUT/flash_ok_test base/tests/flash_ok_test.c && $OUT/flash_ok_test"
run base-lock sh -c "$CC -std=c99 -Wall -Wextra -Werror -O2 -Ibase/device -o $OUT/lock_test base/tests/lock_test.c && $OUT/lock_test"
run base-shim-lock sh -c "$CC -std=c99 -Wall -Wextra -Werror -O2 -Ibase/device -o $OUT/shim_lock_test base/tests/shim_lock_test.c && $OUT/shim_lock_test"
# the app_end key's build checks (up U9, fm1-base 03fe71b / 17cac74 / 58ea7e4 / f3ee8bd): APP_RES_BASE and the store's
# places against the data area above the app area, app_end's own checks
run base-res-base "$PY" -I base/tests/res_base_test.py
run base-store-place "$PY" -I base/tests/store_place_test.py
# the flash driver's write regions (base/device/fm1_flash_regions.h, sm B1): V15's protected sectors refused by the driver;
# the install's area per slot (up U9 t_app_end_94: app_end 0x93000, and 0x94000 as tools/build.py slot_flags passes it)
run base-flash-regions sh -c "$CC -std=c99 -Wall -Wextra -Werror -O2 -Ibase/device -Ibase/bsp/chip -o $OUT/flash_regions_test base/tests/flash_regions_test.c && $OUT/flash_regions_test && \
    $CC -std=c99 -Wall -Wextra -Werror -O2 -DFM1B_APP_END=0x94000u -DFL_APP_END=0x94000u -Ibase/device -Ibase/bsp/chip -o $OUT/flash_regions_test94 base/tests/flash_regions_test.c && $OUT/flash_regions_test94"
# fm1-base 8e361a5 (up U8, Review Focus 4): the main loop's SysEx hand-out, fm1_main's own block, against a USB interrupt
# that queues a frame after a look that found none: 136 frames, Bluetooth audio's and the app's, all to their takers
run base-sysex-race sh base/tests/sysex_race_test.sh "$PWD/$OUT"
# fm1-base's Bluetooth stack host tests (base/tests/bt/run.sh: bt_ltx among them, ddd79a8's signalling from IRQ 40; up U9
# fix, U8 review M4), built into this run's own directory
run base-bt env CC="$CC" OUT="$PWD/$OUT/bt" sh base/tests/bt/run.sh
# felucca-bsp 18eadad's own: the flash policy and driver, and where the update loader erases and programs (the resource region)
run bsp-flash sh -c "cd base/bsp && FLASH_TEST_SANITIZE= sh tests/run_flash_tests.sh"
run bsp-ldr-bounds sh -c "cd base/bsp && sh tests/run_ldr_bounds_test.sh"
# up U13a (sweep 2026-11-30 T2): chip/usb.c at felucca-bsp fdd709f. MIDI IN to a host that does not read: notes and clock
# dropped, not queued into a stale burst (#38), the SysEx answers kept and the FIFO not flushed (#44): fdd709f's
# midi_tx_drop_test at 100, 10 and 255 polls; a SETUP behind a STALL answered in the same pass (#28): 3c80360's case in
# usb_host_test (18eadad's otherwise, with our 18eadad usb_host.c), every mode of run_usb_host_tests.sh
run bsp-midi-tx-drop sh -c "cd base/bsp && MIDI_TX_TEST_SANITIZE= sh tests/run_midi_tx_drop_test.sh"
run bsp-usb sh -c "cd base/bsp && USB_TEST_SANITIZE= sh tests/run_usb_host_tests.sh"
# project.c's buffer lent to fm1-base's restore and resource transfer (app.h APP_BACKUP_BUF, sm B2c): why they never use
# it at once (the sources), and in the built image (app/build/$LN.elf: in the pool, no bu_buf); backup.c's restore
# with a lent buffer on its simulated flash (fm1-base's backup-appbuf)
run backup-buf "$PY" -I tests/host/backup_buf_test.py "$B/${LN}.elf"
run base-backup-appbuf sh -c "$CC -std=c99 -Wall -Wextra -Werror -Wno-unused-function -O2 -DBACKUP_TEST_POOL -DBACKUP_TEST_APPBUF -o $OUT/backup_appbuf_test base/tests/backup_test.c && $OUT/backup_appbuf_test"
# up U13a (sweep 2026-11-30 T1): fm1-base 97bb325's restore (everything staged before the question, nothing fetched
# after SEL) in fm1-base's other three variants (plain, the pool, upstream's old way without room), its tool's words;
# then LOOM-8's own store: no room to stage the whole backup = refused, nothing changed (C1; tests/host/restore_room_test.py)
run base-backup sh -c "$CC -std=c99 -Wall -Wextra -Werror -Wno-unused-function -O2 -o $OUT/backup_test base/tests/backup_test.c && $OUT/backup_test $OUT/base_backup.bin && \
    $CC -std=c99 -Wall -Wextra -Werror -Wno-unused-function -O2 -DBACKUP_TEST_POOL -o $OUT/backup_pool_test base/tests/backup_test.c && $OUT/backup_pool_test && \
    $CC -std=c99 -Wall -Wextra -Werror -Wno-unused-function -O2 -DBACKUP_TEST_POOL -DBACKUP_TEST_NOROOM -DRS_NOROOM_REWRITE -o $OUT/backup_noroom_test base/tests/backup_test.c && $OUT/backup_noroom_test && \
    $PY base/tests/backup_tool_test.py $OUT/base_backup.bin"
run restore-room "$PY" -I tests/host/restore_room_test.py "$OUT"
# the update loader's installs on a pipe (bsp tests/ldr_pipe.c), held to loader.c's write ranges (loader/ldr_ranges.h,
# sm B2-0: an erase or write outside them stops the harness and fails the test)
run bsp-install-fast env CC="$CC" FM1_INSTALL_TOOLS="$PWD/base/tools" "$PY" base/bsp/tests/install_fast_test.py
# the units' own tests, written beside them (their WAVs in build/host/)
for t in synth braids drumline dm_row fx seq rand_gen seqhash euclid euclid_bake gen gen_steal con neb projstream m12_compat plpages gen_edit gen_timer gen_groove gen_equiv gen_life gen_la_panic gen_la_queue factory bt_own_start gen_ext gen_rng gen_plumb gen_follow gen_budget gen_roff gen_queue_acc gen_drop euclid_sub smp_scan pack mach gen_bake_rec song gen_groove_play gen_bass gen_chords gen_sgview fg_codec fugue gen_fugue gen_bake_fugue; do
    run "$t" sh "tests/host/${t}_test.sh"
done
# seq.c's scale divisions by 12 as build.py toolchain = "llvm" builds them (FM1B_TOOLCHAIN_LLVM: mod12 / m12u / fdiv12
# out of line, fm1-loom ceab2db; up U10): the sequencer's tests and its stream hash with them as functions (the loop
# above has them as JieLi's builds them: macros, the expressions as before)
run seq-llvm-helpers env CC="$CC -DFM1B_TOOLCHAIN_LLVM=1" sh tests/host/seq_test.sh
run seqhash-llvm-helpers env CC="$CC -DFM1B_TOOLCHAIN_LLVM=1" sh tests/host/seqhash_test.sh
# (up U10 follow-up, U10 review M3) each out-of-line division as a function (LLVM) against its macro (JieLi) over
# -300..300, from seq.c's own block; and build.py's open-toolchain package gate (the 64-bit multiply scan's rule) and
# final_os optsize on fixtures
run seq-divs sh tests/host/seq_divs_test.sh
run llvm-gate "$PY" -I tests/host/llvm_gate_test.py
# the record codec's units again with the fugue machine live (fugue T1 fix 1: sub-kind 7 read, GK_FUGUE's ranges; the
# fuguelive simulator's env), then the build's own mods.h again (the units write build/gen/mods.h from the environment)
for t in gen gen_edit gen_ext mach; do
    run "fuguelive-$t" env LOOM_MODS=jacquard,song,fugue,largetype LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 sh "tests/host/${t}_test.sh"
done
run mods-h-again "$PY" tools/gen_mods.py build/gen/mods.h
if command -v node >/dev/null 2>&1; then           # the samples page's bank against loom_samples.py's
    run samples-web node tests/host/samples_web.mjs "$PY"
    # the backup page's sample section (app/web/backup/extras.js) against a simulated FM-1 and the command line
    run backup-web node tests/host/backup_web.mjs "$PY"
    # the installer's steps (app/web/install_app.js: LOOM-8's sounds into the bank) against a simulated FM-1
    run install-web node tests/host/install_web.mjs "$PY"
else
    echo "  skip samples-web (no node)"
fi
if [ -f build/host/dsp_hash.ref ]; then
    run dsp-hash sh tests/host/dsp_hash.sh
else
    echo "  skip dsp-hash (no reference: tests/host/dsp_hash.sh save, before a change)"
fi
# (up U12d) the device self-test: the sequencer's, the song machine's and lz's cases against their references (every
# configuration, JieLi's and the LLVM helpers' seq.c alike); its simulator builds (XY_SELFTEST=1, DH + song, BN + song +
# photo): the device driver = the host drivers case for case, the self-test boot's safety (no write), 1D 0 .. 1D 3
# (tests/host/selftest_test.py; the default run only: it builds its own trees)
run seq-cases sh tests/host/seq_cases.sh
[ -n "$MF" ] || run selftest "$PY" tests/host/selftest_test.py
# (up U12e) the fault-class torture (app/selftest_mul.c, TORTURE 30) on its simulator: refusals, the slicing, injected
# faults found, a restart counted (tools/torture_read.py), the power rule (tests/host/torture_test.py; the default run only)
[ -n "$MF" ] || run torture "$PY" tests/host/torture_test.py
# the update path, against LOOM-8's package (fm1-base's tests; ./build.sh first). (up U11) The loader under test is
# the build's own: a manifest's app_end (U9: 0x94000) compiles ldr_test as build.py builds the package's loader
# (FL_APP_END, LDR_SLOT_SWITCH); the old package is a 0x93000 one (fm1pkg_make's default), as on a unit's first install
AE=$(sed -n 's/^app_end *= *\(0x[0-9a-fA-F]*\).*/\1/p' "${LOOM_MANIFEST:-app/fm1.toml}" | head -1)
LDR_SLOT=${AE:+-DFL_APP_END=${AE}u -DLDR_SLOT_SWITCH=1}
if [ -f $B/${LN}.fwsc ]; then
    run ota-entry sh -c "$CC -w -o $OUT/ota_test base/tests/ota_test.c && $OUT/ota_test $B/${LN}.fwsc"
    run update-loader sh -c "head -c 200000 $B/${LN}.bin > $OUT/old_app.bin && \
        $PY base/tools/fm1pkg_make.py $OUT/old_app.bin $B/loader/ota.bin $OUT/old.fwsc >/dev/null && \
        $CC -w $LDR_SLOT -o $OUT/ldr_test base/tests/ldr_test.c && $OUT/ldr_test $OUT/old.fwsc $B/${LN}.fwsc"
else
    echo "  skip update path (no $B/${LN}.fwsc: ./build.sh)"
fi
# a build without the sound packs (LOOM_PACKS empty, as BeatNick and Algol: nothing of Fiber Art offered): the simulator
# built so first and kept as ${LN}_nopack_host for tests/scenarios/nopack/*.xy (the default build only); the default
# build after it (its generated headers are its own again: every pack, offered since Fiber Art Task 10)
[ -n "$MF" ] || run host-build-nopack sh -c "LOOM_PACKS= sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_nopack_host"
# a build without the modules (LOOM_MODS empty: no Jacquard, Voile or large type (BeatNick and Deep Hauser until up R1; no
# build ships so since: the absent engines' rules stay tested here), its B, M and L faces from the resource region; tools/mods.py), kept as
# ${LN}_lean_host for tests/scenarios/lean/*.xy (the default build only), as the no-pack one
[ -n "$MF" ] || run host-build-lean sh -c "LOOM_MODS= sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_lean_host"
# the song module without Jacquard (LOOM_MODS=song, as BeatNick and Deep Hauser until up R1), kept as ${LN}_songlean_host for
# tests/scenarios/songlean/*.xy (the default build only): a machine scene's sound naming an absent engine (Task 5)
[ -n "$MF" ] || run host-build-songlean sh -c "LOOM_MODS=song sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_songlean_host"
# the song machine live (LOOM_SONG_LIVE=1, with Jacquard and the song module), kept as ${LN}_songlive_host for the scenarios
# tagged "# needs: songlive" (the default build only): its routes that are held back elsewhere (G6), e.g. page 1's mode encoder
[ -n "$MF" ] || run host-build-songlive sh -c "LOOM_MODS=jacquard,song,largetype LOOM_SONG_LIVE=1 sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_songlive_host"
# the fugue machine live (fugue Task 1: LOOM_MODS=jacquard,song,fugue,largetype LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1), kept as
# ${LN}_fuguelive_host for the scenarios tagged "# needs: fuguelive" (the default build only); the songlive simulator keeps
# its mode list. (A Deep Hauser-configured fugue simulator, song,fugue live + LOOM_PACKS=fiber, comes with the first
# scenario that needs the release configuration; it came with fix 1: host-build-dhfugue below)
[ -n "$MF" ] || run host-build-fuguelive sh -c "LOOM_MODS=jacquard,song,fugue,largetype LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_fuguelive_host"
# the fugue machine live with BAKE FUGUE cut (fugue Task 13: LOOM_FUGUE_BAKE=0, the plan's cut 2), kept as
# ${LN}_fgnobake_host for tests/scenarios/fgnobake/*.xy (the default build only)
[ -n "$MF" ] || run host-build-fgnobake sh -c "LOOM_MODS=jacquard,song,fugue,largetype LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_FUGUE_BAKE=0 sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_fgnobake_host"
# the fugue machine live with its picture cut (fugue Task 14: LOOM_FUGUE_PIC=0, the plan's cut 1), kept as
# ${LN}_fgnopic_host for tests/scenarios/fgnopic/*.xy (the default build only)
[ -n "$MF" ] || run host-build-fgnopic sh -c "LOOM_MODS=jacquard,song,fugue,largetype LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_FUGUE_PIC=0 sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_fgnopic_host"
# fugue Task 9a, t_kit_to_synth_clean: fugue mode's entry while playing turns track 1's kit into a synth with no click past
# today's KIT change and no voice left sounding (a factory kit here; the Fiber and PhotoSynthesis pack kits in the fugue
# gate's DH- and BeatNick-configured simulators: FG_CLICK_PACK=fiber|photo)
[ -n "$MF" ] || run fugue-click env FG_CLICK_SIM=$B/host/${LN}_fuguelive_host sh tests/host/fugue_click_test.sh
# the Deep Hauser demo's configuration (LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber: the song machine live, no Jacquard,
# Voile or large type, the Fiber pack; song machine Task 18), kept as ${LN}_dhsong_host for tests/scenarios/dhsong/*.xy and the
# song machine's stress (tests/host/gen_sm_stress_test.sh) (the default build only)
[ -n "$MF" ] || run host-build-dhsong sh -c "LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_dhsong_host"
# the Deep Hauser demo's configuration with the fugue module held back (LOOM_MODS=jacquard,voile,song,fugue
# (Jacquard, Voile: up R1) LOOM_SONG_LIVE=1 LOOM_PACKS=fiber, FUGUE_LIVE 0: its manifest, the song live; fugue T1 fix 1), kept
# as ${LN}_dhfugue_host for tests/scenarios/dhfugue/*.xy (the default build only)
[ -n "$MF" ] || run host-build-dhfugue sh -c "LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_PACKS=fiber sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_dhfugue_host"
# the Deep Hauser demo's configuration with the fugue live (LOOM_MODS=jacquard,voile,song,fugue
# LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber: its package; Jacquard and Voile since up R1), kept as ${LN}_dhfuguelive_host for the fugue machine's stress (fugue Task 15:
# tests/host/gen_fg_stress_test.sh) (the default build only)
[ -n "$MF" ] || run host-build-dhfuguelive sh -c "LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_dhfuguelive_host"
# BeatNick's package configuration (up R1: Jacquard, Voile, the song and the fugue machines, the PhotoSynthesis pack:
# builds/beatnick.toml with LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PHOTO_LIVE=1), kept as ${LN}_bnfuguelive_host for
# tests/host/synth_add_test.sh (the default build only)
[ -n "$MF" ] || run host-build-bnfuguelive sh -c "LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PHOTO_LIVE=1 sh build.sh --host --manifest builds/beatnick.toml $MF && cp $B/host/beatnick_host $B/host/${LN}_bnfuguelive_host"
# Deep Hauser's and BeatNick's package configurations of before up R1 (song,fugue: no Jacquard, no Voile), kept as
# ${LN}_dhold_host and ${LN}_bnold_host for tests/host/synth_add_test.sh (the default build only)
[ -n "$MF" ] || run host-build-dhold sh -c "LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_dhold_host"
[ -n "$MF" ] || run host-build-bnold sh -c "LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_bnold_host"
# Algol's package configuration (up U15b, OWNER 2026-12-08: Jacquard, Voile, the song and the fugue machines, no pack:
# builds/algol.toml with LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1, its package's env), kept as ${LN}_alfuguelive_host for
# tests/host/fugue_xbuild_test.sh (a fugue project between Deep Hauser and Algol; the Algol before U15b's projects) (the
# default build only)
[ -n "$MF" ] || run host-build-alfuguelive sh -c "LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 sh build.sh --host --manifest builds/algol.toml $MF && cp $B/host/algol_host $B/host/${LN}_alfuguelive_host"
# PhotoSynthesis alone and live (LOOM_PACKS=photo LOOM_PHOTO_LIVE=1: BeatNick's pack set, ps P1; its models 68..71 rows
# after the core models, no Fiber Art), kept as ${LN}_photolive_host for tests/scenarios/photolive/*.xy and the live/
# scenarios tagged "# sim: photolive" (the default build only; the default simulator keeps every pack, both offered since
# ps P9)
[ -n "$MF" ] || run host-build-photolive sh -c "LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 sh build.sh --host $MF && cp $B/host/${LN}_host $B/host/${LN}_photolive_host"
# the USB audio input on 10 channels (usb_audio_channels = 10: engine.c TRK_TAP, upstream 47c571e; Algol's packed-RAM
# trial, private notes): Algol's manifest with the key added (build/gen/usb10.toml), kept as ${LN}_usb10_host for
# tests/scenarios/usb10/*.xy (the default build only; a manifest that sets the key runs them on its own simulator)
# (built only when $MF is empty, as the lean / songlean / dhsong simulators above, so its own manifest stands alone)
[ -n "$MF" ] || { cat builds/algol.toml; echo 'usb_audio_channels = 10'; } > build/gen/usb10.toml
[ -n "$MF" ] || run host-build-usb10 sh -c "sh build.sh --host --manifest build/gen/usb10.toml $MF && cp $B/host/algol_host $B/host/${LN}_usb10_host"
# the USB MIDI host off (usb_host = false: every builds/*.toml since up U1; app/fm1.toml keeps it, so the default
# simulator has Setup's USB PORT): Deep Hauser's own manifest, kept as ${LN}_dhman_host for tests/scenarios/deephauser/*.xy
# (the default build only; a manifest that sets usb_host = false runs them on its own simulator)
[ -n "$MF" ] || run host-build-dhman sh -c "sh build.sh --host --manifest builds/deephauser.toml $MF && cp $B/host/deephauser_host $B/host/${LN}_dhman_host"
# a plain host build writes firmware.json under app/build only, never at the repository root (sm B1 fix 1: one tree
# builds several images; base/tools/build.py)
run host-build sh -c "rm -f $OUT/fwjson_root; [ -e firmware.json ] && touch $OUT/fwjson_root; sh build.sh --host $MF && { [ -e $OUT/fwjson_root ] || [ ! -e firmware.json ]; } && [ -f $B/firmware.json ]"
run lookahead sh tests/host/lookahead_test.sh    # (needs the simulator just built)
run swing-measure sh tests/host/swing_measure.sh $B/host/${LN}_host   # (GR_SWING's amount as MPC %, measured: seq/style.h style_swing_amount)
run stage-click sh tests/host/stage_click_test.sh   # (a machine scene's sound at its line, rendered and measured: Task 5)
# format 22's project plays as it did (format 23's migration): its hashes are the default build's (every module: a
# manifest's build has other sounds on the tracks), so the default build only
[ -n "$MF" ] || run migrate23-audio sh tests/host/migrate23_audio.sh $B/host/${LN}_host default
# ... and at power-on: the last slot loaded before engine_init, the effects' slots empty (sm B3 fix 1)
run migrate23-boot sh tests/host/migrate23_boot.sh $B/host/${LN}_host
run audit-lines sh tests/host/audit_lines_check.sh $B/host/${LN}_host   # (the simulator's FAIL lines that leave its exit status alone)
# the song machine's stress (Task 18; the plan's Task 20 t_sm_stress) on the Deep Hauser demo's configuration
[ -n "$MF" ] || run sm-stress sh tests/host/gen_sm_stress_test.sh $B/host/${LN}_dhsong_host
# the fugue machine's stress (fugue Task 15, t_fg_stress) on the Deep Hauser fugue-live configuration: twice, the note log
# the same
[ -n "$MF" ] || run fg-stress sh tests/host/gen_fg_stress_test.sh $B/host/${LN}_dhfuguelive_host
# a fugue project saved by Deep Hauser loads, plays and saves in Algol and back (up U15b: fg round 12's deviation 6 gone),
# and the Algol before U15b's format 24 project loads in the new Algol (tests/host/fugue_xbuild_test.sh)
[ -n "$MF" ] || run fugue-xbuild sh tests/host/fugue_xbuild_test.sh $B/host/${LN}_dhfuguelive_host $B/host/${LN}_alfuguelive_host
# Jacquard and Voile added to Deep Hauser and BeatNick (up R1, OWNER 2026-12-15): a project or user preset saved before
# them loads, plays and renders the same with them (tests/host/synth_add_test.sh)
[ -n "$MF" ] || run synth-add sh tests/host/synth_add_test.sh $B/host/${LN}_dhold_host $B/host/${LN}_dhfuguelive_host $B/host/${LN}_bnold_host $B/host/${LN}_bnfuguelive_host
# the manual's screenshots (tools/manual_screens.xy as tools/gen_screens.sh runs it: theme 0, load 0) into a scratch
# directory, docs/img left alone: the script's expects after each page move fail the run when the layout drifts (sm D1)
[ -n "$MF" ] || run manual-screens sh -c "rm -rf $OUT/manual && mkdir -p $OUT/manual && LOOM_THEME=0 LOOM_LOAD=0 $B/host/${LN}_host tools/manual_screens.xy $OUT/manual"
# format 23's migration in the Deep Hauser + song configuration: its parameters, and its audio against 2974d03's
# DH-song render (sm B3 fix 1)
[ -n "$MF" ] || run scenario-dhsong_migrate23 $B/host/${LN}_dhsong_host tests/scenarios/migrate23.xy $B/scenarios/dhsong_migrate23
[ -n "$MF" ] || run migrate23-audio-dhsong sh tests/host/migrate23_audio.sh $B/host/${LN}_dhsong_host dhsong
# a bank image one byte larger than the bank's windows (136 KB + 1) is refused by the simulator's loader (as the tool and
# the FM-1 refuse it), before it touches any flash: V15's protected sectors untouched
run bank-too-big sh -c "mkdir -p $OUT/big && printf 'samples build/gen/bank_edge_plus1.bin\n' > $OUT/big.xy && \
    ! $B/host/${LN}_host $OUT/big.xy $OUT/big > $OUT/big.out 2>&1 && grep -q 'larger than' $OUT/big.out"
if command -v emcc >/dev/null 2>&1 && command -v node >/dev/null 2>&1; then   # the browser build, when it can be built
    run emu sh -c "sh build.sh --web $MF >/dev/null && node tests/host/emu_test.mjs $B/emu/app.wasm"
else
    echo "  skip emu (no emcc or node)"
fi
# a scenario's "# needs: MOD[,MOD]" lines (tools/mods.py): skipped on a build without that module (its manifest's
# LOOM_MODS; no manifest: the default build, every module)
lacks() {
    for m in $(sed -n 's/^# needs: *\([a-z,]*\).*/\1/p' "$1" | tr , ' '); do   # (the line's first word: a comma list)
        [ "$m" = songlive ] && { echo songlive; return 0; }   # (not a module: the songlive simulator runs these)
        [ "$m" = fuguelive ] && { echo fuguelive; return 0; }   # (not a module: the fuguelive simulator runs these)
        [ "$m" = dhfuguelive ] && { echo dhfuguelive; return 0; }   # (nor this: the Deep Hauser fugue-live one, below)
        "$PY" -I tools/mods.py has "$m" "${LOOM_MANIFEST:-}" || { echo "$m"; return 0; }
    done
    return 1
}
for s in tests/scenarios/*.xy; do
    n=$(basename "$s" .xy)
    if m=$(lacks "$s"); then echo "  skip scenario-$n (no $m in this build)"; continue; fi
    rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
    run "scenario-$n" $B/host/${LN}_host "$s" "$B/scenarios/$n"
done
if [ -z "$MF" ]; then                              # (the default build's: the pack models offered (live/; fiber_pics.xy:
                                                   # the Fiber Art pictures, Task 9; fiber_kit.xy, Task 10; a "# sim:
                                                   # photolive" one on the photo-live simulator: photo_pics.xy, the
                                                   # PhotoSynthesis pictures, ps P8); and the no-pack simulator's
                                                   # (nopack/: none of it reachable)
    for s in tests/scenarios/live/*.xy; do
        n=live_$(basename "$s" .xy)
        h=$B/host/${LN}_host
        grep -q '^# sim: photolive' "$s" && h=$B/host/${LN}_photolive_host
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $h "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/nopack/*.xy; do
        n=nopack_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_nopack_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/lean/*.xy; do         # (the lean simulator's: no module)
        n=lean_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_lean_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/songlean/*.xy tests/scenarios/mach_*.xy; do   # (the song module without Jacquard: absent
                                                   # engines in a scene; and the machine's scenarios without them)
        n=songlean_$(basename "$s" .xy)
        grep -q '^# needs: songlive' "$s" && continue   # (the song machine live: the songlive simulator's, below)
        grep -q '^# needs: fuguelive' "$s" && continue   # (the fugue machine live: the fuguelive simulator's, below)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_songlean_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/dhsong/*.xy; do       # (the Deep Hauser demo's configuration: Task 18)
        n=dhsong_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_dhsong_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/dhfugue/*.xy; do      # (the Deep Hauser configuration, the fugue held back: fugue T1 fix 1)
        n=dhfugue_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_dhfugue_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/photolive/*.xy; do    # (PhotoSynthesis alone and live: ps P1)
        n=photolive_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_photolive_host "$s" "$B/scenarios/$n"
    done
    for s in $(grep -l '^# needs: songlive' tests/scenarios/*.xy); do   # (the song machine live: its mode on page 1, ...)
        n=songlive_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_songlive_host "$s" "$B/scenarios/$n"
    done
    for s in $(grep -l '^# needs: fuguelive' tests/scenarios/*.xy); do   # (the fugue machine live: fugue Task 1 on)
        n=fuguelive_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_fuguelive_host "$s" "$B/scenarios/$n"
    done
    for s in $(grep -l '^# needs: dhfuguelive' tests/scenarios/*.xy); do   # (the fugue demo package's modules, Deep
                                                   # Hauser's: fugue Task 16's unit twin)
        n=dhfuguelive_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_dhfuguelive_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/dhsong/sig_*.xy; do   # (the fugue merge: SIG1's signature scenarios on the Deep Hauser
                                                   # fugue-live configuration too: a signature bake goes through BAKE
                                                   # FUGUE's recorder there, seq.c bake_land's FUG_BAKE branch)
        n=dhfuguelive_dhsong_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_dhfuguelive_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/fgnobake/*.xy; do     # (the fugue live, BAKE FUGUE cut: fugue Task 13)
        n=fgnobake_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_fgnobake_host "$s" "$B/scenarios/$n"
    done
    for s in tests/scenarios/fgnopic/*.xy; do      # (the fugue live, its picture cut: fugue Task 14)
        n=fgnopic_$(basename "$s" .xy)
        rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
        run "scenario-$n" $B/host/${LN}_fgnopic_host "$s" "$B/scenarios/$n"
    done
fi
# the USB audio input's ten channels as usbtracks.xy records them (tests/usbtracks_check.py: the tracks in their own
# channels, at their level, before their pan; a muted track silent): on the 10-channel simulator, the default build's
# ${LN}_usb10_host or a manifest's own when it sets usb_audio_channels = 10; skipped otherwise
U10=
if [ -z "$MF" ]; then U10=$B/host/${LN}_usb10_host
elif grep -q '^usb_audio_channels *= *10' "$LOOM_MANIFEST"; then U10=$B/host/${LN}_host
fi
for s in tests/scenarios/usb10/*.xy; do
    n=usb10_$(basename "$s" .xy)
    if [ -z "$U10" ]; then echo "  skip scenario-$n (no 10-channel USB audio in this build)"; continue; fi
    rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
    run "scenario-$n" $U10 "$s" "$B/scenarios/$n"
done
[ -n "$U10" ] && run usb-channels "$PY" tests/usbtracks_check.py "$B/scenarios/usb10_usbtracks"
# the USB MIDI host off (Review Focus 2 of the upstream size round: no USB PORT row, a USB-host keyboard enumerates
# nothing, USB device MIDI in and out and the clock as ever): on the default build's ${LN}_dhman_host (Deep Hauser's
# manifest) or a manifest's own when it sets usb_host = false; skipped otherwise
UH=
if [ -z "$MF" ]; then UH=$B/host/${LN}_dhman_host
elif grep -q '^usb_host *= *false' "$LOOM_MANIFEST"; then UH=$B/host/${LN}_host
fi
for s in tests/scenarios/deephauser/*.xy; do
    n=deephauser_$(basename "$s" .xy)
    if [ -z "$UH" ]; then echo "  skip scenario-$n (the USB MIDI host is on in this build)"; continue; fi
    rm -rf "$B/scenarios/$n" && mkdir -p "$B/scenarios/$n"
    run "scenario-$n" $UH "$s" "$B/scenarios/$n"
done
# the dense-hit project for timing the drum hits' set-ups on the unit (private notes): its expects count the
# hits (3 kit tracks x 11 keys on step 1) and it writes the backup the FM-1 restores (hits.loom8)
rm -rf "$B/scenarios/demo-hits" && mkdir -p "$B/scenarios/demo-hits"
run demo-hits $B/host/${LN}_host tools/demos/hits.xy "$B/scenarios/demo-hits"
# every page, engine and type, through the layout audit (tools/layout_sweep.py)
"$PY" tools/layout_sweep.py build/gen/layout_sweep.xy
rm -rf "$B/scenarios/layout_sweep" && mkdir -p "$B/scenarios/layout_sweep"
run layout-sweep $B/host/${LN}_host build/gen/layout_sweep.xy "$B/scenarios/layout_sweep"
# the same in large type (Setup > SEL > LARGE TYPE: its faces from the resource region, built in here)
"$PY" -c "import sys; s = open(sys.argv[1]).read(); open(sys.argv[2], 'w').write(s.replace('wait 300\\n', 'wait 300\\nlarge 1\\n', 1))" \
    build/gen/layout_sweep.xy build/gen/layout_sweep_large.xy
rm -rf "$B/scenarios/layout_sweep_large" && mkdir -p "$B/scenarios/layout_sweep_large"
run layout-sweep-large $B/host/${LN}_host build/gen/layout_sweep_large.xy "$B/scenarios/layout_sweep_large"
# both in large type without the resource region too (an FM-1 updated, its resources not yet written: large type falls
# back to the faces built in, app/gfx_loom.c loom_type): the sweep, and our generator pages (tests/scenarios/
# gen_pages_large.xy, which the scenarios' loop runs with the region, the canonical mode). The region is read at boot,
# so "res 0" and a reboot come before "large 1"
for f in build/gen/layout_sweep_large tests/scenarios/gen_pages_large; do
    "$PY" -c "import sys; s = open(sys.argv[1]).read(); assert 'large 1\\n' in s, sys.argv[1]; \
open(sys.argv[2], 'w').write(s.replace('large 1\\n', 'res 0\\nreboot\\nwait 300\\nlarge 1\\n', 1))" \
        $f.xy build/gen/$(basename $f)_nores.xy
done
for sc in layout_sweep_large gen_pages_large; do
    rm -rf "$B/scenarios/${sc}_nores" && mkdir -p "$B/scenarios/${sc}_nores"
    run ${sc}-nores $B/host/${LN}_host build/gen/${sc}_nores.xy "$B/scenarios/${sc}_nores"
done
[ $FAIL -eq 0 ] && echo "all tests passed" || echo "TESTS FAILED"
exit $FAIL
