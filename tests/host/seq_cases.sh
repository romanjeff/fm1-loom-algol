#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The sequencer's, the song machine's and lz.c's fingerprint cases (tests/host/seq_cases.c; up U12d) on the host, in the
# configurations the device self-test is built in, each against its reference (tests/host/data/seq_cases_CFG.txt, saved
# once at up U12d: `seq_cases.sh save`, never again for a change that must not move an event):
#   default   the environment as it is (app/fm1.toml's simulator: every pack, the song module held back)
#   dhsong    Deep Hauser + song: LOOM_PACKS=fiber LOOM_MODS=song LOOM_SONG_LIVE=1 (the signature pack Fiber Art)
#   bnsong    BeatNick + song + photo: LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 LOOM_MODS=song LOOM_SONG_LIVE=1 (its photo gate)
# each twice: as JieLi's builds compile seq.c, and with FM1B_TOOLCHAIN_LLVM=1 (mod12 / fdiv12 out of line, build.py's
# toolchain = "llvm"): the two must give the same lines. Also: seq basic's h32 is seqhash_test's baseline hash
# (port/seq_stream_baseline.txt), so this driver's words are seqhash's. The generated headers are left as the default.
#   sh tests/host/seq_cases.sh [save]
#   sh tests/host/seq_cases.sh one CFG OUT [extra cc flags]    one configuration's lines into OUT (the self-test's tools)
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
build_one() {   # build_one CFG OUT [flags]: the lines of configuration CFG into OUT
    cfg=$1; out=$2; shift 2
    case $cfg in
        default) ev="" ;;
        dhsong) ev="LOOM_PACKS=fiber LOOM_MODS=song LOOM_SONG_LIVE=1" ;;
        bnsong) ev="LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 LOOM_MODS=song LOOM_SONG_LIVE=1" ;;
        *) echo "seq_cases: no configuration $cfg"; exit 2 ;;
    esac
    env $ev "$PY" tools/gen_mods.py build/gen/mods.h
    env $ev "$PY" tools/gen_packs.py build/gen/packs.h
    env $ev "$PY" tools/gen_styles.py build/gen/styles.h
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST -DSEQ_CASES_MAIN "$@" \
        -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include -Itests/host -o build/host/seq_cases \
        tests/host/seq_cases.c app/seq/seq.c app/seq/pattern.c app/seq/constellation.c app/seq/con_tables.c app/seq/euclid.c \
        app/seq/nebula.c app/seq/neb_tables.c app/seq/song.c
    build/host/seq_cases --h32 > "$out"
}
restore() {
    "$PY" tools/gen_mods.py build/gen/mods.h
    "$PY" tools/gen_packs.py build/gen/packs.h
    "$PY" tools/gen_styles.py build/gen/styles.h
}
if [ "${1:-}" = one ]; then
    cfg=$2; out=$3; shift 3
    build_one "$cfg" "$out" "$@"
    restore
    exit 0
fi
FAIL=0
for cfg in default dhsong bnsong; do
    build_one $cfg build/host/seq_cases_$cfg.txt
    build_one $cfg build/host/seq_cases_${cfg}_llvm.txt -DFM1B_TOOLCHAIN_LLVM=1
    ref=tests/host/data/seq_cases_$cfg.txt
    n=$(wc -l < build/host/seq_cases_$cfg.txt)
    if ! cmp -s build/host/seq_cases_$cfg.txt build/host/seq_cases_${cfg}_llvm.txt; then
        echo "seq_cases $cfg: the LLVM helpers' lines differ from JieLi's:"; diff build/host/seq_cases_$cfg.txt build/host/seq_cases_${cfg}_llvm.txt | head -10; FAIL=1
    fi
    base=$(sed -n 's/.*hash=0x\([0-9a-f]*\).*/\1/p' port/seq_stream_baseline.txt)
    if ! grep -q "^h32	seq basic	$base	" build/host/seq_cases_$cfg.txt; then
        echo "seq_cases $cfg: seq basic is not seqhash's baseline ($base)"; FAIL=1
    fi
    for k in $(grep -n '^h32	lz ' build/host/seq_cases_$cfg.txt | cut -d: -f1); do   # (each lz case: packed, unpacked equal)
        rc=$(build/host/seq_cases --h32 --dump $((k - 1)) | grep '^w ' | tail -4 | cut -c3- | tr '\n' ' ')
        case "$rc" in
            "00000000 "*" 00000000 00000001 ") ;;
            *) echo "seq_cases $cfg: lz case $k: return codes $rc (want 0, n, 0, equal 1)"; FAIL=1 ;;
        esac
    done
    if [ "${1:-}" = save ]; then
        cp build/host/seq_cases_$cfg.txt $ref
        echo "seq_cases $cfg: $n cases saved to $ref"
    elif cmp -s $ref build/host/seq_cases_$cfg.txt; then
        echo "seq_cases $cfg: $n cases, all the same (JieLi's and the LLVM helpers')"
    else
        echo "seq_cases $cfg: differs from $ref:"; diff $ref build/host/seq_cases_$cfg.txt | head -20; FAIL=1
    fi
done
restore
exit $FAIL
