# SPDX-License-Identifier: GPL-3.0-only
"""The Stars catalog data (tools/stars/catalog.py): 27 constellations, 3..16 stars each, stick-figure lines.

    python3 -I tests/host/con_catalog_check.py

Checks the transcribed data itself, before baking: the count, the order of the first 21 (saved projects store the
catalog number), the zodiac, the star counts the engine can hold, the lines (valid, no repeats, every star on one) and
the ranges of every row. Stdlib only.
"""
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "stars"))
import catalog  # noqa: E402

# app/seq/con_tables.c con_cat_name before Phase 1: a saved project's catalog number must keep its constellation
TODAY = ["Orion", "Ursa Major", "Cassiopeia", "Scorpius", "Southern Cross", "Leo", "Gemini", "Taurus", "Perseus",
         "Andromeda", "Lyra", "Cygnus", "Aquila", "Corona Borealis", "Hercules", "Draco", "Ursa Minor", "Sagittarius",
         "Aquarius", "Centaurus", "Canis Major"]
NEW = ["Aries", "Cancer", "Virgo", "Libra", "Capricornus", "Pisces"]
ZODIAC = ["Aries", "Taurus", "Gemini", "Cancer", "Leo", "Virgo", "Libra", "Scorpius", "Sagittarius", "Capricornus",
          "Aquarius", "Pisces"]

errors = []


def err(msg):
    errors.append(msg)


cat = catalog.CATALOG
names = [e[0] for e in cat]
if len(cat) != 27:
    err("expected 27 catalogs, got %d" % len(cat))
if names[:21] != TODAY:
    err("the first 21 names differ from today's con_cat_name: %s" % names[:21])
if names[21:] != NEW:
    err("catalogs 21..26 must be %s, got %s" % (NEW, names[21:]))
for z in ZODIAC:
    if z not in names:
        err("zodiac constellation missing: %s" % z)
if len(set(names)) != len(names):
    err("duplicate names")

total_stars = total_lines = 0
for name, stars, lines in cat:
    n = len(stars)
    total_stars += n
    total_lines += len(lines)
    if not 3 <= n <= 16:
        err("%s: %d stars, must be 3..16" % (name, n))
    seen = set()
    on = set()
    for ln in lines:
        if len(ln) != 2:
            err("%s: line %r is not a pair" % (name, ln))
            continue
        i, j = ln
        if not (isinstance(i, int) and isinstance(j, int) and 0 <= i < n and 0 <= j < n):
            err("%s: line %r has an index outside 0..%d" % (name, ln, n - 1))
            continue
        if i == j:
            err("%s: line %r joins a star to itself" % (name, ln))
        key = (min(i, j), max(i, j))
        if key in seen:
            err("%s: line %r repeats" % (name, ln))
        seen.add(key)
        on.update(key)
    for k in range(n):
        if k not in on:
            err("%s: star %d is on no line" % (name, k))
    for k, s in enumerate(stars):
        ra_h, ra_m, ra_s, sign, dd, dm, ds, mag = s
        ra = ra_h + ra_m / 60.0 + ra_s / 3600.0
        dec = sign * (dd + dm / 60.0 + ds / 3600.0)
        if sign not in (1, -1):
            err("%s star %d: dec sign %r" % (name, k, sign))
        if not (0 <= ra_m < 60 and 0 <= ra_s < 60 and 0 <= dm < 60 and 0 <= ds < 60):
            err("%s star %d: minutes/seconds out of range" % (name, k))
        if not 0.0 <= ra < 24.0:
            err("%s star %d: RA %.4f h outside 0..24" % (name, k, ra))
        if not -90.0 <= dec <= 90.0:
            err("%s star %d: Dec %.4f outside -90..90" % (name, k, dec))
        if not -1.5 <= mag <= 6.5:
            err("%s star %d: magnitude %.2f outside -1.5..6.5" % (name, k, mag))
    if len(set(stars)) != n:
        err("%s: a star row repeats" % name)

if errors:
    for e in errors:
        print("FAIL:", e)
    print("con_catalog_check: %d problems" % len(errors))
    sys.exit(1)
print("con_catalog_check: %d catalogs, %d stars, %d lines, ok" % (len(cat), total_stars, total_lines))
