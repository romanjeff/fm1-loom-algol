#!/usr/bin/env python3
"""Checks a fixture store file: OBJ_NOBJ records (23 before OBJ_BLE, 24 since; a store file of either is accepted) of int32 length + bytes (app/host.c storesave). Slot 1's
settings are record 2 (magic 'LOM8', then the format word, 3804 bytes) and the stream header is record 3 (format
word 2, raw length, raw CRC, packed length).
Usage: python3 -I check_store.py FILE FORMAT RAWLEN"""
import struct
import sys


def main():
    path, fmt, rawlen = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    data = open(path, "rb").read()
    recs, pos = [], 0
    while pos < len(data):
        (n,) = struct.unpack_from("<i", data, pos)
        pos += 4
        recs.append(data[pos:pos + max(n, 0)])
        pos += max(n, 0)
    assert pos == len(data), "trailing bytes"
    assert len(recs) in (23, 24), "records: %d" % len(recs)
    magic, f = struct.unpack_from("<II", recs[2], 0)
    assert magic == 0x384D4F4C, hex(magic)
    assert len(recs[2]) == 3804, len(recs[2])
    assert f == fmt, "format word %d" % f
    stream_fmt, raw = struct.unpack_from("<II", recs[3], 0)
    assert stream_fmt == 2, "stream format word %d" % stream_fmt
    assert raw == rawlen, "raw length %d" % raw
    print("ok: %s format %d, raw length %d, %d records" % (path, f, raw, len(recs)))


main()
