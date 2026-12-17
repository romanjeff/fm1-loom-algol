#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8 sm B2c (upstream fm1-loom 496ed04, fm1-base c8e0599's APP_BACKUP_BUF): project.c's object buffer
(loom_io_buf, PLAT_STORE_MAX bytes, in the pool) is lent to fm1-base's restore and resource transfer (backup.c / res.c
bu_buf), which then keep none of their own: 3,840 B of .bss less, the pool the same. Why the two never use it at the
same time, checked here on the sources (and on a built image when one is given):
  1. the app's users of the buffer are project.c's save and load (each fills and empties it within one call),
     samples.c's upload over SysEx (its staged header kept between the upload's frames, main loop; END checks it
     before anything is written, so a restore in the middle, as a save in the middle already, makes END refuse) and
     the simulator's host.c; nothing an interrupt or the second core runs (engine.c, dsp/, seq/, the drum and voice
     renders) names it;
  2. fm1-base runs a restore (restore_rx) and a resource transfer (res_rx) only from usb_cmd, synchronously, in the main
     loop between two app frames: the app's frame is not running meanwhile; the hooks they call back (unity.c rs_* and
     bu_*) call into the app only through app_panic, app_backup_playing / flush / hold and, last, app_backup_restored
     (rs_reload, after the last object went from the buffer to the flash), and app_panic touches no project code;
  3. the buffer is big enough for one object (storage.c ST_PAYLOAD_MAX) and lies in the pool;
  4. with an image (an ELF: app/build/$LOOM_NAME.elf), loom_io_buf is in .pool, at least ST_PAYLOAD_MAX bytes, and
     backup.c's own bu_buf is gone.
  backup_buf_test.py [APP.elf]"""
import os
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
fails = 0


def ok(cond, what):
    global fails
    print("  %s %s" % ("ok  " if cond else "FAIL", what))
    fails += not cond


def src(rel):
    return (ROOT / rel).read_text(errors="replace")


def strip_comments(t):
    t = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


def body(text, name):
    """the body of C function name in text (comments stripped), '' when not found"""
    t = strip_comments(text)
    m = re.search(r"\b" + re.escape(name) + r"\s*\([^;{)]*\)\s*\{", t)
    if not m:
        return ""
    i, depth = m.end(), 1
    while depth and i < len(t):
        depth += {"{": 1, "}": -1}.get(t[i], 0)
        i += 1
    return t[m.end():i]


# 3. the definitions
app_h, proj = strip_comments(src("app/app.h")), strip_comments(src("app/project.c"))
ok(re.search(r"#define\s+APP_BACKUP_BUF\s+loom_io_buf\b", app_h) is not None and
   re.search(r"extern\s+uint8_t\s+loom_io_buf\s*\[\s*\]\s*;", app_h) is not None,
   "app.h lends loom_io_buf to fm1-base's restore (APP_BACKUP_BUF)")
m = re.search(r"^\s*uint8_t\s+loom_io_buf\s*\[\s*PLAT_STORE_MAX\s*\]\s*__attribute__\s*\(\(\s*aligned\s*\(\s*4\s*\)\s*\)\)"
              r"\s*PLAT_POOL\s*;", proj, re.M)
ok(m is not None and re.search(r"^\s*static\s+uint8_t\s+io_buf\b", proj, re.M) is None,
   "project.c: loom_io_buf[PLAT_STORE_MAX], not static, 4-aligned, in the pool (PLAT_POOL); no io_buf of its own")
store = strip_comments(src("base/device/storage.c"))
plat = strip_comments(src("base/include/plat.h"))
sec = int(re.search(r"#define\s+ST_SECTOR\s+(0x[0-9A-Fa-f]+|\d+)u?", store).group(1), 0)
poff = int(re.search(r"#define\s+ST_PAYLOAD_OFF\s+(0x[0-9A-Fa-f]+|\d+)u?", store).group(1), 0)
smax = int(re.search(r"#define\s+PLAT_STORE_MAX\s+(\d+)u?", plat).group(1))
ok(smax >= sec - poff, f"the buffer ({smax} B) holds one object (storage.c ST_PAYLOAD_MAX {sec - poff} B)")

# 1. the app's users
users = []
for p in sorted((ROOT / "app").rglob("*.[ch]")):
    if "build" in p.relative_to(ROOT / "app").parts:
        continue
    if re.search(r"\b(loom_)?io_buf\b", strip_comments(p.read_text(errors="replace"))):
        users.append(str(p.relative_to(ROOT)))
ok(set(users) <= {"app/app.h", "app/project.c", "app/samples.c", "app/host.c"} and "app/project.c" in users,
   f"only project.c, samples.c's upload (and the simulator's host.c) use the buffer: {', '.join(users)}")
smp = src("app/samples.c")
end = body(smp, "sb_end")
ok(re.search(r"#define\s+sb_hdr\s+io_buf\b", strip_comments(smp)) is not None and
   0 <= end.find("SMP_BANK_MAGIC") < end.find("sb_write("),
   "samples.c: an upload's staged header (kept in the buffer between its frames) is checked at END before anything "
   "is written: a restore in the middle spoils it and END refuses it, as a save in the middle")
host = src("app/app.c")
ok(re.search(r"#ifdef\s+PLAT_HOST\s*\n\s*#include\s+\"host\.c\"", host) is not None, "host.c is the simulator's only")

# 2. fm1-base's sequencing
main = src("base/device/main_fm1.c")
mt = strip_comments(main)
calls = {f: [m.start() for m in re.finditer(r"\b" + f + r"\s*\(", mt)] for f in ("restore_rx", "res_rx", "usb_cmd")}
uc = body(main, "usb_cmd")
ok(uc.count("restore_rx(") == len(calls["restore_rx"]) == 1 and uc.count("res_rx(") == len(calls["res_rx"]) <= 1,
   "a restore and a resource transfer run only from usb_cmd")
ok("app_frame" not in uc and "app_input_only" not in uc, "usb_cmd runs no app frame")
loop = re.search(r"usb_cmd\(ota_service\(\)\);.*?app_frame\(\);", mt, re.S)
ok(len(calls["usb_cmd"]) == 2 and loop is not None, "usb_cmd runs from the main loop, between two app frames")
unity = src("base/device/unity.c")
backup, res = src("base/device/backup.c"), src("base/device/res.c")
allowed = {"app_panic", "app_backup_playing", "app_backup_restored", "app_backup_flush", "app_backup_hold"}
hooks = ["rs_fetch", "rs_note", "rs_playing", "rs_screen", "rs_begin", "rs_show", "rs_ask", "rs_reload", "rs_rec_erase",
         "rs_rec_prog", "rs_rec_read", "bu_room", "bu_send", "bu_flush", "bu_hold", "ota_idle"]
seen = set()
for h in hooks:
    seen |= set(re.findall(r"\b(app_\w+)\s*\(", body(unity, h)))
ok(seen <= allowed, f"the restore's hooks call into the app only through {', '.join(sorted(seen))}")
ok(not re.search(r"\bapp_(frame|input_only|ui_init)\s*\(", strip_comments(backup) + strip_comments(res)),
   "backup.c and res.c call no app frame")
rr = body(backup, "restore_rx")
ok(rr.count("rs_reload(") >= 1 and rr.find("rs_reload(") > max(rr.rfind("bu_buf"), rr.find("rs_rewrite(")),
   "restore_rx reloads the app (app_backup_restored) only after its last use of the buffer (every rs_reload)")
pan = body(src("app/app.c"), "app_panic") or body(src("app/ui.c"), "app_panic")
ok(pan != "" and not re.search(r"\b(project_\w+|io_buf|loom_io_buf|autosave)\b", pan),
   "app_panic touches no project code nor the buffer")
bb = strip_comments(backup)
ok(re.search(r"#ifdef\s+APP_BACKUP_BUF\s*\n\s*extern\s+uint8_t\s+APP_BACKUP_BUF\s*\[\s*\]\s*;\s*\n\s*#define\s+bu_buf\s+"
             r"APP_BACKUP_BUF", bb) is not None, "backup.c takes the app's buffer as bu_buf when lent")


# 4. the image
def elf_syms(path):
    """{name: (section name, size)} of an ELF32 little-endian file's symbols"""
    d = Path(path).read_bytes()
    assert d[:4] == b"\x7fELF" and d[4] == 1 and d[5] == 1, "ELF32 LE"
    shoff, = struct.unpack_from("<I", d, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x2E)
    sh = [struct.unpack_from("<IIIIIIIIII", d, shoff + i * shentsize) for i in range(shnum)]
    names = sh[shstrndx]

    def nm(tab, o):
        s = d[tab[4] + o:]
        return s[:s.index(b"\0")].decode()
    secname = [nm(names, s[0]) for s in sh]
    out = {}
    for s in sh:
        if s[1] != 2:                                   # SHT_SYMTAB
            continue
        strtab = sh[s[6]]
        for k in range(s[5] // 16):
            st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from("<IIIBBH", d, s[4] + 16 * k)
            if st_name:
                out[nm(strtab, st_name)] = (secname[st_shndx] if st_shndx < len(secname) else "", st_size)
    return out


elf = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / "app" / "build" / (os.environ.get("LOOM_NAME", "loom") + ".elf"))
if Path(elf).is_file():
    syms = elf_syms(elf)
    sec_, size = syms.get("loom_io_buf", ("", 0))
    ok(sec_ == ".pool" and size >= sec - poff, f"{Path(elf).name}: loom_io_buf in {sec_ or '(none)'}, {size} B")
    ok("bu_buf" not in syms, f"{Path(elf).name}: backup.c keeps no bu_buf of its own"
       + (f" (it has one: {syms['bu_buf'][0]}, {syms['bu_buf'][1]} B)" if "bu_buf" in syms else ""))
else:
    print(f"  skip the image check (no {elf})")
print("backup_buf: %s" % ("all passed" if not fails else "%d FAILED" % fails))
sys.exit(1 if fails else 0)
