#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""base/tools/fm1_resources.py finds our builds and writes their resource image (NAME-res.bin): a simulated "Algol
FM-1", a simulated "BeatNick FM-1" and a "Deep Hauser FM-1" (the manifests' usb_product, FM-1_83 / 84 / 86xxxx), each
beside other MIDI gear, take the image whole. A characterization test (Task 9): fm1-base finds a port by "FM-1" in its
name (fm1ports.py PORT_RE), so it passed the first time; it guards that our product names keep matching. Stdlib only.
    python3 tests/host/res_tool_test.py"""
import io
import queue
import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "base" / "tools"))
import fm1_backup as B  # noqa: E402
import fm1_install as I  # noqa: E402
import fm1_resources as R  # noqa: E402

I.DELAY.update(hs=0.2)
B.DELAY.update(poll=0.05, first=1.0, idle=1.0)


def manifest(build):
    """(usb_product, id_prefix) of builds/BUILD.toml"""
    t = (ROOT / "builds" / f"{build}.toml").read_text()
    return (re.search(r'^usb_product\s*=\s*"([^"]*)"', t, re.M)[1], re.search(r'^id_prefix\s*=\s*"([^"]*)"', t, re.M)[1])


def res_file(payload):
    """a NAME-res.bin as base/tools/build.py writes it: magic, length, CRC-32, padding, the header's CRC-32"""
    head = struct.pack("<3I", R.MAGIC, len(payload), zlib.crc32(payload)) + bytes(16)
    return head + struct.pack("<I", zlib.crc32(head)) + payload


def dev_identity(text):
    body = bytes([0x00, 0x59, 0x11, 0, 0, 0]) + text.encode().ljust(27, b"\0") + b"\0"
    return b"\xF0" + I.pack7(body) + b"\xF7"


def dev_request(addr, n):
    """a read request (device -> host), as fm1_install.parse_request reads it"""
    u = bytearray([0x00, 0x59, 0x30, 0, 0, 0, 0]) + addr.to_bytes(4, "little") + n.to_bytes(3, "little")
    u.append(~sum(u[6:14]) & 0xFF)
    return b"\xF0" + I.pack7(bytes(u)) + b"\xF7"


class Fake:
    """an FM-1 on port `port` (and other gear on others): the handshake answered with `ident`; a resource request
    (0x44: length, CRC-32) pulled in 512-byte reads, then reported done (B.OK_ADDR)"""

    def __init__(self, port, ident):
        self.port, self.ident, self.got, self.want, self.opened = port, ident, bytearray(), None, []

    def input_names(self):
        return ["Microsoft GS Wavetable Synth", "Some Keyboard MIDI 1", self.port]

    output_names = input_names

    def open(self, i, o):
        self.opened.append(i)
        return Link(self, i == self.port)


class Link:
    def __init__(self, dev, mine):
        self.dev, self.mine, self.q, self.lost = dev, mine, queue.Queue(), False

    def drain(self):
        while not self.q.empty():
            self.q.get()

    def read(self, timeout):
        try:
            return self.q.get(timeout=max(timeout, 0))
        except queue.Empty:
            return None

    def close(self):
        pass

    def send(self, pkt):
        if not self.mine:                          # other gear: says nothing
            return True
        d = self.dev
        if pkt == I.HS_QUERY:
            self.q.put(dev_identity(d.ident))
            return True
        f = B.parse_frame(pkt)
        if f and f[0] == R.RES_REQ:
            d.want = struct.unpack("<II", f[1])
            self.q.put(dev_request(0, min(512, d.want[0])))
            return True
        u = I.unpack7(pkt[1:-1])                   # a response: 00 59 30 len16 00 fl addr4 n3 data sum
        if u[:3] == b"\x00\x59\x30" and d.want:
            addr, n = int.from_bytes(u[7:11], "little"), int.from_bytes(u[11:14], "little")
            if addr == len(d.got):
                d.got += u[14:14 + n]
            nxt = len(d.got)
            self.q.put(dev_request(nxt, min(512, d.want[0] - nxt)) if nxt < d.want[0] else dev_request(B.OK_ADDR, 0))
        return True


def check(build, serial):
    product, prefix = manifest(build)
    payload = bytes((i * 7 + 3) & 0xFF for i in range(1500))
    path = ROOT / "build" / "gen" / f"res_tool_{build}.bin"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(res_file(payload))
    dev = Fake(product, prefix + serial)
    out = io.StringIO()
    rc = R.run(dev, str(path), None, out)
    assert rc == 0, (build, rc, out.getvalue())
    assert dev.opened and dev.opened[-1] == product, (build, dev.opened)
    assert prefix + serial in out.getvalue() and product in out.getvalue(), out.getvalue()
    assert bytes(dev.got) == payload and dev.want == (len(payload), zlib.crc32(payload)), build
    print(f"ok   {build}: fm1_resources found {product!r} ({prefix}{serial}) and wrote {len(payload)} B")


if __name__ == "__main__":
    assert manifest("algol")[0] == "Algol FM-1" and manifest("beatnick")[0] == "BeatNick FM-1"
    assert manifest("deephauser") == ("Deep Hauser FM-1", "FM-1_86")
    check("algol", "0001")
    check("beatnick", "0001")
    check("deephauser", "0001")
    print("3 passed")
