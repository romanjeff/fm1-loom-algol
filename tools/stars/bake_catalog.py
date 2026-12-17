# SPDX-License-Identifier: GPL-3.0-only
"""Bake the Stars constellations (tools/stars/catalog.py) and the quarter-wave sine into C.

    python3 -I tools/stars/bake_catalog.py app/seq
        writes app/seq/con_tables.h and app/seq/con_tables.c (the firmware tables)
    python3 -I tools/stars/bake_catalog.py --calc3 PATH/TO/calc3/resources/constellation_catalog.py tests/host
        writes tests/host/con_tables_calc3.c, a TEST-ONLY stand-in for app/seq/con_tables.c: catalogs 0..20 are
        Calc III's own stars (the 131 rows the firmware had before Phase 1, byte for byte), 21..26 are catalog.py's,
        and catalogs 0..20 have no lines. The tests that hold the engine to Calc III and to the frozen prototype
        (con_agree, con_lock, the generator equivalence tests) link it in place of app/seq/con_tables.c. Calc III's
        file is read as text (its _mk rows), never imported or changed.

Stdlib only. Moved from seq-port/constellation/bake_catalog.py (which imported Calc III's module); the maths below
is Calc III's, copied from calc3/resources/constellation_catalog.py (_ra_hms_to_rad, _dec_dms_to_rad, _mag_to_r,
_mk's phi clamp and velocity weight, _center_and_normalize) and calc3/models/constellation.py (x, y, z), so a star's
engine vector and weight are computed exactly as Calc III computes them. Calc III's _mk also takes a midi note; the
engine never used it (the old baker emitted only x, y, z, w and r), so catalog.py's rows leave it out.

Per star the engine table stores the UNIT direction (Q15 int16 x, y, z) of the centred star and its velocity weight
(Q15 uint16): 8 bytes. The radius r only matters for display (the engine's rotation works on the unit vector), so it
is a separate uint8 (Q8) table. Lines are one byte each, i << 4 | j (i < j, both under the catalog's star count).
"""
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import catalog  # noqa: E402

Q15 = 32768
NUM_CALC3 = 21          # catalogs 0..20 are Calc III's constellations


class Point:
    """calc3.models.constellation.ConstellationPoint, the fields the engine uses."""

    def __init__(self, theta, phi, r, velocity_weight):
        self.theta, self.phi, self.r, self.velocity_weight = theta, phi, r, velocity_weight

    @property
    def x(self):
        return self.r * math.sin(self.phi) * math.cos(self.theta)

    @property
    def y(self):
        return self.r * math.sin(self.phi) * math.sin(self.theta)

    @property
    def z(self):
        return self.r * math.cos(self.phi)


# ---- Calc III constellation_catalog.py, copied ----
def _ra_hms_to_rad(hours, minutes, seconds):
    total_hours = hours + minutes / 60.0 + seconds / 3600.0
    return (total_hours / 24.0) * 2.0 * math.pi


def _dec_dms_to_rad(sign, degrees, minutes, seconds):
    total_deg = sign * (degrees + minutes / 60.0 + seconds / 3600.0)
    return math.radians(total_deg)


def _mag_to_r(magnitude):
    r = 1.2 - 0.12 * magnitude
    return max(0.5, min(1.0, r))


def _mk(ra_h, ra_m, ra_s, dec_sign, dec_d, dec_m, dec_s, magnitude):
    theta = _ra_hms_to_rad(ra_h, ra_m, ra_s)
    dec_rad = _dec_dms_to_rad(dec_sign, dec_d, dec_m, dec_s)
    phi = (math.pi / 2.0) - dec_rad
    phi = max(0.0, min(math.pi, phi))
    r = _mag_to_r(magnitude)
    velocity_weight = max(0.4, min(1.0, 1.1 - 0.1 * magnitude))
    return Point(theta, phi, r, velocity_weight)


def _center_and_normalize(points):
    if len(points) < 2:
        return list(points)
    cart = [(p.x, p.y, p.z) for p in points]
    n = len(cart)
    cx = sum(c[0] for c in cart) / n
    cy = sum(c[1] for c in cart) / n
    cz = sum(c[2] for c in cart) / n
    centered = [(x - cx, y - cy, z - cz) for x, y, z in cart]
    max_r = max(math.sqrt(x * x + y * y + z * z) for x, y, z in centered)
    if max_r < 1e-9:
        return list(points)
    result = []
    for i, pt in enumerate(points):
        x, y, z = centered[i]
        x /= max_r
        y /= max_r
        z /= max_r
        r = math.sqrt(x * x + y * y + z * z)
        if r < 1e-9:
            r, phi, theta = 0.05, math.pi / 2.0, 0.0
        else:
            phi = math.acos(max(-1.0, min(1.0, z / r)))
            theta = math.atan2(y, x) % (2.0 * math.pi)
        result.append(Point(theta, phi, r, pt.velocity_weight))
    return result
# ---- end of the Calc III copy ----


def q15_signed(v):
    return max(-32768, min(32767, int(round(v * Q15))))


def q15_unsigned(v):
    return max(0, min(32768, int(round(v * Q15))))


def unit_vec(p):
    return (math.sin(p.phi) * math.cos(p.theta),
            math.sin(p.phi) * math.sin(p.theta),
            math.cos(p.phi))


def star_row(p):
    ux, uy, uz = unit_vec(p)
    return (q15_signed(ux), q15_signed(uy), q15_signed(uz), q15_unsigned(p.velocity_weight))


def sin_table():
    """Quarter wave sin(pi/2 * i/256), i=0..256 plus one pad entry, Q15 uint16."""
    t = [int(round(math.sin(math.pi / 2 * i / 256) * Q15)) for i in range(257)]
    t.append(t[256])
    return t


def calc3_rows(path):
    """Calc III's 21 constellations as (name, [_mk args]) in its registry order, read from its source text."""
    src = open(path, encoding="utf-8").read()
    reg = re.search(r"CONSTELLATIONS: dict\[str, list\[ConstellationPoint\]\] = \{(.*?)\n\}", src, re.S).group(1)
    out = []
    for name, var in re.findall(r'"([^"]+)":\s*([A-Z_]+),', reg):
        blk = re.search(var + r": list\[ConstellationPoint\] = \[(.*?)\n\]", src, re.S).group(1)
        rows = []
        for m in re.finditer(r"_mk\(([^)]*)\)", blk):
            v = [a.strip() for a in m.group(1).split(",")]
            assert len(v) == 9, m.group(0)
            rows.append(tuple(int(a) if re.fullmatch(r"-?\d+", a) else float(a) for a in v[:8]))   # midi dropped
        out.append((name, rows, []))
    return out


def bake(entries):
    """entries: [(name, [_mk args], [(i, j)])] -> rows, r8, starts, lines, line_starts, names, errors."""
    rows, rad, starts, lines, lstarts = [], [], [], [], []
    max_vec_err = max_norm_err = 0.0
    for name, stars, lns in entries:
        starts.append(len(rows))
        lstarts.append(len(lines))
        pts = _center_and_normalize([_mk(*s) for s in stars])
        assert 3 <= len(pts) <= 16, name
        for p in pts:
            r = star_row(p)
            rows.append(r)
            rad.append(max(0, min(255, int(round(p.r * 255)))))
            u = unit_vec(p)
            q = [c / Q15 for c in r[:3]]
            max_vec_err = max(max_vec_err, max(abs(a - b) for a, b in zip(u, q)))
            max_norm_err = max(max_norm_err, abs(math.sqrt(sum(c * c for c in q)) - 1.0))
        for i, j in sorted((min(a, b), max(a, b)) for a, b in lns):
            assert i < j < len(pts), (name, i, j)
            lines.append(i << 4 | j)
    starts.append(len(rows))
    lstarts.append(len(lines))
    return rows, rad, starts, lines, lstarts, [e[0] for e in entries], (max_vec_err, max_norm_err)


# the data's credit, under the licence line of every table made here
CREDIT = ('/* Figures: Stellarium\'s "modern" sky culture, by Stellarium\'s team; positions: the HYG database v4.1 by '
          'astronexus; both CC BY-SA 4.0, changed (tools/stars/catalog.py). */')


def c_body(entries, rows, rad, starts, lines, lstarts, names, banner):
    c = [banner, "/* SPDX-License-Identifier: GPL-3.0-only */", CREDIT, '#include "con_tables.h"', "",
         "const uint16_t con_sin_q15[CON_SIN_TAB_LEN] = {"]
    tab = sin_table()
    for i in range(0, len(tab), 12):
        c.append("    " + ", ".join(str(v) for v in tab[i:i + 12]) + ",")
    c.append("};\n")
    c.append("/* x, y, z (Q15 unit vector), w (velocity weight Q15) */")
    c.append("const con_star_t con_stars[%d] = {" % len(rows))
    for n, s, e in zip(names, starts, starts[1:]):
        c.append("    /* %s */" % n)
        for r in rows[s:e]:
            c.append("    {%d, %d, %d, %d}," % r)
    c.append("};\n")
    c.append("/* radius Q8, display only (not used by the engine) */")
    c.append("const uint8_t con_star_r8[%d] = {" % len(rad))
    for i in range(0, len(rad), 16):
        c.append("    " + ", ".join(str(v) for v in rad[i:i + 16]) + ",")
    c.append("};\n")
    c.append("const uint16_t con_cat_start[CON_NUM_CATALOGS + 1] = {")
    c.append("    " + ", ".join(str(s) for s in starts) + ",")
    c.append("};\n")
    c.append("/* stick-figure lines, i << 4 | j: star i and star j of the catalog (i < j) */")
    c.append("const uint8_t con_cat_line[%d] = {" % max(1, len(lines)))
    for n, s, e in zip(names, lstarts, lstarts[1:]):
        if e > s:
            c.append("    /* %s */ " % n + ", ".join("0x%02x" % v for v in lines[s:e]) + ",")
    if not lines:
        c.append("    0,")
    c.append("};\n")
    c.append("const uint16_t con_cat_line_start[CON_NUM_CATALOGS + 1] = {")
    c.append("    " + ", ".join(str(s) for s in lstarts) + ",")
    c.append("};\n")
    c.append("/* UI names; not needed by the engine. */")
    c.append("const char *const con_cat_name[CON_NUM_CATALOGS] = {")
    for n in names:
        c.append('    "%s",' % n)
    c.append("};")
    return "\n".join(c) + "\n"


def header(n_cat, n_rows, n_lines):
    tab = sin_table()
    return "\n".join([
        "/* Generated by tools/stars/bake_catalog.py from tools/stars/catalog.py. Do not edit. */",
        "/* SPDX-License-Identifier: GPL-3.0-only */",
        CREDIT,
        "#ifndef CON_TABLES_H", "#define CON_TABLES_H",
        '#include "constellation.h"',
        "#define CON_NUM_CATALOGS %d" % n_cat,
        "#define CON_TOTAL_STARS %d" % n_rows,
        "#define CON_TOTAL_LINES %d" % n_lines,
        "#define CON_SIN_TAB_LEN %d" % len(tab),
        "extern const uint16_t con_sin_q15[CON_SIN_TAB_LEN];",
        "/* (unsized: the test-only tests/host/con_tables_calc3.c defines them with Calc III's star count) */",
        "extern const con_star_t con_stars[];               /* CON_TOTAL_STARS here */",
        "extern const uint8_t con_star_r8[];                /* CON_TOTAL_STARS here */",
        "extern const uint16_t con_cat_start[CON_NUM_CATALOGS + 1];",
        "extern const uint8_t con_cat_line[];               /* CON_TOTAL_LINES here; i << 4 | j */",
        "extern const uint16_t con_cat_line_start[CON_NUM_CATALOGS + 1];",
        "extern const char *const con_cat_name[CON_NUM_CATALOGS];",
        "#endif", ""])


def main():
    args = sys.argv[1:]
    calc3 = None
    if args and args[0] == "--calc3":
        calc3, args = args[1], args[2:]
    outdir = args[0] if args else "."
    new = [(n, list(s), list(l)) for n, s, l in catalog.CATALOG]
    if calc3:
        old = calc3_rows(calc3)
        assert [e[0] for e in old] == [e[0] for e in new[:NUM_CALC3]], "Calc III's order differs from catalog.py's"
        entries = old + new[NUM_CALC3:]
    else:
        entries = new
    rows, rad, starts, lines, lstarts, names, (vec_err, norm_err) = bake(entries)
    assert starts[-1] <= 65535 and lstarts[-1] <= 65535
    if calc3:
        path = os.path.join(outdir, "con_tables_calc3.c")
        banner = ("/* Generated by tools/stars/bake_catalog.py --calc3. Do not edit. TEST ONLY: never linked into the firmware.\n"
                  " * Stands in for app/seq/con_tables.c in the tests that hold the engine to Calc III and to the frozen\n"
                  " * prototype (con_agree, con_lock, gen_seq_build.sh). Catalogs 0..20 are Calc III's stars (the 131 rows\n"
                  " * the firmware had before Phase 1), 21..26 are the firmware's; 0..20 have no lines. */")
        with open(path, "w", newline="\n") as f:
            f.write(c_body(entries, rows, rad, starts, lines, lstarts, names, banner))
        print("wrote %s" % path)
    else:
        banner = "/* Generated by tools/stars/bake_catalog.py from tools/stars/catalog.py. Do not edit. */"
        with open(os.path.join(outdir, "con_tables.h"), "w", newline="\n") as f:
            f.write(header(len(names), len(rows), len(lines)))
        with open(os.path.join(outdir, "con_tables.c"), "w", newline="\n") as f:
            f.write(c_body(entries, rows, rad, starts, lines, lstarts, names, banner))
        print("wrote %s/con_tables.h, con_tables.c" % outdir)
    name_bytes = sum(len(n) + 1 for n in names)
    print("catalogs=%d stars=%d lines=%d" % (len(names), len(rows), len(lines)))
    print("ROM sin table: %d B" % (2 * len(sin_table())))
    print("ROM stars: %d B (8 B/star x,y,z,w); radius (display): %d B" % (8 * len(rows), len(rad)))
    print("ROM lines: %d B; cat_start + line_start: %d B" % (len(lines), 2 * (len(starts) + len(lstarts))))
    print("ROM names (strings only, no pointers): %d B" % name_bytes)
    print("Q15 unit-vector max component error: %.3e (LSB=%.3e)" % (vec_err, 1.0 / Q15))
    print("Q15 unit-vector max |norm-1|: %.3e" % norm_err)


if __name__ == "__main__":
    main()
