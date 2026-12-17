#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""up U13a (sweep 2026-11-30 T1 + C1): a restore with LOOM-8's pooled store, and what it does without room.
  1. restore_room_app.h from app/app.h's own lines (the object map, the pool, its placeholder rule, the backup list,
     the magic and version: never a copy that could drift), then tests/host/restore_room_test.c on fm1-base's
     backup.c + storage.c (cc -Werror), the FM-1's projects saved twice (previous copies): the refusal (no flash
     write at all, every previous copy kept, the blocks needed and free told), a torn save's fallback kept, HOME and
     the timeout keeping previous copies while erased room lasts, rs_room's placeholders and its errors, the rule
     B + C <= 20, a restore with room (and with the host gone after SEL), measured song projects
  2. a control: the same test built with upstream's old way (RS_NOROOM_REWRITE) must FAIL (the refusal is what passes)
  3. upstream's old way is in no build of ours: RS_NOROOM_REWRITE is defined nowhere but this test and base's tests,
     and backup.c compiles rs_rewrite only with it
  4. the FM-1's own words for it (base/device/main_fm1.c usb_cmd: device code, not on the host): "NO ROOM TO RESTORE"
     and "NOTHING CHANGED" for RS_E_ROOM; base/tools/fm1_backup.py says 32 in words (tests/backup_tool_test.py runs it)
  restore_room_test.py [OUTDIR]"""
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "app/build/tests"
fails = 0


def ok(cond, what):
    global fails
    print("  %s %s" % ("ok  " if cond else "FAIL", what))
    fails += not cond


def defines(text, names):
    """each #define NAME ... of text whole (its continuation lines too), and the OBJ enum line"""
    lines, out, i = text.split("\n"), [], 0
    want = set(names)
    while i < len(lines):
        ln = lines[i]
        m = re.match(r"#define\s+(\w+)", ln)
        if (m and m.group(1) in want) or ln.startswith("enum { OBJ_PANEL"):
            out.append(ln)
            if m:
                want.discard(m.group(1))
            while ln.rstrip().endswith("\\") and i + 1 < len(lines):
                i += 1
                ln = lines[i]
                out.append(ln)
        i += 1
    return out, want


app_h = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), (ROOT / "app/app.h").read_text(), flags=re.S)
NAMES = ["NPROJ", "PROJ_NOBJ", "OBJ_PROJ", "APP_STORE_MAP", "APP_STORE_POOL", "APP_STORE_POOL_BASE", "APP_STORE_POOL_N",
         "APP_STORE_POOL_OLD", "APP_STORE_POOL_OBJ0", "APP_STORE_POOL_OBJN", "APP_STORE_POOL_EMPTY", "APP_BACKUP_OBJS",
         "APP_BACKUP_MAGIC", "APP_BACKUP_VERSION", "APP_BACKUP_BUF"]
got, missing = defines(app_h, NAMES)
ok(not missing and any(ln.startswith("enum { OBJ_PANEL") for ln in got),
   "app/app.h: the store's lines found (%s)" % (", ".join(sorted(missing)) or "all %d" % len(NAMES)))
OUT.mkdir(parents=True, exist_ok=True)
hdr = OUT / "restore_room_app.h"
hdr.write_text("/* from app/app.h by tests/host/restore_room_test.py: do not edit */\n#pragma once\n"
               "extern uint8_t loom_io_buf[];\n" + "\n".join(got) + "\n")

CC = os.environ.get("CC", "cc")
src = ROOT / "tests/host/restore_room_test.c"


def build_run(name, extra):
    exe = OUT / name
    c = subprocess.run([CC, "-std=c99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O2", *extra,
                        "-I", str(ROOT / "base/include"), "-I", str(OUT), "-o", str(exe), str(src)],
                       capture_output=True, text=True)
    if c.returncode:
        return c.returncode, "compile:\n" + c.stderr[-2000:]
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


rc, log = build_run("restore_room_test", [])
print("\n".join("    " + ln for ln in log.rstrip().split("\n")))
ok(rc == 0 and "restore room test passed" in log and " FAIL" not in log,
   "restore_room_test.c (LOOM-8's store, refusal C1): exit %d" % rc)
rc2, log2 = build_run("restore_room_oldway", ["-DROOM_TEST_OLDWAY"])
ok(rc2 != 0 and "three large projects over three: refused" in log2 and
   re.search(r"three large projects over three: refused.* FAIL", log2) is not None,
   "control: built with upstream's old way (RS_NOROOM_REWRITE) the refusal's check FAILS (exit %d)" % rc2)

# 3. the old way in no build of ours
hits = []
for top in ("app", "builds", "tools", "port", "base/device", "base/include", "base/tools", "base/host", "base/bsp"):
    for p in (ROOT / top).rglob("*"):
        if p.is_file() and p.suffix in (".c", ".h", ".py", ".toml", ".sh", ".S", ".ld") and "build" not in p.parts:
            t = p.read_text(errors="replace")
            for m in re.finditer(r"RS_NOROOM_REWRITE", t):
                hits.append((str(p.relative_to(ROOT)), t[max(0, m.start() - 30):m.end()]))
bk = (ROOT / "base/device/backup.c").read_text()
defs = [h for h in hits if re.search(r"(#\s*define|-D)\s*RS_NOROOM_REWRITE", h[1])]
ok(not defs, "RS_NOROOM_REWRITE defined by no build file (app/, builds/, tools/, port/, base/ but its tests): %s"
   % (defs or "none"))
ok(len(re.findall(r"#if defined APP_STORE_POOL && defined RS_NOROOM_REWRITE", bk)) == 2 and
   len(re.findall(r"#if defined APP_STORE_POOL && !defined RS_NOROOM_REWRITE", bk)) == 3 and
   re.search(r"!defined RS_NOROOM_REWRITE\n    if \(rs_late\) \{[^}]*rc = RS_E_ROOM;", bk) is not None,
   "backup.c: rs_rewrite and its call only with RS_NOROOM_REWRITE; without it rs_late is RS_E_ROOM (a backstop)")
m = re.search(r"!defined RS_NOROOM_REWRITE\n    if \(\(rc = rs_room\(len, &why\)\) != 0\)[^\n]*\n        goto out;\n"
              r"#endif\n#ifdef APP_STORE_POOL\n    st_pool_read\(\);[^\n]*\n    rs_taken = 0;", bk)
ok(m is not None and bk.find("rs_room(len, &why)") < bk.find("if ((rc = rs_stage(e)) != 0)"),
   "backup.c: rs_room (the room from the records) runs before any rs_stage: a refusal writes nothing (up U13a fix I1(a))")
ok(re.search(r"rs_note\(rc \? RS_FAIL_ADDR \| \(uint32_t\)rc \| why : RS_OK_ADDR\)", bk) is not None,
   "backup.c: the host told the blocks needed and free with 32 (why: need << 8 | free << 16; review M1)")
ok(re.search(r"RS_E_ROOM = 32 \}", bk) is not None, "backup.c: RS_E_ROOM is 32 (clear of upstream's 1..13)")

# 4. the words
mf = (ROOT / "base/device/main_fm1.c").read_text()
m = re.search(r"app_say\(rc == RS_E_PLAYING \? \"STOP FIRST\" : rc == RS_E_ROOM \? \"NO ROOM TO RESTORE\" : "
              r"\"RESTORE FROM USB\",(.*?)\);", mf, re.S)
ok(m is not None and re.search(r"rc == RS_E_ROOM \? \"NOTHING CHANGED\"", m.group(1)) is not None,
   "main_fm1.c usb_cmd: RS_E_ROOM said as \"NO ROOM TO RESTORE\" / \"NOTHING CHANGED\" (source; device code)")
tool = (ROOT / "base/tools/fm1_backup.py").read_text()
ok(re.search(r"^ROOM = 32\b", tool, re.M) is not None and "32: \"room on the FM-1" in tool,
   "base/tools/fm1_backup.py: 32 in words")

print("restore room: %d FAIL" % fails if fails else "restore room: ok")
sys.exit(1 if fails else 0)
